/* See COPYING.txt for license details. */

#ifndef SUBGHZ_BMW_V2_H
#define SUBGHZ_BMW_V2_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
} SubGhzBmwV2Signal;

typedef enum {
    BmwV2Reset = 0,
    BmwV2WaitGap,
    BmwV2Manchester,
} SubGhzBmwV2Step;

typedef struct {
    uint64_t decode_data;
    uint32_t te_last;
    uint8_t decode_count_bit;
    SubGhzBmwV2Step step;
} SubGhzBmwV2Decoder;

void subghz_bmw_v2_init(SubGhzBmwV2Decoder *decoder);
bool subghz_bmw_v2_feed(SubGhzBmwV2Decoder *decoder, bool level,
                        uint32_t duration, SubGhzBmwV2Signal *signal);

#endif
