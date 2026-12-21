/* See COPYING.txt for license details. */

#ifndef SUBGHZ_BMW_H
#define SUBGHZ_BMW_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint32_t counter;
    uint8_t button;
} SubGhzBmwSignal;

typedef struct {
    uint64_t low;
    uint64_t high;
    uint16_t bit_count;
    uint16_t preamble_count;
    uint16_t header_bits;
    uint16_t sync;
    uint8_t step;
    int8_t pair_chip;
    bool invert;
} SubGhzBmwDecoder;

void subghz_bmw_init(SubGhzBmwDecoder *decoder);
bool subghz_bmw_feed(SubGhzBmwDecoder *decoder, bool level, uint32_t duration,
                     SubGhzBmwSignal *signal);
uint32_t subghz_bmw_required_pairs(const SubGhzKeyParams *params,
                                   uint8_t repetitions);
uint32_t subghz_bmw_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                           uint32_t max_pairs, uint8_t repetitions);

#endif
