/* See COPYING.txt for license details. */

#ifndef MIDI_VOICE_H_
#define MIDI_VOICE_H_

#include <stdint.h>

#define MIDI_VOICE_CHANNEL_COUNT 16U
#define MIDI_VOICE_NOTE_COUNT 128U
#define MIDI_VOICE_NONE 0xFFFFU

typedef struct {
    uint8_t counts[MIDI_VOICE_CHANNEL_COUNT * MIDI_VOICE_NOTE_COUNT];
    uint16_t current;
} midi_voice_t;

void midi_voice_init(midi_voice_t *voice);
void midi_voice_note_on(midi_voice_t *voice, uint8_t channel, uint8_t note);
void midi_voice_note_off(midi_voice_t *voice, uint8_t channel, uint8_t note);
uint8_t midi_voice_current_note(const midi_voice_t *voice);

#endif
