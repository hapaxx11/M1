/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HCS_H
#define SUBGHZ_HCS_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint8_t extra;
    uint8_t button;
    uint8_t bit_count;
    uint8_t variant;
} HcsSignal;

bool hcs361_decode(const uint16_t *pulses, uint16_t count, HcsSignal *signal);
bool hcs362_decode(const uint16_t *pulses, uint16_t count, HcsSignal *signal);
bool hcs_identify(uint64_t data, char *manufacturer, size_t manufacturer_size,
                  uint16_t *counter);
uint32_t hcs_required_pairs(const SubGhzKeyParams *params, uint8_t repetitions);
uint32_t hcs_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                    uint32_t max_pairs, uint8_t repetitions);

#endif
