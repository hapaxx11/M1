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
#include "m1_games.h"
#include "m1_button_bar.h"
#include "app_file_browser.h"

/*************************** D E F I N E S ************************************/

#define MP_FILETYPE         "Flipper Music Format"
#define MP_MAX_NOTES        512
#define MP_NOTE_GAP_MS      10
#define MIDI_MAX_FILE_SIZE  (128UL * 1024UL)
#define MIDI_MAX_EVENTS     8192UL
#define MIDI_POLL_MS        20U
#define MIDI_OCTAVE_LIMIT   3

/********************* F U N C T I O N   P R O T O T Y P E S ******************/

typedef struct {
    midi_event_t *events;
    midi_song_info_t info;
    uint64_t position_us;
    uint64_t target_us;
    uint64_t total_us;
    uint32_t event_index;
    uint32_t current_tick;
    uint32_t tempo;
    uint8_t active_notes[128];
    uint8_t current_note;
    int8_t octave;
    bool has_note;
    bool paused;
    bool aborted;
} midi_playback_t;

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

    uint32_t bpm, def_dur, def_oct;
    uint16_t note_count = 0;

    bool parsed = music_parse_fmf(path, &bpm, &def_dur, &def_oct, notes, &note_count);
    if (!parsed || note_count == 0)
    {
        vPortFree(notes);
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
    return !aborted;
}

static bool midi_load_file(const char *path, midi_playback_t *playback)
{
    FIL file;
    uint8_t *data = NULL;
    midi_event_t *events = NULL;
    bool ok = false;

    if (f_open(&file, path, FA_READ | FA_OPEN_EXISTING) != FR_OK)
        return false;

    uint32_t size = m1app_file_size(&file);
    if (size < 14U || size > MIDI_MAX_FILE_SIZE)
        goto done;
    data = pvPortMalloc(size);
    if (!data)
        goto done;

    uint32_t offset = 0;
    while (offset < size) {
        UINT bytes_read = 0;
        if (f_read(&file, data + offset, size - offset, &bytes_read) != FR_OK ||
            bytes_read == 0U)
            goto done;
        offset += bytes_read;
    }
    if (!midi_file_scan(data, size, &playback->info) ||
        playback->info.note_count == 0U ||
        playback->info.event_count == 0U ||
        playback->info.event_count > MIDI_MAX_EVENTS)
        goto done;

    events = pvPortMalloc(playback->info.event_count * sizeof(*events));
    if (!events)
        goto done;
    if (!midi_file_parse(data, size, events, playback->info.event_count,
                         &playback->info))
        goto done;

    playback->events = events;
    playback->total_us = (uint64_t)playback->info.duration_ms * 1000U;
    events = NULL;
    ok = true;

done:
    if (events)
        vPortFree(events);
    if (data)
        vPortFree(data);
    f_close(&file);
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

    if (playback->has_note)
        midi_note_name(playback->current_note, playback->octave, note_name);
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
    u8g2_DrawStr(&m1_u8g2, 2, 9, playback->paused ? "Paused" : "Now Playing");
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
                       playback->paused ? "Play" : "Pause",
                       arrowright_8x8, "+Oct");
    m1_u8g2_nextpage();
}

static void midi_start_note(midi_playback_t *playback, uint8_t note)
{
    playback->current_note = note;
    playback->has_note = true;
    if (!playback->paused) {
        uint8_t transposed = midi_transpose_note(note, playback->octave);
        m1_buzzer_tone_start(music_semitone_to_freq(transposed));
    }
}

static void midi_stop_note(midi_playback_t *playback, uint8_t note)
{
    if (playback->active_notes[note] > 0)
        playback->active_notes[note]--;
    if (!playback->has_note || playback->current_note != note ||
        playback->active_notes[note] > 0)
        return;

    for (uint8_t i = 128; i > 0; i--) {
        uint8_t candidate = i - 1U;
        if (playback->active_notes[candidate] > 0) {
            midi_start_note(playback, candidate);
            return;
        }
    }
    playback->has_note = false;
    m1_buzzer_tone_stop();
}

