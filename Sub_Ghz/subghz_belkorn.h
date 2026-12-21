/* See COPYING.txt for license details. */

#ifndef SUBGHZ_BELKORN_H
#define SUBGHZ_BELKORN_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t data;
    uint64_t data2;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} BelKornSignal;

typedef struct {
    uint64_t data;
    uint64_t decode_data;
    uint8_t decode_count;
    uint8_t step;
} BelKornDecoder;

void belkorn_decoder_reset(BelKornDecoder *decoder);
bool belkorn_feed(BelKornDecoder *decoder, bool level, uint32_t duration,
                  BelKornSignal *signal);
bool belkorn_decode_key(uint64_t data, uint64_t data2, BelKornSignal *signal);
bool belkorn_create_data(uint64_t serial, uint8_t button, uint16_t counter,
                         uint64_t *data, uint64_t *data2);
uint32_t belkorn_required_pairs(const SubGhzKeyParams *params,
                                uint8_t repetitions);
uint32_t belkorn_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                        uint32_t max_pairs, uint8_t repetitions);
void subghz_belkorn_reset(void);

#ifdef __cplusplus
}
#endif

#endif
