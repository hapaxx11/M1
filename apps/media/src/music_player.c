/* See COPYING.txt for license details. */

/*
 * music_player.c
 *
 * Flipper Music Format (.fmf) and Standard MIDI File player for M1.
 *
 * Ported from Flipper Zero firmware (GPLv3):
 *   https://github.com/flipperdevices/flipperzero-good-faps/tree/dev/music_player
 *   lib/music_worker/music_worker.c
 *
 * The note parsing algorithm (extract_number / extract_char / extract_sharp /
 * music_worker_parse_notes) is an independent re-implementation of the same
 * algorithm used in the Flipper music_worker.  The M1 implementation replaces
 * Furi OS primitives with FreeRTOS / STM32 HAL equivalents.
 *
 * M1 Project
 */

/*************************** I N C L U D E S **********************************/

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#include "music_player.h"
#include "music_parser.h"
#include "midi_parser.h"
#include "midi_voice.h"
#include "midi_clock.h"
#include "m1_games.h"
#include "m1_button_bar.h"
#include "app_file_browser.h"

/*************************** D E F I N E S ************************************/

#define MP_FILETYPE         "Flipper Music Format"
#define MP_MAX_NOTES        512
#define MP_NOTE_GAP_MS      10
#define MIDI_MAX_FILE_SIZE  (64UL * 1024UL)
#define MIDI_MAX_EVENTS     4096UL
#define MIDI_POLL_MS        20U
#define MIDI_OCTAVE_LIMIT   3

/********************* F U N C T I O N   P R O T O T Y P E S ******************/

typedef struct {
    midi_event_t *events;
    uint8_t *file_data;
    FIL file;
    bool file_open;
    midi_song_info_t info;
    uint64_t position_us;
    uint64_t target_us;
    uint64_t total_us;
    uint32_t event_index;
    uint32_t current_tick;
    uint32_t tempo;
    midi_voice_t voice;
    midi_clock_t clock;
    int8_t octave;
    bool aborted;
} midi_playback_t;

static midi_playback_t *s_midi_playback;
static MusicNote_t *s_fmf_notes;

static void music_player_cleanup(void);
static bool     music_parse_fmf(const char *path,
                                uint32_t *bpm_out, uint32_t *def_dur_out,
                                uint32_t *def_oct_out,
                                MusicNote_t *notes, uint16_t *count_out);
static bool     music_play_fmf_file(const char *path);
static bool     music_play_midi_file(const char *path);
static bool     music_play_file(const char *path);

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/* semitone_to_freq(), note_duration_ms(), parse_note_token() are now in
 * music_parser.c — see music_parser.h for the public API. */


/*============================================================================*/
/**
 * @brief  Parse an FMF file and populate the notes array.
 * @param  path       Full SD card path (e.g. "0:/Music/song.fmf")
 * @param  bpm_out    Parsed BPM
 * @param  def_dur_out  Parsed default duration
 * @param  def_oct_out  Parsed default octave
 * @param  notes      Caller-allocated array of MusicNote_t
 * @param  count_out  Number of notes parsed
 * @retval true on success, false on parse error
 */
