/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MAZDA_V2_H
#define SUBGHZ_MAZDA_V2_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint16_t counter;
    uint8_t button;
} SubGhzMazdaV2Signal;

typedef struct {
    uint8_t samples[512];
    uint16_t sample_count;
    uint16_t short_count;
    bool sampling;
    bool skip;
} SubGhzMazdaV2Decoder;

void subghz_mazda_v2_init(SubGhzMazdaV2Decoder *decoder);
bool subghz_mazda_v2_feed(SubGhzMazdaV2Decoder *decoder, bool level,
                          uint32_t duration, SubGhzMazdaV2Signal *signal);
uint64_t subghz_mazda_v2_next_key(uint64_t data, uint8_t button);
uint32_t subghz_mazda_v2_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_mazda_v2_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);
uint32_t subghz_mazda_v2_replay_required_pairs(const SubGhzKeyParams *params,
                                               uint8_t repetitions);
uint32_t subghz_mazda_v2_replay_encode(const SubGhzKeyParams *params,
                                       SubGhzRawPair *out, uint32_t max_pairs,
                                       uint8_t repetitions);

#endif
