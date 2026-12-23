/* See COPYING.txt for license details. */

#ifndef SUBGHZ_SANTA_FE_H
#define SUBGHZ_SANTA_FE_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t tail;
    uint8_t counter;
    uint8_t button;
} SubGhzSantaFeSignal;

typedef struct {
    uint8_t data[10];
    uint8_t count;
    uint8_t step;
} SubGhzSantaFeDecoder;

void subghz_santa_fe_init(SubGhzSantaFeDecoder *decoder);
bool subghz_santa_fe_feed(SubGhzSantaFeDecoder *decoder, bool level,
                          uint32_t duration, SubGhzSantaFeSignal *signal);
uint32_t subghz_santa_fe_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_santa_fe_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);

#endif
