/* See COPYING.txt for license details. */

#ifndef SUBGHZ_SOMFY_IOHC_H
#define SUBGHZ_SOMFY_IOHC_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#define SOMFY_IOHC_MAX_MESSAGE_BYTES 34u

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint16_t counter;
    uint16_t bit_count;
    uint8_t button;
    uint8_t raw[SOMFY_IOHC_MAX_MESSAGE_BYTES];
} SomfyIohcSignal;

bool somfy_iohc_decode_message(const uint8_t *message, uint8_t byte_count,
                               SomfyIohcSignal *signal);
bool somfy_iohc_decode_pcm(const uint16_t *pulse_times, uint16_t pulse_count,
                           SomfyIohcSignal *signal);
uint32_t somfy_iohc_required_pairs(const SubGhzKeyParams *params,
                                   uint8_t repetitions);
uint32_t somfy_iohc_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                           uint32_t max_pairs, uint8_t repetitions);

#endif
