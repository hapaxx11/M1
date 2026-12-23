/* See COPYING.txt for license details. */

#ifndef SUBGHZ_NISSAN_V0_H
#define SUBGHZ_NISSAN_V0_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
} SubGhzNissanV0Signal;

typedef struct {
    uint8_t half_bits[512];
    uint16_t half_bit_count;
    uint64_t last_data;
    bool has_last;
} SubGhzNissanV0Decoder;

void subghz_nissan_v0_init(SubGhzNissanV0Decoder *decoder);
bool subghz_nissan_v0_feed(SubGhzNissanV0Decoder *decoder, bool level,
                           uint32_t duration, SubGhzNissanV0Signal *signal);
uint32_t subghz_nissan_v0_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions);
uint32_t subghz_nissan_v0_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions);

#endif
