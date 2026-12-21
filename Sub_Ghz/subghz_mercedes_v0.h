/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MERCEDES_V0_H
#define SUBGHZ_MERCEDES_V0_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint8_t button;
} SubGhzMercedesSignal;

typedef struct {
    uint64_t high;
    uint64_t low;
    uint16_t preamble_edges;
    uint8_t bit_count;
    int8_t pair_chip;
    bool active;
    bool sync_pending;
    bool invert;
    bool have_level;
    bool last_level;
} SubGhzMercedesDecoder;

void subghz_mercedes_init(SubGhzMercedesDecoder *decoder);
bool subghz_mercedes_feed(SubGhzMercedesDecoder *decoder, bool level,
                          uint32_t duration, SubGhzMercedesSignal *signal);
uint32_t subghz_mercedes_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_mercedes_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);

#endif
