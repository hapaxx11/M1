/* See COPYING.txt for license details. */

#ifndef SUBGHZ_SUBARU_V2_H
#define SUBGHZ_SUBARU_V2_H

#include <stdbool.h>
#include <stdint.h>

#define SUBARU_V2_MAX_HALVES 2560u

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
} SubGhzSubaruV2Signal;

typedef struct {
    uint16_t count;
    bool overflow;
    uint8_t halves[SUBARU_V2_MAX_HALVES];
} SubGhzSubaruV2Decoder;

void subghz_subaru_v2_init(SubGhzSubaruV2Decoder *decoder);
bool subghz_subaru_v2_feed(SubGhzSubaruV2Decoder *decoder, bool level,
                           uint32_t duration, SubGhzSubaruV2Signal *signal);

#endif
