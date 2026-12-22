/* See COPYING.txt for license details. */

#ifndef SUBGHZ_ASTROSTART_2000_H
#define SUBGHZ_ASTROSTART_2000_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint8_t button;
} SubGhzAstrostartSignal;

typedef struct {
    uint8_t count;
    uint8_t bits[53];
    bool overflow;
    bool multiple_rows;
} SubGhzAstrostartDecoder;

void subghz_astrostart_init(SubGhzAstrostartDecoder *decoder);
bool subghz_astrostart_feed(SubGhzAstrostartDecoder *decoder, bool level,
                            uint32_t duration, SubGhzAstrostartSignal *signal);
bool subghz_astrostart_validate(uint64_t data, SubGhzAstrostartSignal *signal);
uint32_t subghz_astrostart_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions);
uint32_t subghz_astrostart_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions);

#endif
