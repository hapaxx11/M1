/* See COPYING.txt for license details. */

#include "midi_voice.h"
#include <string.h>

static uint16_t midi_voice_index(uint8_t channel, uint8_t note)
{
    return (uint16_t)channel * MIDI_VOICE_NOTE_COUNT + note;
}

static void midi_voice_choose_fallback(midi_voice_t *voice)
{
    for (uint16_t i = MIDI_VOICE_CHANNEL_COUNT * MIDI_VOICE_NOTE_COUNT; i > 0; i--) {
        uint16_t candidate = i - 1U;
        if (voice->counts[candidate] > 0) {
            voice->current = candidate;
            return;
        }
    }
    voice->current = MIDI_VOICE_NONE;
}

void midi_voice_init(midi_voice_t *voice)
{
    memset(voice, 0, sizeof(*voice));
    voice->current = MIDI_VOICE_NONE;
}

void midi_voice_note_on(midi_voice_t *voice, uint8_t channel, uint8_t note)
{
    uint16_t index = midi_voice_index(channel, note);
    if (voice->counts[index] < UINT8_MAX)
        voice->counts[index]++;
    voice->current = index;
}

void midi_voice_note_off(midi_voice_t *voice, uint8_t channel, uint8_t note)
{
    uint16_t index = midi_voice_index(channel, note);
    if (voice->counts[index] == 0)
        return;
    voice->counts[index]--;
    if (voice->current == index && voice->counts[index] == 0)
        midi_voice_choose_fallback(voice);
}

uint8_t midi_voice_current_note(const midi_voice_t *voice)
{
    return voice->current == MIDI_VOICE_NONE ? 0 :
           (uint8_t)(voice->current % MIDI_VOICE_NOTE_COUNT);
}
