/* See COPYING.txt for license details. */

#ifndef SUBGHZ_OPEL_V1_H
#define SUBGHZ_OPEL_V1_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint32_t counter;
    uint8_t button;
} SubGhzOpelV1Signal;

typedef struct {
    uint64_t high;
    uint64_t low;
    uint16_t bit_count;
    uint8_t manchester;
} SubGhzOpelV1Decoder;

void subghz_opel_v1_init(SubGhzOpelV1Decoder *decoder);
bool subghz_opel_v1_feed(SubGhzOpelV1Decoder *decoder, bool level,
                         uint32_t duration, SubGhzOpelV1Signal *signal);
uint32_t subghz_opel_v1_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions);
uint32_t subghz_opel_v1_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions);

#endif
