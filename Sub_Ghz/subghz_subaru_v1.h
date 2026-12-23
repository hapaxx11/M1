/* See COPYING.txt for license details. */

#ifndef SUBGHZ_SUBARU_V1_H
#define SUBGHZ_SUBARU_V1_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint32_t counter;
    uint8_t button;
} SubGhzSubaruV1Signal;

typedef struct {
    uint8_t step;
    uint16_t preamble;
    uint8_t count;
    uint8_t halves[114];
} SubGhzSubaruV1Decoder;

void subghz_subaru_v1_init(SubGhzSubaruV1Decoder *decoder);
bool subghz_subaru_v1_feed(SubGhzSubaruV1Decoder *decoder, bool level,
                           uint32_t duration, SubGhzSubaruV1Signal *signal);
uint32_t subghz_subaru_v1_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions);
uint32_t subghz_subaru_v1_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions);

#endif
