/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_V5_H
#define SUBGHZ_HONDA_V5_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint16_t counter;
    uint16_t bit_count;
    uint8_t button;
} SubGhzHondaV5Signal;

typedef struct {
    uint16_t count;
    uint8_t step;
    uint8_t man_state;
    uint8_t bits[400];
} SubGhzHondaV5Decoder;

void subghz_honda_v5_init(SubGhzHondaV5Decoder *decoder);
bool subghz_honda_v5_feed(SubGhzHondaV5Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV5Signal *signal);

#endif
