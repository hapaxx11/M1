/* See COPYING.txt for license details. */

#ifndef SUBGHZ_NIDEC_RKE_H
#define SUBGHZ_NIDEC_RKE_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint16_t security;
    uint8_t button;
    uint8_t bit_count;
} SubGhzNidecSignal;

typedef struct {
    uint64_t payload;
    uint32_t sync;
    uint8_t payload_bits;
    bool active;
} SubGhzNidecDecoder;

void subghz_nidec_init(SubGhzNidecDecoder *decoder);
bool subghz_nidec_feed(SubGhzNidecDecoder *decoder, bool level,
                       uint32_t duration, SubGhzNidecSignal *signal);
uint32_t subghz_nidec_required_pairs(const SubGhzKeyParams *params,
                                     uint8_t repetitions);
uint32_t subghz_nidec_encode(const SubGhzKeyParams *params,
                             SubGhzRawPair *out, uint32_t max_pairs,
                             uint8_t repetitions);

#endif
