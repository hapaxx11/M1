/* See COPYING.txt for license details. */

#ifndef SUBGHZ_PRASTEL_H
#define SUBGHZ_PRASTEL_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t decode_data;
    uint32_t te_last;
    uint8_t decode_count;
    uint8_t step;
} PrastelDecoder;

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    uint8_t raw_button;
} PrastelSignal;

void prastel_decoder_reset(PrastelDecoder *decoder);
bool prastel_feed(PrastelDecoder *decoder, bool level, uint32_t duration,
                  PrastelSignal *signal);
bool prastel_decode_key(uint64_t data, PrastelSignal *signal);
uint32_t prastel_required_pairs(const SubGhzKeyParams *params,
                                uint8_t repetitions);
uint32_t prastel_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                        uint32_t max_pairs, uint8_t repetitions);
void subghz_prastel_reset(void);

#ifdef __cplusplus
}
#endif

#endif
