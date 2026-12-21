/* See COPYING.txt for license details. */

#ifndef SUBGHZ_CONTINENTAL_H
#define SUBGHZ_CONTINENTAL_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzContinentalSignal;

typedef struct {
    uint8_t samples[512];
    uint16_t count;
} SubGhzContinentalDecoder;

void subghz_continental_init(SubGhzContinentalDecoder *decoder);
bool subghz_continental_feed(SubGhzContinentalDecoder *decoder, bool level,
                             uint32_t duration, SubGhzContinentalSignal *signal);
bool subghz_continental_flush(SubGhzContinentalDecoder *decoder,
                              SubGhzContinentalSignal *signal);
bool subghz_continental_frame_in_half_bits(const uint8_t *samples,
                                           uint16_t count,
                                           SubGhzContinentalSignal *signal);
bool subghz_continental_validate_frame(uint64_t data, uint64_t tail,
                                       SubGhzContinentalSignal *signal);

#endif
