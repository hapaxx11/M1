/* See COPYING.txt for license details. */

#ifndef SUBGHZ_OPEL_V0_H
#define SUBGHZ_OPEL_V0_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t extra;
    uint16_t bit_count;
    bool extra_present;
} SubGhzOpelV0Signal;

typedef struct {
    uint8_t step;
    uint32_t current_burst;
    uint32_t preamble;
    uint8_t bit_count;
    uint16_t widths[150];
} SubGhzOpelV0Decoder;

void subghz_opel_v0_init(SubGhzOpelV0Decoder *decoder);
bool subghz_opel_v0_feed(SubGhzOpelV0Decoder *decoder, bool level,
                         uint32_t duration, SubGhzOpelV0Signal *signal);
uint32_t subghz_opel_v0_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions);
uint32_t subghz_opel_v0_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions);

#endif
