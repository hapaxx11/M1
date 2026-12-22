/* See COPYING.txt for license details. */

#ifndef SUBGHZ_BMW_FZV_H
#define SUBGHZ_BMW_FZV_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t serial;
} SubGhzBmwFzvSignal;

typedef struct {
    uint8_t half_bits[512];
    uint16_t half_bit_count;
    uint64_t pending;
    uint64_t reported;
    bool pending_valid;
    bool reported_valid;
} SubGhzBmwFzvDecoder;

void subghz_bmw_fzv_init(SubGhzBmwFzvDecoder *decoder);
bool subghz_bmw_fzv_feed(SubGhzBmwFzvDecoder *decoder, bool level,
                         uint32_t duration, SubGhzBmwFzvSignal *signal);

#endif
