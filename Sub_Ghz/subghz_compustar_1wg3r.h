/* See COPYING.txt for license details. */

#ifndef SUBGHZ_COMPUSTAR_1WG3R_H
#define SUBGHZ_COMPUSTAR_1WG3R_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint8_t button;
    bool extra;
} SubGhzCompustarSignal;

typedef struct {
    uint64_t data;
    uint64_t previous;
    uint16_t count;
    bool previous_valid;
} SubGhzCompustarDecoder;

void subghz_compustar_init(SubGhzCompustarDecoder *decoder);
bool subghz_compustar_feed(SubGhzCompustarDecoder *decoder, bool level,
                           uint32_t duration, SubGhzCompustarSignal *signal);
bool subghz_compustar_validate(uint64_t data, SubGhzCompustarSignal *signal);
bool subghz_compustar_validate_key(uint64_t key, SubGhzCompustarSignal *signal);
bool subghz_compustar_is_valid_frame(uint64_t frame);
uint32_t subghz_compustar_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions);
uint32_t subghz_compustar_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions);

#endif
