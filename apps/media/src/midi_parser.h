/* See COPYING.txt for license details. */

#ifndef MIDI_PARSER_H_
#define MIDI_PARSER_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MIDI_DEFAULT_TEMPO_US 500000UL

typedef enum {
    MIDI_EVENT_TEMPO = 1,
    MIDI_EVENT_NOTE_OFF = 2,
    MIDI_EVENT_NOTE_ON = 3,
} midi_event_type_t;

typedef struct {
    uint32_t tick;
    uint32_t order;
    uint32_t value;
    uint8_t type;
    uint8_t channel;
    uint8_t note;
    uint8_t velocity;
} midi_event_t;

typedef struct {
    uint8_t format;
    uint8_t track_count;
    uint16_t division;
    uint32_t event_count;
    uint32_t note_count;
    uint32_t duration_ticks;
    uint32_t duration_ms;
} midi_song_info_t;

bool midi_file_scan(const uint8_t *data, size_t size, midi_song_info_t *info);
bool midi_file_parse(const uint8_t *data, size_t size,
                     midi_event_t *events, uint32_t capacity,
                     midi_song_info_t *info);
uint64_t midi_ticks_to_us(uint32_t ticks, uint16_t division, uint32_t tempo_us);
uint8_t midi_transpose_note(uint8_t note, int8_t octave);
uint8_t midi_note_to_fmf_semitone(uint8_t note);
void midi_note_name(uint8_t note, int8_t octave, char out[5]);

#endif