/*============================================================================*/
static bool music_parse_fmf(const char *path,
                             uint32_t *bpm_out, uint32_t *def_dur_out,
                             uint32_t *def_oct_out,
                             MusicNote_t *notes, uint16_t *count_out)
{
    flipper_file_t ff;
    bool ok = false;

    *count_out = 0;
    *bpm_out   = 120;
    *def_dur_out = 4;
    *def_oct_out = 4;

    if (!ff_open(&ff, path))
        return false;

    /* Validate header */
    if (!ff_validate_header(&ff, MP_FILETYPE, 0))
        goto done;

    /* Read BPM */
    if (!ff_read_line(&ff) || !ff_parse_kv(&ff) ||
        strcmp(ff_get_key(&ff), "BPM") != 0)
        goto done;
    *bpm_out = (uint32_t)atoi(ff_get_value(&ff));
    if (*bpm_out == 0) *bpm_out = 120;

    /* Read Duration */
    if (!ff_read_line(&ff) || !ff_parse_kv(&ff) ||
        strcmp(ff_get_key(&ff), "Duration") != 0)
        goto done;
    *def_dur_out = (uint32_t)atoi(ff_get_value(&ff));
    if (*def_dur_out == 0) *def_dur_out = 4;

    /* Read Octave */
    if (!ff_read_line(&ff) || !ff_parse_kv(&ff) ||
        strcmp(ff_get_key(&ff), "Octave") != 0)
        goto done;
    *def_oct_out = (uint32_t)atoi(ff_get_value(&ff));

    /* Read Notes */
    if (!ff_read_line(&ff) || !ff_parse_kv(&ff) ||
        strcmp(ff_get_key(&ff), "Notes") != 0)
        goto done;

    {
        const char *cursor = ff_get_value(&ff);
        uint32_t def_dur = *def_dur_out;
        uint32_t def_oct = *def_oct_out;

        while (*cursor != '\0' && *count_out < MP_MAX_NOTES)
        {
            /* Skip whitespace */
            while (*cursor == ' ' || *cursor == '\t') cursor++;

            if (*cursor == '\0') break;

            MusicNote_t note;
            if (music_parse_note_token(&cursor, def_dur, def_oct, &note))
            {
                notes[*count_out] = note;
                (*count_out)++;
            }

            /* Advance past comma separator */
            while (*cursor == ' ' || *cursor == '\t') cursor++;
            if (*cursor == ',') cursor++;
        }
    }

    ok = (*count_out > 0);

done:
    ff_close(&ff);
    return ok;
}

/*============================================================================*/
/**
 * @brief  Play one FMF file.  Returns when playback is complete or the user
 *         presses BACK.
 * @param  path  Full path to the .fmf file
 * @retval true if playback completed normally, false if aborted or parse error
 */
/*============================================================================*/
static bool music_play_fmf_file(const char *path)
{
    MusicNote_t *notes = pvPortMalloc(MP_MAX_NOTES * sizeof(MusicNote_t));
    if (!notes)
        return false;
    s_fmf_notes = notes;

    uint32_t bpm, def_dur, def_oct;
    uint16_t note_count = 0;

    bool parsed = music_parse_fmf(path, &bpm, &def_dur, &def_oct, notes, &note_count);
    if (!parsed || note_count == 0)
    {
        vPortFree(notes);
        s_fmf_notes = NULL;
        m1_message_box(&m1_u8g2, "Music Player", "Cannot parse", path, " OK ");
        return false;
    }

    /* Extract short display name (last path component, no extension) */
    const char *fname = strrchr(path, '/');
    fname = fname ? fname + 1 : path;
    char dispname[24];
    strncpy(dispname, fname, sizeof(dispname) - 1);
    dispname[sizeof(dispname) - 1] = '\0';
    char *dot = strrchr(dispname, '.');
    if (dot) *dot = '\0';

    bool                aborted = false;
    char                note_str[8];

    for (uint16_t i = 0; i < note_count && !aborted; i++)
    {
        MusicNote_t *n = &notes[i];
        uint32_t dur_ms = music_note_duration_ms(n->duration, n->dots, bpm);
        uint16_t freq   = music_semitone_to_freq(n->semitone);

        /* Build note label for display */
        if (n->semitone == MUSIC_SEMITONE_PAUSE)
        {
            snprintf(note_str, sizeof(note_str), "Rest");
        }
        else
        {
            static const char *note_names[12] = {
                "C","C#","D","D#","E","F","F#","G","G#","A","A#","B"
            };
            uint8_t oct = n->semitone / 12;
            uint8_t idx = n->semitone % 12;
            snprintf(note_str, sizeof(note_str), "%s%u", note_names[idx], oct);
        }

        /* Progress bar (0-122 px) */
        uint8_t progress = (uint8_t)(((uint32_t)i * 122UL) / (uint32_t)note_count);

        /* Draw display */
        m1_u8g2_firstpage();
        do {
            u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
            u8g2_DrawStr(&m1_u8g2, 2, 10, "Music Player");
            u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
            u8g2_DrawStr(&m1_u8g2, 2, 22, dispname);

            /* Note and duration */
            u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
            u8g2_DrawStr(&m1_u8g2, 2, 38, note_str);

            /* Progress bar */
            u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
            u8g2_DrawFrame(&m1_u8g2, 3, 50, 124, 8);
            if (progress > 0)
                u8g2_DrawBox(&m1_u8g2, 4, 51, progress, 6);

            u8g2_DrawStr(&m1_u8g2, 2, 64, "BACK to stop");
        } while (m1_u8g2_nextpage());

        /* Start note or silence */
        if (freq > 0)
            m1_buzzer_tone_start(freq);
        /* (silence: buzzer already stopped from previous note) */

        /* Wait for note duration, checking for BACK */
        uint32_t elapsed_ms = 0;
        uint32_t poll_ms    = 20;   /* poll interval */
        while (elapsed_ms < dur_ms && !aborted)
        {
            const uint32_t wait = (dur_ms - elapsed_ms > poll_ms)
                ? poll_ms : (dur_ms - elapsed_ms);
            if (game_poll_button(wait) == GAME_BTN_BACK)
                aborted = true;
            elapsed_ms += wait;
        }

        /* Stop tone and insert gap */
        m1_buzzer_tone_stop();
        if (!aborted)
            vTaskDelay(pdMS_TO_TICKS(MP_NOTE_GAP_MS));
    }

    /* End screen */
    if (!aborted)
    {
        m1_u8g2_firstpage();
        do {
            u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
            u8g2_DrawStr(&m1_u8g2, 2, 24, "Music Player");
            u8g2_DrawStr(&m1_u8g2, 2, 40, dispname);
            u8g2_DrawStr(&m1_u8g2, 2, 56, "Finished.");
        } while (m1_u8g2_nextpage());
        vTaskDelay(pdMS_TO_TICKS(1500));
    }

    vPortFree(notes);
    s_fmf_notes = NULL;
    return !aborted;
}

