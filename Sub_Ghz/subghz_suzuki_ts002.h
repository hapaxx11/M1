/* See COPYING.txt for license details. */

#ifndef SUBGHZ_SUZUKI_TS002_H
#define SUBGHZ_SUZUKI_TS002_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    uint8_t tail;
    bool crc_valid;
} SubGhzSuzukiTs002Signal;

typedef enum {
    SuzukiTs002Idle = 0,
    SuzukiTs002SyncLow,
    SuzukiTs002High,
    SuzukiTs002Low,
} SubGhzSuzukiTs002Step;

typedef struct {
    uint64_t data;
    uint32_t high;
    uint16_t count;
    uint8_t tail;
    SubGhzSuzukiTs002Step step;
} SubGhzSuzukiTs002Decoder;

void subghz_suzuki_ts002_init(SubGhzSuzukiTs002Decoder *decoder);
bool subghz_suzuki_ts002_feed(SubGhzSuzukiTs002Decoder *decoder, bool level,
                              uint32_t duration, SubGhzSuzukiTs002Signal *signal);
bool subghz_suzuki_ts002_read_key(uint64_t data, uint8_t tail,
                                  SubGhzSuzukiTs002Signal *signal);
uint32_t subghz_suzuki_ts002_required_pairs(const SubGhzKeyParams *params,
                                            uint8_t repetitions);
uint32_t subghz_suzuki_ts002_encode(const SubGhzKeyParams *params,
                                    SubGhzRawPair *out, uint32_t max_pairs,
                                    uint8_t repetitions);

#endif
