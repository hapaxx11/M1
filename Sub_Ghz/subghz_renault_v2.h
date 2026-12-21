/* See COPYING.txt for license details. */

#ifndef SUBGHZ_RENAULT_V2_H
#define SUBGHZ_RENAULT_V2_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t tail;
} SubGhzRenaultV2Signal;

typedef struct {
    uint8_t bits[200];
    uint8_t count;
    bool active;
    bool half_bit;
} SubGhzRenaultV2Decoder;

void subghz_renault_v2_init(SubGhzRenaultV2Decoder *decoder);
bool subghz_renault_v2_feed(SubGhzRenaultV2Decoder *decoder, bool level,
                            uint32_t duration, SubGhzRenaultV2Signal *signal);

#endif
