/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_V5_H
#define SUBGHZ_HONDA_V5_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint16_t counter;
    uint16_t bit_count;
    uint8_t button;
    uint8_t tail[6];
} SubGhzHondaV5Signal;

typedef struct {
    uint16_t count;
    uint8_t step;
    uint8_t man_state;
    uint8_t bits[400];
} SubGhzHondaV5Decoder;

void subghz_honda_v5_init(SubGhzHondaV5Decoder *decoder);
bool subghz_honda_v5_feed(SubGhzHondaV5Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV5Signal *signal);
uint32_t subghz_honda_v5_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_honda_v5_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);

#endif
