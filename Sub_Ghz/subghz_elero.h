/* See COPYING.txt for license details. */

#ifndef SUBGHZ_ELERO_H
#define SUBGHZ_ELERO_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ELERO_MAX_FRAME_BYTES 40u

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint16_t bit_count;
    uint8_t counter;
    uint8_t button;
    uint8_t raw[ELERO_MAX_FRAME_BYTES];
} EleroSignal;

bool elero_decode_frame(const uint8_t *whitened, uint8_t byte_count,
                        EleroSignal *signal);
bool elero_decode_pcm(const uint16_t *pulse_times, uint16_t pulse_count,
                      EleroSignal *signal);
uint32_t elero_required_pairs(const SubGhzKeyParams *params,
                              uint8_t repetitions);
uint32_t elero_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                      uint32_t max_pairs, uint8_t repetitions);

#ifdef __cplusplus
}
#endif

#endif
