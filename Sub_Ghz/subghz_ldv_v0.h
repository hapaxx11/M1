/* See COPYING.txt for license details. */

#ifndef SUBGHZ_LDV_V0_H
#define SUBGHZ_LDV_V0_H

#include "subghz_manchester_decoder.h"

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzLdvV0Signal;

typedef struct {
    uint64_t data;
    uint64_t data_2;
    uint16_t preamble_count;
    uint8_t last_bit;
    uint8_t bit_count;
    uint8_t step;
    ManchesterState manchester;
} SubGhzLdvV0Decoder;

void subghz_ldv_v0_init(SubGhzLdvV0Decoder *decoder);
bool subghz_ldv_v0_feed(SubGhzLdvV0Decoder *decoder, bool level,
                        uint32_t duration, SubGhzLdvV0Signal *signal);
bool subghz_ldv_v0_valid_frame(uint64_t data, uint64_t tail);

#endif
