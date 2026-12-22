/* See COPYING.txt for license details. */

#ifndef SUBGHZ_SIEMENS_5WY72XX_H
#define SUBGHZ_SIEMENS_5WY72XX_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzSiemens5wy72xxSignal;

typedef struct {
    uint32_t pulse;
    uint32_t time_since_last;
    uint16_t count;
    uint8_t bits[136];
    bool have_pulse;
} SubGhzSiemens5wy72xxDecoder;

void subghz_siemens_5wy72xx_init(SubGhzSiemens5wy72xxDecoder *decoder);
bool subghz_siemens_5wy72xx_feed(SubGhzSiemens5wy72xxDecoder *decoder, bool level,
                                 uint32_t duration,
                                 SubGhzSiemens5wy72xxSignal *signal);

#endif
