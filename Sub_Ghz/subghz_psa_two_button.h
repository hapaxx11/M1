/* See COPYING.txt for license details. */

#ifndef SUBGHZ_PSA_TWO_BUTTON_H
#define SUBGHZ_PSA_TWO_BUTTON_H

#include "subghz_key_encoder.h"
#include "subghz_burst.h"

typedef struct {
    uint64_t data;
    uint32_t extra;
    uint16_t counter;
    uint8_t button;
    bool verified;
} SubGhzPsaTwoButtonSignal;

typedef struct {
    SubGhzBurstReader reader;
    uint8_t storage[256];
    SubGhzBurstPulse pulses[256];
} SubGhzPsaTwoButtonDecoder;

void subghz_psa_two_button_init(SubGhzPsaTwoButtonDecoder *decoder);
bool subghz_psa_two_button_feed(SubGhzPsaTwoButtonDecoder *decoder, bool level,
                                uint32_t duration, SubGhzPsaTwoButtonSignal *signal);
uint32_t subghz_psa_two_button_required_pairs(const SubGhzKeyParams *params,
                                              uint8_t repetitions);
uint32_t subghz_psa_two_button_encode(const SubGhzKeyParams *params,
                                      SubGhzRawPair *out, uint32_t max_pairs,
                                      uint8_t repetitions);

#endif