static bool midi_load_file(const char *path, midi_playback_t *playback)
{
    bool ok = false;

    if (f_open(&playback->file, path, FA_READ | FA_OPEN_EXISTING) != FR_OK)
        return false;
    playback->file_open = true;

    uint32_t size = m1app_file_size(&playback->file);
    if (size < 14U || size > MIDI_MAX_FILE_SIZE)
        goto done;
    playback->file_data = pvPortMalloc(size);
    if (!playback->file_data)
        goto done;

    uint32_t offset = 0;
    while (offset < size) {
        UINT bytes_read = 0;
        if (f_read(&playback->file, playback->file_data + offset,
                   size - offset, &bytes_read) != FR_OK || bytes_read == 0U)
            goto done;
        offset += bytes_read;
    }
    if (!midi_file_scan(playback->file_data, size, &playback->info) ||
        playback->info.note_count == 0U ||
        playback->info.event_count == 0U ||
        playback->info.event_count > MIDI_MAX_EVENTS)
        goto done;

    playback->events = pvPortMalloc(playback->info.event_count * sizeof(*playback->events));
    if (!playback->events)
        goto done;
    if (!midi_file_parse(playback->file_data, size, playback->events,
                         playback->info.event_count, &playback->info))
        goto done;

    playback->total_us = (uint64_t)playback->info.duration_ms * 1000U;
    ok = true;

done:
    playback->file_open = false;
    f_close(&playback->file);
    if (playback->file_data) {
        vPortFree(playback->file_data);
        playback->file_data = NULL;
    }
    if (!ok && playback->events) {
        vPortFree(playback->events);
        playback->events = NULL;
    }
    return ok;
}

static void midi_format_time(char out[16], uint64_t microseconds)
{
    uint32_t seconds = (uint32_t)(microseconds / 1000000U);
    snprintf(out, 16, "%lu:%02lu", (unsigned long)(seconds / 60U),
             (unsigned long)(seconds % 60U));
}

