/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MITSUBISHI_V0_H
#define SUBGHZ_MITSUBISHI_V0_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint32_t counter;
    uint8_t button;
} SubGhzMitsubishiV0Signal;

typedef struct {
    uint8_t step;
    uint16_t high;
    uint8_t bit_count;
    uint8_t raw[12];
} SubGhzMitsubishiV0Decoder;

void subghz_mitsubishi_v0_init(SubGhzMitsubishiV0Decoder *decoder);
bool subghz_mitsubishi_v0_feed(SubGhzMitsubishiV0Decoder *decoder, bool level,
                               uint32_t duration, SubGhzMitsubishiV0Signal *signal);
uint32_t subghz_mitsubishi_v0_required_pairs(const SubGhzKeyParams *params,
                                             uint8_t repetitions);
uint32_t subghz_mitsubishi_v0_encode(const SubGhzKeyParams *params,
                                     SubGhzRawPair *out, uint32_t max_pairs,
                                     uint8_t repetitions);

#endif
