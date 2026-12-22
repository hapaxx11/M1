/* See COPYING.txt for license details. */

#ifndef SUBGHZ_AUDIOVOX_PRO_OE3B_H
#define SUBGHZ_AUDIOVOX_PRO_OE3B_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint8_t button;
} SubGhzAudiovoxSignal;

typedef struct {
    uint64_t data;
    uint8_t count;
    bool overflow;
    bool multiple_rows;
} SubGhzAudiovoxDecoder;

void subghz_audiovox_init(SubGhzAudiovoxDecoder *decoder);
bool subghz_audiovox_feed(SubGhzAudiovoxDecoder *decoder, bool level,
                          uint32_t duration, SubGhzAudiovoxSignal *signal);
bool subghz_audiovox_validate(uint64_t data, SubGhzAudiovoxSignal *signal);
uint32_t subghz_audiovox_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_audiovox_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);

#endif
