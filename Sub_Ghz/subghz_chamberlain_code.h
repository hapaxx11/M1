/* See COPYING.txt for license details. */

#ifndef SUBGHZ_CHAMBERLAIN_CODE_H
#define SUBGHZ_CHAMBERLAIN_CODE_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t data;
    uint8_t bit_count;
    bool tristate;
} SubGhzChamberlainSignal;

typedef struct {
    uint64_t decode_data;
    uint32_t te_last;
    uint32_t gap;
    uint32_t unit;
    uint32_t unit_sum;
    uint32_t unit_count;
    uint8_t decode_count;
    uint8_t step;
} SubGhzChamberlainDecoder;

void subghz_chamberlain_decoder_reset(SubGhzChamberlainDecoder *decoder);
bool subghz_chamberlain_decoder_feed(SubGhzChamberlainDecoder *decoder,
                                     bool level, uint32_t duration,
                                     SubGhzChamberlainSignal *signal);
uint32_t subghz_chamberlain_required_pairs(const SubGhzKeyParams *params,
                                           bool tristate, uint8_t repetitions);
uint32_t subghz_chamberlain_encode(const SubGhzKeyParams *params, bool tristate,
                                   SubGhzRawPair *out, uint32_t max_pairs,
                                   uint8_t repetitions);

#ifdef __cplusplus
}
#endif

#endif
