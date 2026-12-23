/* See COPYING.txt for license details. */

#ifndef SUBGHZ_RENAULT_V2_H
#define SUBGHZ_RENAULT_V2_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t tail;
} SubGhzRenaultV2Signal;

typedef struct {
    uint8_t bits[200];
    uint8_t count;
    bool active;
    bool half_bit;
} SubGhzRenaultV2Decoder;

void subghz_renault_v2_init(SubGhzRenaultV2Decoder *decoder);
bool subghz_renault_v2_feed(SubGhzRenaultV2Decoder *decoder, bool level,
                            uint32_t duration, SubGhzRenaultV2Signal *signal);
uint32_t subghz_renault_v2_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions);
uint32_t subghz_renault_v2_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions);

#endif
