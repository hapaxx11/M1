/* See COPYING.txt for license details. */

#ifndef MIDI_CLOCK_H_
#define MIDI_CLOCK_H_

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t started_ms;
    uint32_t pause_started_ms;
    uint64_t paused_us;
    bool paused;
} midi_clock_t;

void midi_clock_init(midi_clock_t *clock, uint32_t now_ms);
uint64_t midi_clock_read_us(const midi_clock_t *clock, uint32_t now_ms);
void midi_clock_set_paused(midi_clock_t *clock, bool paused, uint32_t now_ms);

#endif
