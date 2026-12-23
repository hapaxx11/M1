/* See COPYING.txt for license details. */

#ifndef SUBGHZ_NICE_VARIANTS_H
#define SUBGHZ_NICE_VARIANTS_H

#include "subghz_key_encoder.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint16_t bit_count;
    uint8_t extra;
    uint8_t button;
    bool nice_one;
} NiceVariantSignal;

uint8_t nice_one_crc(uint64_t wire64);
uint32_t nice_one_tail(uint64_t frame, uint8_t parcel, uint8_t hold);
bool nice_variants_decode(const uint16_t *pulses, uint16_t count,
                          const uint8_t *table, NiceVariantSignal *signal);
uint32_t nice_variants_required_pairs(const SubGhzKeyParams *params,
                                      uint8_t repetitions);
uint32_t nice_variants_encode_with_table(const SubGhzKeyParams *params,
                                         SubGhzRawPair *out, uint32_t max_pairs,
                                         uint8_t repetitions, const uint8_t *table);
uint32_t nice_variants_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                              uint32_t max_pairs, uint8_t repetitions);

#endif
