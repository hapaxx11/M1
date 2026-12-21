/* See COPYING.txt for license details. */

#ifndef SUBGHZ_DATSUN_LADA_H
#define SUBGHZ_DATSUN_LADA_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t key2;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    bool verified;
} SubGhzDatsunLadaSignal;

typedef struct {
    uint32_t te_last;
    uint8_t raw[11];
    uint16_t short_run;
    uint16_t sync_run;
    uint8_t bit_count;
    bool step;
    bool marker;
    bool glue;
} SubGhzDatsunLadaDecoder;

void subghz_datsun_lada_init(SubGhzDatsunLadaDecoder *decoder);
bool subghz_datsun_lada_feed(SubGhzDatsunLadaDecoder *decoder, bool level,
                             uint32_t duration, SubGhzDatsunLadaSignal *signal);
bool subghz_datsun_lada_read_frame(uint64_t data, uint32_t tail,
                                   SubGhzDatsunLadaSignal *signal);
uint16_t subghz_datsun_lada_saved_counter(uint64_t data, uint32_t tail);
uint32_t subghz_datsun_lada_required_pairs(const SubGhzKeyParams *params,
                                           uint8_t repetitions);
uint32_t subghz_datsun_lada_encode(const SubGhzKeyParams *params,
                                   SubGhzRawPair *out, uint32_t max_pairs,
                                   uint8_t repetitions);

#endif
