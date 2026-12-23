/* See COPYING.txt for license details. */

#ifndef SUBGHZ_BMW_FZV_H
#define SUBGHZ_BMW_FZV_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
} SubGhzBmwFzvSignal;

typedef struct {
    uint8_t half_bits[512];
    uint16_t half_bit_count;
    uint64_t pending;
    uint64_t reported;
    bool pending_valid;
    bool reported_valid;
} SubGhzBmwFzvDecoder;

void subghz_bmw_fzv_init(SubGhzBmwFzvDecoder *decoder);
bool subghz_bmw_fzv_feed(SubGhzBmwFzvDecoder *decoder, bool level,
                         uint32_t duration, SubGhzBmwFzvSignal *signal);
uint32_t subghz_bmw_fzv_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions);
uint32_t subghz_bmw_fzv_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions);

#endif
