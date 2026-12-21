/* See COPYING.txt for license details. */

#ifndef SUBGHZ_JLR_V2_H
#define SUBGHZ_JLR_V2_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

#define JLR_V2_FRAME_BYTES 18u
#define JLR_V2_FRAME_BITS  144u
#define JLR_V2_TYPE_OPEN     0x27u
#define JLR_V2_TYPE_LOCKED   0x24u

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint32_t counter;
    uint8_t button;
    bool button_present;
    bool counter_present;
    bool encrypted;
} SubGhzJlrV2Signal;

bool m1_jlr_v2_parse_frame(const uint8_t raw[JLR_V2_FRAME_BYTES],
                           SubGhzJlrV2Signal *signal);
bool m1_jlr_v2_decode_pulses(const uint16_t *pulses, uint16_t pulse_count,
                             SubGhzJlrV2Signal *signal);
uint32_t subghz_jlr_v2_required_pairs(const SubGhzKeyParams *params,
                                      uint8_t repetitions);
uint32_t subghz_jlr_v2_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                              uint32_t max_pairs, uint8_t repetitions);

#ifdef __cplusplus
}
#endif

#endif
