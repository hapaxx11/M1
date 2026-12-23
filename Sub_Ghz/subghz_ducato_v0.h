/* See COPYING.txt for license details. */

#ifndef SUBGHZ_DUCATO_V0_H
#define SUBGHZ_DUCATO_V0_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint8_t button;
    uint8_t crc;
    bool crc_valid;
} SubGhzDucatoV0Signal;

typedef struct {
    uint64_t data;
    uint16_t preamble_count;
    uint8_t crc;
    uint8_t count;
    uint8_t step;
    uint8_t manchester;
} SubGhzDucatoV0Decoder;

void subghz_ducato_v0_init(SubGhzDucatoV0Decoder *decoder);
bool subghz_ducato_v0_feed(SubGhzDucatoV0Decoder *decoder, bool level,
                           uint32_t duration, SubGhzDucatoV0Signal *signal);
uint32_t subghz_ducato_v0_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions);
uint32_t subghz_ducato_v0_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions);

#endif
