/* See COPYING.txt for license details. */

#ifndef SUBGHZ_PPA_H
#define SUBGHZ_PPA_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SUBGHZ_PPA_STATIC_BITS  28u
#define SUBGHZ_PPA_ROLLING_BITS 56u

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint8_t bit_count;
    uint8_t button;
    bool counter_present;
} SubGhzPpaSignal;

typedef struct {
    uint64_t decode_data;
    uint32_t last_slow;
    uint32_t last_gap;
    uint16_t te_last;
    uint8_t decode_count_bit;
    uint8_t slow_repeats;
    uint8_t step;
    bool is_fast;
    bool rolling_seen;
    bool fast_emitted;
    bool static_emitted;
} SubGhzPpaDecoder;

void subghz_ppa_decoder_reset(SubGhzPpaDecoder *decoder);
bool subghz_ppa_decoder_feed(SubGhzPpaDecoder *decoder, bool level,
                             uint32_t duration, SubGhzPpaSignal *signal);
bool subghz_ppa_decode_key(uint64_t data, uint8_t bit_count,
                           SubGhzPpaSignal *signal);

uint32_t subghz_ppa_required_pairs(const SubGhzKeyParams *params,
                                   uint8_t repetitions);
uint32_t subghz_ppa_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                           uint32_t max_pairs, uint8_t repetitions);

void subghz_ppa_reset(void);

#ifdef __cplusplus
}
#endif

#endif
