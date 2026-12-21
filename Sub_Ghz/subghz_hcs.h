/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HCS_H
#define SUBGHZ_HCS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint8_t extra;
    uint8_t button;
    uint8_t bit_count;
} HcsSignal;

bool hcs361_decode(const uint16_t *pulses, uint16_t count, HcsSignal *signal);
bool hcs362_decode(const uint16_t *pulses, uint16_t count, HcsSignal *signal);

#endif
