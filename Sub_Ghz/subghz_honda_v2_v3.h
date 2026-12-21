/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_V2_V3_H
#define SUBGHZ_HONDA_V2_V3_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    uint8_t bit_count;
    bool crc_valid;
} SubGhzHondaV2V3Signal;

typedef struct {
    uint8_t bits[200];
    uint8_t count;
    uint8_t variant;
    uint8_t manchester;
    uint8_t step;
} SubGhzHondaV2V3Decoder;

void subghz_honda_v2_v3_init(SubGhzHondaV2V3Decoder *decoder);
bool subghz_honda_v2_v3_feed(SubGhzHondaV2V3Decoder *decoder, bool level,
                             uint32_t duration, SubGhzHondaV2V3Signal *signal);

#endif
