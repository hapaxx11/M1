/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_V2_V3_H
#define SUBGHZ_HONDA_V2_V3_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    uint8_t bit_count;
    bool crc_valid;
    uint8_t raw[15];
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
uint32_t subghz_honda_v2_v3_required_pairs(const SubGhzKeyParams *params,
                                           uint8_t repetitions);
uint32_t subghz_honda_v2_v3_encode(const SubGhzKeyParams *params,
                                   SubGhzRawPair *out, uint32_t max_pairs,
                                   uint8_t repetitions);

#endif
