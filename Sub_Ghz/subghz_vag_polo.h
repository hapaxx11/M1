/* See COPYING.txt for license details. */

#ifndef SUBGHZ_VAG_POLO_H
#define SUBGHZ_VAG_POLO_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_manchester_decoder.h"
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t header;
    uint8_t button;
} SubGhzVagPoloSignal;

typedef struct {
    uint8_t payload[10];
    uint16_t sync;
    uint16_t preamble_ones;
    uint8_t payload_bits;
    uint8_t step;
    ManchesterState manchester;
    bool atlas;
} SubGhzVagPoloDecoder;

void subghz_vag_polo_init(SubGhzVagPoloDecoder *decoder);
bool subghz_vag_polo_feed(SubGhzVagPoloDecoder *decoder, bool level,
                          uint32_t duration, SubGhzVagPoloSignal *signal);
uint32_t subghz_vag_polo_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_vag_polo_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);

#endif
