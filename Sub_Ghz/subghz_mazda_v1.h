/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MAZDA_V1_H
#define SUBGHZ_MAZDA_V1_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    uint8_t tail;
    uint8_t bit_count;
    bool mazda_v2;
} SubGhzMazdaV1Signal;

typedef struct {
    uint8_t bits[400];
    int16_t last_pos;
    uint16_t count;
    bool collecting;
    bool half;
} SubGhzMazdaV1Decoder;

void subghz_mazda_v1_init(SubGhzMazdaV1Decoder *decoder);
bool subghz_mazda_v1_feed(SubGhzMazdaV1Decoder *decoder, bool level,
                          uint32_t duration, SubGhzMazdaV1Signal *signal);
uint32_t subghz_mazda_v1_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_mazda_v1_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);

#endif
