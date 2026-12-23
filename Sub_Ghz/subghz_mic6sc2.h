/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MIC6SC2_H
#define SUBGHZ_MIC6SC2_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint16_t counter;
    uint16_t bit_count;
    uint8_t button;
} SubGhzMic6sc2Signal;

typedef struct {
    uint32_t pulse;
    uint32_t time_since_last;
    uint16_t count;
    uint8_t bits[89];
    bool have_pulse;
    bool overflow;
} SubGhzMic6sc2Decoder;

void subghz_mic6sc2_init(SubGhzMic6sc2Decoder *decoder);
bool subghz_mic6sc2_feed(SubGhzMic6sc2Decoder *decoder, bool level,
                         uint32_t duration, SubGhzMic6sc2Signal *signal);
uint32_t subghz_mic6sc2_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions);
uint32_t subghz_mic6sc2_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions);

#endif
