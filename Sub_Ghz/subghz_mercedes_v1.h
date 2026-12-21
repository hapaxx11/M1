/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MERCEDES_V1_H
#define SUBGHZ_MERCEDES_V1_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzMercedesV1Signal;

typedef struct {
    uint64_t high;
    uint64_t low;
    uint16_t preamble_count;
    uint8_t bit_count;
    uint8_t step;
    int8_t pair_chip;
    SubGhzMercedesV1Signal pending;
    bool pending_valid;
} SubGhzMercedesV1Decoder;

void subghz_mercedes_v1_init(SubGhzMercedesV1Decoder *decoder);
bool subghz_mercedes_v1_feed(SubGhzMercedesV1Decoder *decoder, bool level,
                             uint32_t duration, SubGhzMercedesV1Signal *signal);
uint32_t subghz_mercedes_v1_required_pairs(const SubGhzKeyParams *params,
                                           uint8_t repetitions);
uint32_t subghz_mercedes_v1_encode(const SubGhzKeyParams *params,
                                   SubGhzRawPair *out, uint32_t max_pairs,
                                   uint8_t repetitions);

#endif
