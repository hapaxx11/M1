/* See COPYING.txt for license details. */

#ifndef SUBGHZ_OPEL_MOKKA_H
#define SUBGHZ_OPEL_MOKKA_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint8_t button;
} SubGhzOpelMokkaSignal;

typedef struct {
    uint32_t pulse;
    uint32_t time_since_last;
    uint16_t count;
    uint8_t bits[268];
    bool have_pulse;
    bool overflow;
} SubGhzOpelMokkaDecoder;

void subghz_opel_mokka_init(SubGhzOpelMokkaDecoder *decoder);
bool subghz_opel_mokka_feed(SubGhzOpelMokkaDecoder *decoder, bool level,
                            uint32_t duration, SubGhzOpelMokkaSignal *signal);

#endif
