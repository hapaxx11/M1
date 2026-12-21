/* See COPYING.txt for license details. */

#ifndef SUBGHZ_PORSCHE_CAYENNE_H
#define SUBGHZ_PORSCHE_CAYENNE_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    bool counter_valid;
} SubGhzPorscheSignal;

typedef struct {
    uint8_t step;
    uint16_t sync_count;
    uint64_t data;
    uint8_t bit_count;
    uint16_t low;
} SubGhzPorscheDecoder;

void subghz_porsche_init(SubGhzPorscheDecoder *decoder);
bool subghz_porsche_feed(SubGhzPorscheDecoder *decoder, bool level,
                         uint32_t duration, SubGhzPorscheSignal *signal);
uint32_t subghz_porsche_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions);
uint32_t subghz_porsche_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions);

#endif
