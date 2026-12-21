/* See COPYING.txt for license details. */

#ifndef SUBGHZ_SHERIFF_CFM_H
#define SUBGHZ_SHERIFF_CFM_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    uint8_t model;
} SubGhzSheriffSignal;

typedef struct {
    uint64_t data;
    uint32_t high;
    uint16_t header_count;
    uint8_t bit_count;
    uint8_t step;
} SubGhzSheriffDecoder;

void subghz_sheriff_init(SubGhzSheriffDecoder *decoder);
bool subghz_sheriff_feed(SubGhzSheriffDecoder *decoder, bool level,
                         uint32_t duration, SubGhzSheriffSignal *signal);
uint32_t subghz_sheriff_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions);
uint32_t subghz_sheriff_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions);

#endif
