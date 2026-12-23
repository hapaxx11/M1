/* See COPYING.txt for license details. */

#ifndef SUBGHZ_ROJAFLEX_H
#define SUBGHZ_ROJAFLEX_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef enum {
    RojaFlexModelRemote = 0,
    RojaFlexModelShutter,
    RojaFlexModelBridge,
    RojaFlexModelOther,
} RojaFlexModel;

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint16_t bit_count;
    uint8_t button;
    RojaFlexModel model;
} RojaFlexSignal;

bool rojaflex_decode_frame(const uint8_t *message, uint16_t bit_count,
                           RojaFlexSignal *signal);
bool rojaflex_decode_pcm(const uint16_t *pulse_times, uint16_t pulse_count,
                         RojaFlexSignal *signal);
uint32_t rojaflex_required_pairs(const SubGhzKeyParams *params,
                                 uint8_t repetitions);
uint32_t rojaflex_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                         uint32_t max_pairs, uint8_t repetitions);

#endif
