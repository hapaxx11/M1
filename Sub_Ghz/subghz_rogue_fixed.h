/* See COPYING.txt for license details. */

#ifndef SUBGHZ_ROGUE_FIXED_H
#define SUBGHZ_ROGUE_FIXED_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    RogueFixedFreezer = 0,
    RogueFixedFaacTm,
    RogueFixedProteco,
} RogueFixedProtocol;

typedef struct {
    uint64_t decode_data;
    uint64_t last_data;
    uint32_t te_last;
    uint32_t te;
    uint32_t guard;
    uint8_t decode_count;
    uint8_t step;
} RogueFixedDecoder;

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint32_t te;
    uint8_t button;
    uint8_t bit_count;
} RogueFixedSignal;

void rogue_fixed_decoder_reset(RogueFixedDecoder *decoder);
bool rogue_fixed_feed(RogueFixedDecoder *decoder, RogueFixedProtocol protocol,
                      bool level, uint32_t duration, RogueFixedSignal *signal);
uint32_t rogue_fixed_required_pairs(RogueFixedProtocol protocol,
                                    const SubGhzKeyParams *params,
                                    uint8_t repetitions);
uint32_t rogue_fixed_encode(RogueFixedProtocol protocol,
                            const SubGhzKeyParams *params, SubGhzRawPair *out,
                            uint32_t max_pairs, uint8_t repetitions);
void subghz_rogue_fixed_reset(void);

#ifdef __cplusplus
}
#endif

#endif
