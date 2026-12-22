/* See COPYING.txt for license details. */

#ifndef SUBGHZ_CHRYSLER_CAR_REMOTE_H
#define SUBGHZ_CHRYSLER_CAR_REMOTE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint8_t button;
} SubGhzChryslerCarSignal;

typedef struct {
    uint64_t data;
    uint16_t count;
} SubGhzChryslerCarDecoder;

void subghz_chrysler_car_init(SubGhzChryslerCarDecoder *decoder);
bool subghz_chrysler_car_feed(SubGhzChryslerCarDecoder *decoder, bool level,
                              uint32_t duration, SubGhzChryslerCarSignal *signal);

#endif
