/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_V4_H
#define SUBGHZ_HONDA_V4_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzHondaV4Signal;

typedef struct {
    uint64_t data;
    uint32_t last_low;
    uint8_t count;
    uint8_t preamble;
    uint8_t step;
} SubGhzHondaV4Decoder;

void subghz_honda_v4_init(SubGhzHondaV4Decoder *decoder);
bool subghz_honda_v4_feed(SubGhzHondaV4Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV4Signal *signal);

#endif