static void midi_process_event(midi_playback_t *playback, const midi_event_t *event)
{
    if (event->type == MIDI_EVENT_TEMPO) {
        playback->tempo = event->value;
    } else if (event->channel != 9U) {
        if (event->type == MIDI_EVENT_NOTE_ON) {
            if (playback->active_notes[event->note] < UINT8_MAX)
                playback->active_notes[event->note]++;
            midi_start_note(playback, event->note);
        } else if (event->type == MIDI_EVENT_NOTE_OFF) {
            midi_stop_note(playback, event->note);
        }
    }
}

static void midi_handle_button(midi_playback_t *playback, game_button_t button)
{
    if (button == GAME_BTN_BACK) {
        playback->aborted = true;
    } else if (button == GAME_BTN_OK) {
        playback->paused = !playback->paused;
        if (playback->paused)
            m1_buzzer_tone_stop();
        else if (playback->has_note)
            midi_start_note(playback, playback->current_note);
    } else if ((button == GAME_BTN_LEFT || button == GAME_BTN_RIGHT)) {
        int8_t change = button == GAME_BTN_LEFT ? -1 : 1;
        if ((change < 0 && playback->octave > -MIDI_OCTAVE_LIMIT) ||
            (change > 0 && playback->octave < MIDI_OCTAVE_LIMIT)) {
            playback->octave += change;
            if (!playback->paused && playback->has_note)
                midi_start_note(playback, playback->current_note);
        }
    }
}

static void midi_wait_until(const char *path, midi_playback_t *playback)
{
    uint32_t last_draw = HAL_GetTick() - 200U;
    while (!playback->aborted && (playback->paused ||
                                  playback->position_us < playback->target_us)) {
        uint32_t wait_ms = MIDI_POLL_MS;
        if (playback->paused) {
            wait_ms = 100U;
        } else {
            uint64_t remaining_us = playback->target_us - playback->position_us;
            uint64_t remaining_ms = (remaining_us + 999U) / 1000U;
            if (remaining_ms < wait_ms)
                wait_ms = remaining_ms > 0 ? (uint32_t)remaining_ms : 1U;
        }

        bool was_paused = playback->paused;
        uint32_t started = HAL_GetTick();
        game_button_t button = game_poll_button(wait_ms);
        uint32_t now = HAL_GetTick();
        uint32_t elapsed = now - started;
        if (elapsed > wait_ms)
            elapsed = wait_ms;
        if (!was_paused) {
            playback->position_us += (uint64_t)elapsed * 1000U;
            if (playback->position_us > playback->target_us)
                playback->position_us = playback->target_us;
        }
        midi_handle_button(playback, button);
        if (button != GAME_BTN_NONE || now - last_draw >= 200U) {
            midi_playback_draw(path, playback);
            last_draw = now;
        }
    }
}

static bool music_play_midi_file(const char *path)
{
    midi_playback_t playback;
    memset(&playback, 0, sizeof(playback));
    playback.tempo = MIDI_DEFAULT_TEMPO_US;

    if (!midi_load_file(path, &playback)) {
        m1_buzzer_tone_stop();
        m1_message_box(&m1_u8g2, "Music Player", "Cannot play MIDI",
                       "Invalid or too large", " OK ");
        return false;
    }

    midi_playback_draw(path, &playback);
    while (!playback.aborted && playback.event_index < playback.info.event_count) {
        uint32_t tick = playback.events[playback.event_index].tick;
        playback.target_us += midi_ticks_to_us(tick - playback.current_tick,
                                               playback.info.division, playback.tempo);
        playback.current_tick = tick;
        midi_wait_until(path, &playback);
        if (playback.aborted)
            break;
        do {
            midi_process_event(&playback,
                               &playback.events[playback.event_index++]);
        } while (playback.event_index < playback.info.event_count &&
                 playback.events[playback.event_index].tick == tick);
        midi_playback_draw(path, &playback);
    }

    if (!playback.aborted && playback.position_us < playback.total_us) {
        playback.target_us = playback.total_us;
        midi_wait_until(path, &playback);
    }
    m1_buzzer_tone_stop();
    if (!playback.aborted) {
        playback.position_us = playback.total_us;
        midi_playback_draw(path, &playback);
        if (game_poll_button(750) == GAME_BTN_BACK)
            playback.aborted = true;
    }
    vPortFree(playback.events);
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
