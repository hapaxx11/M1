/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MAZDA_SIEMENS_H
#define SUBGHZ_MAZDA_SIEMENS_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzMazdaSiemensSignal;

typedef struct {
    uint16_t previous;
    uint16_t preamble_count;
    uint16_t bit_count;
    uint8_t step;
    uint8_t previous_state;
    uint8_t buffer[14];
} SubGhzMazdaSiemensDecoder;

void subghz_mazda_siemens_init(SubGhzMazdaSiemensDecoder *decoder);
bool subghz_mazda_siemens_feed(SubGhzMazdaSiemensDecoder *decoder, bool level,
                               uint32_t duration, SubGhzMazdaSiemensSignal *signal);
uint32_t subghz_mazda_siemens_required_pairs(const SubGhzKeyParams *params,
                                             uint8_t repetitions);
uint32_t subghz_mazda_siemens_encode(const SubGhzKeyParams *params,
                                     SubGhzRawPair *out, uint32_t max_pairs,
                                     uint8_t repetitions);

#endif
