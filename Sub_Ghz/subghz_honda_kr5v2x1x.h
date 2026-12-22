/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_KR5V2X1X_H
#define SUBGHZ_HONDA_KR5V2X1X_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzHondaKr5v2x1xSignal;

typedef struct {
    uint32_t pulse;
    uint32_t time_since_last;
    uint16_t count;
    uint8_t bits[185];
    bool have_pulse;
    bool overflow;
} SubGhzHondaKr5v2x1xDecoder;

void subghz_honda_kr5v2x1x_init(SubGhzHondaKr5v2x1xDecoder *decoder);
bool subghz_honda_kr5v2x1x_feed(SubGhzHondaKr5v2x1xDecoder *decoder, bool level,
                                uint32_t duration,
                                SubGhzHondaKr5v2x1xSignal *signal);

#endif
