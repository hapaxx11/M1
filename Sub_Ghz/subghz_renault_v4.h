/* See COPYING.txt for license details. */

#ifndef SUBGHZ_RENAULT_V4_H
#define SUBGHZ_RENAULT_V4_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t tail;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzRenaultV4Signal;

typedef struct {
    uint8_t bits[128];
    uint8_t last_key[11];
    uint8_t bit_count;
    uint8_t man_state;
    bool synced;
    bool last_valid;
} SubGhzRenaultV4Decoder;

void subghz_renault_v4_init(SubGhzRenaultV4Decoder *decoder);
bool subghz_renault_v4_feed(SubGhzRenaultV4Decoder *decoder, bool level,
                            uint32_t duration, SubGhzRenaultV4Signal *signal);

#endif
