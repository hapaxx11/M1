/* See COPYING.txt for license details. */

#ifndef SUBGHZ_VOLVO_S40_H
#define SUBGHZ_VOLVO_S40_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint16_t extra;
} SubGhzVolvoS40Signal;

typedef struct {
    uint64_t frame;
    uint8_t step;
    uint8_t pairs;
    uint8_t count;
    bool bit_one;
} SubGhzVolvoS40Decoder;

void subghz_volvo_s40_init(SubGhzVolvoS40Decoder *decoder);
bool subghz_volvo_s40_feed(SubGhzVolvoS40Decoder *decoder, bool level,
                           uint32_t duration, SubGhzVolvoS40Signal *signal);
bool subghz_volvo_s40_read_frame(uint64_t data, SubGhzVolvoS40Signal *signal);
uint32_t subghz_volvo_s40_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions);
uint32_t subghz_volvo_s40_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions);

#endif