static void midi_playback_draw(const char *path, const midi_playback_t *playback)
{
    char display_name[22];
    char note_name[5] = "---";
    char note_line[28];
    char elapsed[16];
    char total[16];
    char time_line[36];
    const char *filename = strrchr(path, '/');
    filename = filename ? filename + 1 : path;
    strncpy(display_name, filename, sizeof(display_name) - 1U);
    display_name[sizeof(display_name) - 1U] = '\0';

    if (playback->voice.current != MIDI_VOICE_NONE)
        midi_note_name(midi_voice_current_note(&playback->voice),
                       playback->octave, note_name);
    snprintf(note_line, sizeof(note_line), "Note: %s  Oct: %c%d", note_name,
             playback->octave < 0 ? '-' : '+', abs(playback->octave));
    midi_format_time(elapsed, playback->position_us);
    midi_format_time(total, playback->total_us);
    snprintf(time_line, sizeof(time_line), "%s / %s", elapsed, total);

    uint8_t progress = 0;
    if (playback->total_us > 0) {
        uint64_t position = playback->position_us > playback->total_us ?
                            playback->total_us : playback->position_us;
        progress = (uint8_t)((position * 122U) / playback->total_us);
    }

    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
    u8g2_DrawStr(&m1_u8g2, 2, 9, playback->clock.paused ? "Paused" : "Now Playing");
    u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    u8g2_DrawStr(&m1_u8g2, 2, 22, display_name);
    u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
    u8g2_DrawStr(&m1_u8g2, 2, 32, note_line);
    u8g2_DrawFrame(&m1_u8g2, 2, 36, 124, 7);
    if (progress > 0)
        u8g2_DrawBox(&m1_u8g2, 3, 37, progress, 5);
    u8g2_DrawStr(&m1_u8g2, 2, 49, time_line);
    m1_button_bar_draw(arrowleft_8x8, "-Oct", ok_circle_8x8,
                       playback->clock.paused ? "Play" : "Pause",
                       arrowright_8x8, "+Oct");
    m1_u8g2_nextpage();
}

static void midi_output_current_note(midi_playback_t *playback)
{
    if (playback->clock.paused || playback->voice.current == MIDI_VOICE_NONE) {
        m1_buzzer_tone_stop();
        return;
    }
    uint8_t transposed = midi_transpose_note(
        midi_voice_current_note(&playback->voice), playback->octave);
    uint8_t semitone = midi_note_to_fmf_semitone(transposed);
    m1_buzzer_tone_start(music_semitone_to_freq(semitone));
}

static void midi_process_event(midi_playback_t *playback, const midi_event_t *event)
{
    if (event->type == MIDI_EVENT_TEMPO) {
        playback->tempo = event->value;
        return;
    }
    if (event->channel == 9U)
        return;
    if (event->type == MIDI_EVENT_NOTE_ON)
        midi_voice_note_on(&playback->voice, event->channel, event->note);
    else if (event->type == MIDI_EVENT_NOTE_OFF)
        midi_voice_note_off(&playback->voice, event->channel, event->note);
    midi_output_current_note(playback);
}

static void midi_handle_button(midi_playback_t *playback, game_button_t button)
{
    if (button == GAME_BTN_BACK) {
        playback->aborted = true;
    } else if (button == GAME_BTN_OK) {
        midi_clock_set_paused(&playback->clock, !playback->clock.paused,
                               HAL_GetTick());
        midi_output_current_note(playback);
    } else if (button == GAME_BTN_LEFT || button == GAME_BTN_RIGHT) {
        int8_t change = button == GAME_BTN_LEFT ? -1 : 1;
        if ((change < 0 && playback->octave > -MIDI_OCTAVE_LIMIT) ||
            (change > 0 && playback->octave < MIDI_OCTAVE_LIMIT)) {
            playback->octave += change;
            midi_output_current_note(playback);
        }
    }
}

static void midi_schedule_next_event(midi_playback_t *playback)
{
    if (playback->event_index >= playback->info.event_count)
        return;
    uint32_t next_tick = playback->events[playback->event_index].tick;
    playback->target_us += midi_ticks_to_us(next_tick - playback->current_tick,
                                            playback->info.division, playback->tempo);
    playback->current_tick = next_tick;
}

static bool midi_dispatch_due_events(midi_playback_t *playback, uint64_t now_us)
{
    bool dispatched = false;
    while (playback->event_index < playback->info.event_count &&
           playback->target_us <= now_us) {
        uint32_t tick = playback->events[playback->event_index].tick;
        do {
            midi_process_event(playback,
                               &playback->events[playback->event_index++]);
        } while (playback->event_index < playback->info.event_count &&
                 playback->events[playback->event_index].tick == tick);
        midi_schedule_next_event(playback);
        dispatched = true;
    }
    return dispatched;
}

