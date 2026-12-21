/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_V7_H
#define SUBGHZ_HONDA_V7_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint32_t tail;
    uint16_t counter;
    uint8_t button;
} SubGhzHondaV7Signal;

typedef struct {
    uint32_t last_high;
    uint8_t buffer[16];
    uint8_t count;
    uint8_t preamble;
    uint8_t step;
} SubGhzHondaV7Decoder;

void subghz_honda_v7_init(SubGhzHondaV7Decoder *decoder);
bool subghz_honda_v7_feed(SubGhzHondaV7Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV7Signal *signal);

#endif
