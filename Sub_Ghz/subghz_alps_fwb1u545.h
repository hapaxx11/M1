/* See COPYING.txt for license details. */

#ifndef SUBGHZ_ALPS_FWB1U545_H
#define SUBGHZ_ALPS_FWB1U545_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint16_t extra;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzAlpsFwb1u545Signal;

typedef struct {
    uint32_t pulse;
    uint32_t time_since_last;
    uint16_t count;
    uint8_t bits[77];
    bool have_pulse;
    bool overflow;
} SubGhzAlpsFwb1u545Decoder;

void subghz_alps_fwb1u545_init(SubGhzAlpsFwb1u545Decoder *decoder);
bool subghz_alps_fwb1u545_feed(SubGhzAlpsFwb1u545Decoder *decoder, bool level,
                               uint32_t duration,
                               SubGhzAlpsFwb1u545Signal *signal);
bool subghz_alps_fwb1u545_validate(uint64_t data, uint16_t extra,
                                   SubGhzAlpsFwb1u545Signal *signal);
uint32_t subghz_alps_fwb1u545_required_pairs(const SubGhzKeyParams *params,
                                             uint8_t repetitions);
uint32_t subghz_alps_fwb1u545_encode(const SubGhzKeyParams *params,
                                     SubGhzRawPair *out, uint32_t max_pairs,
                                     uint8_t repetitions);

#endif