static uint32_t midi_poll_timeout_ms(const midi_playback_t *playback, uint64_t now_us)
{
    if (playback->clock.paused)
        return 100U;
    uint64_t remaining_us;
    if (playback->event_index < playback->info.event_count && playback->target_us > now_us)
        remaining_us = playback->target_us - now_us;
    else if (playback->total_us > now_us)
        remaining_us = playback->total_us - now_us;
    else
        return 1U;
    uint64_t remaining_ms = (remaining_us + 999U) / 1000U;
    return remaining_ms < MIDI_POLL_MS ? (remaining_ms > 0 ? (uint32_t)remaining_ms : 1U) :
                                         MIDI_POLL_MS;
}

static void music_player_cleanup(void)
{
    m1_buzzer_tone_stop();
    if (s_midi_playback) {
        if (s_midi_playback->file_open) {
            s_midi_playback->file_open = false;
            f_close(&s_midi_playback->file);
        }
        if (s_midi_playback->file_data) {
            vPortFree(s_midi_playback->file_data);
            s_midi_playback->file_data = NULL;
        }
        if (s_midi_playback->events) {
            vPortFree(s_midi_playback->events);
            s_midi_playback->events = NULL;
        }
        s_midi_playback = NULL;
    }
    if (s_fmf_notes) {
        vPortFree(s_fmf_notes);
        s_fmf_notes = NULL;
    }
}

static bool music_play_midi_file(const char *path)
{
    midi_playback_t playback;
    memset(&playback, 0, sizeof(playback));
    playback.tempo = MIDI_DEFAULT_TEMPO_US;
    s_midi_playback = &playback;

    if (!midi_load_file(path, &playback)) {
        m1_buzzer_tone_stop();
        m1_message_box(&m1_u8g2, "Music Player", "Cannot play MIDI",
                       "Invalid or too large", " OK ");
        s_midi_playback = NULL;
        return false;
    }

    midi_voice_init(&playback.voice);
    midi_playback_draw(path, &playback);
    midi_clock_init(&playback.clock, HAL_GetTick());
    midi_schedule_next_event(&playback);
    uint64_t last_draw_us = 0;
    while (!playback.aborted) {
        uint64_t now_us = midi_clock_read_us(&playback.clock, HAL_GetTick());
        playback.position_us = now_us;
        bool dispatched = midi_dispatch_due_events(&playback, now_us);
        now_us = midi_clock_read_us(&playback.clock, HAL_GetTick());
        playback.position_us = now_us;
        if (playback.event_index >= playback.info.event_count && now_us >= playback.total_us)
            break;

        game_button_t button = game_poll_button(midi_poll_timeout_ms(&playback, now_us));
        midi_handle_button(&playback, button);
        now_us = midi_clock_read_us(&playback.clock, HAL_GetTick());
        playback.position_us = now_us;
        if (dispatched || button != GAME_BTN_NONE || now_us - last_draw_us >= 200000U) {
            midi_playback_draw(path, &playback);
            last_draw_us = now_us;
        }
    }

    m1_buzzer_tone_stop();
    if (!playback.aborted) {
        playback.position_us = playback.total_us;
        midi_playback_draw(path, &playback);
        if (game_poll_button(750) == GAME_BTN_BACK)
            playback.aborted = true;
    }
    vPortFree(playback.events);
    s_midi_playback = NULL;
    return !playback.aborted;
}

static bool music_play_file(const char *path)
{
    music_file_type_t type = music_file_type_from_path(path);
    if (type == MUSIC_FILE_FMF)
        return music_play_fmf_file(path);
    if (type == MUSIC_FILE_MIDI)
        return music_play_midi_file(path);
    m1_message_box(&m1_u8g2, "Music Player", "Unsupported file", path, " OK ");
    return false;
}

/*============================================================================*/
/**
 * @brief  Music Player entry point.
 *         Presents a file browser rooted at SD:/Music, lets the user choose
 *         a supported file, plays it, then returns to the browser. Pressing
 *         BACK in the browser exits to the main menu.
 */
/*============================================================================*/
void music_player_run(void)
{
    m1app_set_cleanup_callback(music_player_cleanup);
    f_mkdir(MUSIC_PLAYER_DIR);
    for (;;)
    {
        char filepath[128];
        if (!app_file_browser_pick(MUSIC_PLAYER_DIR, ".fmf|.mid|.midi",
                                   filepath, sizeof(filepath)))
            return;
        music_play_file(filepath);
    }
}
