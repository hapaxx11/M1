/* See COPYING.txt for license details. */

#ifndef SUBGHZ_VW1_H
#define SUBGHZ_VW1_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint32_t state;
    uint8_t button;
} SubGhzVw1Signal;

typedef struct {
    uint64_t frame;
    uint8_t count;
    uint8_t step;
    bool high_long;
} SubGhzVw1Decoder;

void subghz_vw1_init(SubGhzVw1Decoder *decoder);
bool subghz_vw1_feed(SubGhzVw1Decoder *decoder, bool level,
                     uint32_t duration, SubGhzVw1Signal *signal);
bool subghz_vw1_flush(SubGhzVw1Decoder *decoder, SubGhzVw1Signal *signal);
uint64_t subghz_vw1_next_key(uint64_t data, uint8_t command, bool *valid);
uint32_t subghz_vw1_required_pairs(const SubGhzKeyParams *params,
                                   uint8_t repetitions);
uint32_t subghz_vw1_encode(const SubGhzKeyParams *params,
                           SubGhzRawPair *out, uint32_t max_pairs,
                           uint8_t repetitions);

#endif
