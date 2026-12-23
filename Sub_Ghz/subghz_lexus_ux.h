/* See COPYING.txt for license details. */

#ifndef SUBGHZ_LEXUS_UX_H
#define SUBGHZ_LEXUS_UX_H

#include "subghz_burst.h"
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint8_t button;
} SubGhzLexusUxSignal;

typedef struct {
    SubGhzBurstReader reader;
    uint8_t storage[2560];
    SubGhzBurstPulse pulses[2048];
} SubGhzLexusUxDecoder;

void subghz_lexus_ux_init(SubGhzLexusUxDecoder *decoder);
bool subghz_lexus_ux_feed(SubGhzLexusUxDecoder *decoder, bool level,
                          uint32_t duration, SubGhzLexusUxSignal *signal);
bool subghz_lexus_ux_flush(SubGhzLexusUxDecoder *decoder,
                           SubGhzLexusUxSignal *signal);
uint32_t subghz_lexus_ux_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_lexus_ux_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);

#endif
