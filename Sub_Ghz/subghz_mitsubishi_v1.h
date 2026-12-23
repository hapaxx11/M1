/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MITSUBISHI_V1_H
#define SUBGHZ_MITSUBISHI_V1_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t hop;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzMitsubishiV1Signal;

typedef struct {
    uint8_t bits[200];
    uint8_t count;
    bool collecting;
    bool half;
} SubGhzMitsubishiV1Decoder;

void subghz_mitsubishi_v1_init(SubGhzMitsubishiV1Decoder *decoder);
bool subghz_mitsubishi_v1_feed(SubGhzMitsubishiV1Decoder *decoder, bool level,
                               uint32_t duration, SubGhzMitsubishiV1Signal *signal);
uint32_t subghz_mitsubishi_v1_required_pairs(const SubGhzKeyParams *params,
                                             uint8_t repetitions);
uint32_t subghz_mitsubishi_v1_encode(const SubGhzKeyParams *params,
                                     SubGhzRawPair *out, uint32_t max_pairs,
                                     uint8_t repetitions);

#endif
