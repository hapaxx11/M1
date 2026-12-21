/* See COPYING.txt for license details. */

#ifndef SUBGHZ_RENAULT_V1_ARF_H
#define SUBGHZ_RENAULT_V1_ARF_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t key2;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    uint8_t preamble;
    uint8_t tag;
    bool dynamic;
} SubGhzRenaultV1ArfSignal;

typedef struct {
    uint8_t bits[112];
    uint8_t bit_count;
    uint8_t step;
    uint8_t manchester_state;
    uint64_t last_data;
    uint32_t last_key2;
    uint8_t last_bit_count;
    uint64_t pending_data;
    uint32_t pending_key2;
    uint8_t pending_preamble;
    uint8_t pending_tag;
    bool pending;
} SubGhzRenaultV1ArfDecoder;

void subghz_renault_v1_arf_init(SubGhzRenaultV1ArfDecoder *decoder);
void subghz_renault_v1_arf_reset(SubGhzRenaultV1ArfDecoder *decoder);
bool subghz_renault_v1_arf_feed(SubGhzRenaultV1ArfDecoder *decoder, bool level,
                                uint32_t duration, SubGhzRenaultV1ArfSignal *signal);
bool subghz_renault_v1_arf_classify(uint64_t data, uint32_t key2,
                                    SubGhzRenaultV1ArfSignal *signal);
uint32_t subghz_renault_v1_arf_required_pairs(const SubGhzKeyParams *params,
                                              uint8_t repetitions);
uint32_t subghz_renault_v1_arf_encode(const SubGhzKeyParams *params,
                                      SubGhzRawPair *out, uint32_t max_pairs,
                                      uint8_t repetitions);

#endif
