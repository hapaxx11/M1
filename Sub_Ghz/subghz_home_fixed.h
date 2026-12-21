/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HOME_FIXED_H
#define SUBGHZ_HOME_FIXED_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HomeFixedDoorbell32 = 0,
    HomeFixedKeyFinder2,
    HomeFixedHt680,
} HomeFixedProtocol;

typedef struct {
    uint64_t decode_data;
    uint32_t last_data;
    uint32_t te_last;
    uint32_t te;
    uint32_t pending_high;
    uint8_t decode_count;
    uint8_t step;
} HomeFixedDecoder;

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint32_t te;
    uint8_t button;
    uint8_t bit_count;
} HomeFixedSignal;

void home_fixed_decoder_reset(HomeFixedDecoder *decoder);
bool home_fixed_feed(HomeFixedDecoder *decoder, HomeFixedProtocol protocol,
                     bool level, uint32_t duration, HomeFixedSignal *signal);
uint32_t home_fixed_required_pairs(HomeFixedProtocol protocol,
                                   const SubGhzKeyParams *params,
                                   uint8_t repetitions);
uint32_t home_fixed_encode(HomeFixedProtocol protocol,
                           const SubGhzKeyParams *params, SubGhzRawPair *out,
                           uint32_t max_pairs, uint8_t repetitions);
void subghz_home_fixed_reset(void);

#ifdef __cplusplus
}
#endif

#endif
