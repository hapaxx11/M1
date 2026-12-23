/* See COPYING.txt for license details. */

#ifndef SUBGHZ_TESLA_CHARGE_H
#define SUBGHZ_TESLA_CHARGE_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint8_t count;
    uint8_t state;
} SubGhzTeslaDecoder;

void subghz_tesla_init(SubGhzTeslaDecoder *decoder);
bool subghz_tesla_feed(SubGhzTeslaDecoder *decoder, bool level,
                       uint32_t duration);
uint32_t subghz_tesla_required_pairs(const SubGhzKeyParams *params,
                                     uint8_t repetitions);
uint32_t subghz_tesla_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                             uint32_t max_pairs, uint8_t repetitions);

#endif
