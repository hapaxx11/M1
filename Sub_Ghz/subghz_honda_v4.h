/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_V4_H
#define SUBGHZ_HONDA_V4_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzHondaV4Signal;

typedef struct {
    uint64_t data;
    uint32_t last_low;
    uint8_t count;
    uint8_t preamble;
    uint8_t step;
} SubGhzHondaV4Decoder;

void subghz_honda_v4_init(SubGhzHondaV4Decoder *decoder);
bool subghz_honda_v4_feed(SubGhzHondaV4Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV4Signal *signal);
uint32_t subghz_honda_v4_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_honda_v4_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);

#endif
