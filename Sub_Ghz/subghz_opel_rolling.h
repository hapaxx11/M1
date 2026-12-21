/* See COPYING.txt for license details. */

#ifndef SUBGHZ_OPEL_ROLLING_H
#define SUBGHZ_OPEL_ROLLING_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint32_t plain;
    uint16_t counter;
    uint8_t button;
    uint8_t bit_count;
} SubGhzOpelRollingSignal;

typedef struct {
    uint64_t frame;
    uint8_t count;
    uint8_t step;
    uint8_t lead;
    bool long_half;
} SubGhzOpelRollingDecoder;

void subghz_opel_rolling_init(SubGhzOpelRollingDecoder *decoder);
bool subghz_opel_rolling_feed(SubGhzOpelRollingDecoder *decoder, bool level,
                              uint32_t duration, SubGhzOpelRollingSignal *signal);
bool subghz_opel_rolling_flush(SubGhzOpelRollingDecoder *decoder,
                               SubGhzOpelRollingSignal *signal);
uint64_t subghz_opel_rolling_next_key(uint64_t data, uint8_t command, bool *valid);
uint32_t subghz_opel_rolling_required_pairs(const SubGhzKeyParams *params,
                                            uint8_t repetitions);
uint32_t subghz_opel_rolling_encode(const SubGhzKeyParams *params,
                                    SubGhzRawPair *out, uint32_t max_pairs,
                                    uint8_t repetitions);

#endif
