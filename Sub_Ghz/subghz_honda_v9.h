/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_V9_H
#define SUBGHZ_HONDA_V9_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint64_t tail;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    uint8_t bit_count;
} SubGhzHondaV9Signal;

typedef struct {
    uint8_t samples[512];
    uint16_t count;
} SubGhzHondaV9Decoder;

void subghz_honda_v9_init(SubGhzHondaV9Decoder *decoder);
bool subghz_honda_v9_feed(SubGhzHondaV9Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV9Signal *signal);
bool subghz_honda_v9_validate_frame(uint64_t data, uint64_t tail, uint8_t crc,
                                    uint8_t bits);
uint8_t subghz_honda_v9_received_crc(uint64_t data, uint64_t tail,
                                     uint8_t bits);

#endif
