/* See COPYING.txt for license details. */

#ifndef SUBGHZ_AUTO_BURST_H
#define SUBGHZ_AUTO_BURST_H

#include "subghz_burst.h"

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint16_t bit_count;
    uint8_t button;
} SubGhzAutoBurstSignal;

typedef struct {
    SubGhzBurstReader reader;
} RenaultOneButtonDecoder;

typedef struct {
    SubGhzBurstReader reader;
    uint64_t clock;
    uint64_t last_data;
    uint64_t last_time;
    bool last_valid;
} IsuzuStaticDecoder;

void renault_one_button_init(RenaultOneButtonDecoder *decoder);
void renault_one_button_reset(RenaultOneButtonDecoder *decoder);
bool renault_one_button_feed(RenaultOneButtonDecoder *decoder, bool level,
                             uint32_t duration, SubGhzAutoBurstSignal *signal);
bool renault_one_button_flush(RenaultOneButtonDecoder *decoder,
                              SubGhzAutoBurstSignal *signal);

void isuzu_static_init(IsuzuStaticDecoder *decoder);
void isuzu_static_reset(IsuzuStaticDecoder *decoder);
bool isuzu_static_feed(IsuzuStaticDecoder *decoder, bool level,
                       uint32_t duration, SubGhzAutoBurstSignal *signal);
void subghz_auto_burst_reset(void);

#endif
