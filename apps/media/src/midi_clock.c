/* See COPYING.txt for license details. */

#include "midi_clock.h"

void midi_clock_init(midi_clock_t *clock, uint32_t now_ms)
{
    clock->started_ms = now_ms;
    clock->pause_started_ms = now_ms;
    clock->paused_us = 0;
    clock->paused = false;
}

uint64_t midi_clock_read_us(const midi_clock_t *clock, uint32_t now_ms)
{
    uint32_t effective_now = clock->paused ? clock->pause_started_ms : now_ms;
    uint64_t elapsed_us = (uint64_t)(effective_now - clock->started_ms) * 1000U;
    return elapsed_us >= clock->paused_us ? elapsed_us - clock->paused_us : 0;
}

void midi_clock_set_paused(midi_clock_t *clock, bool paused, uint32_t now_ms)
{
    if (paused == clock->paused)
        return;
    if (paused) {
        clock->pause_started_ms = now_ms;
        clock->paused = true;
    } else {
        clock->paused_us += (uint64_t)(now_ms - clock->pause_started_ms) * 1000U;
        clock->paused = false;
    }
}
