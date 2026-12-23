/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_V10_H
#define SUBGHZ_HONDA_V10_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint32_t tail;
    uint16_t counter;
    uint8_t button;
} SubGhzHondaV10Signal;

typedef struct {
    uint8_t samples[2048];
    uint16_t count;
} SubGhzHondaV10Decoder;

void subghz_honda_v10_init(SubGhzHondaV10Decoder *decoder);
bool subghz_honda_v10_feed(SubGhzHondaV10Decoder *decoder, bool level,
                           uint32_t duration, SubGhzHondaV10Signal *signal);
bool subghz_honda_v10_validate_key(uint64_t data, uint32_t tail);
uint32_t subghz_honda_v10_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions);
uint32_t subghz_honda_v10_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions);

#endif
