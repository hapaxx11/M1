/* See COPYING.txt for license details. */

#ifndef SUBGHZ_SUBARU_V2_H
#define SUBGHZ_SUBARU_V2_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#define SUBARU_V2_MAX_HALVES 2560u

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
} SubGhzSubaruV2Signal;

typedef struct {
    uint16_t count;
    bool overflow;
    uint8_t halves[SUBARU_V2_MAX_HALVES];
} SubGhzSubaruV2Decoder;

void subghz_subaru_v2_init(SubGhzSubaruV2Decoder *decoder);
bool subghz_subaru_v2_feed(SubGhzSubaruV2Decoder *decoder, bool level,
                           uint32_t duration, SubGhzSubaruV2Signal *signal);
uint32_t subghz_subaru_v2_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions);
uint32_t subghz_subaru_v2_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions);

#endif
