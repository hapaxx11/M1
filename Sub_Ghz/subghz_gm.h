/* See COPYING.txt for license details. */

#ifndef SUBGHZ_GM_H
#define SUBGHZ_GM_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzGmSignal;

typedef struct {
    uint8_t bits[14];
    uint16_t bit_count;
    uint8_t last[14];
    bool last_valid;
    bool active;
} SubGhzGmDecoder;

void subghz_gm_init(SubGhzGmDecoder *decoder);
bool subghz_gm_feed(SubGhzGmDecoder *decoder, bool level, uint32_t duration,
                    SubGhzGmSignal *signal);
uint32_t subghz_gm_required_pairs(const SubGhzKeyParams *params,
                                  uint8_t repetitions);
uint32_t subghz_gm_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                          uint32_t max_pairs, uint8_t repetitions);

#endif
