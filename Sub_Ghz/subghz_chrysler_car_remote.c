/* See COPYING.txt for license details. */

/* Chrysler car-remote decoder adapted from KAT/rtl_433 (BSD-3-Clause). */

#include "subghz_chrysler_car_remote.h"
#include "bit_util.h"
#include <string.h>

static bool process(uint64_t data, SubGhzChryslerCarSignal *signal)
{
    uint8_t raw[6];
    uint32_t sum = 0;
    for (uint8_t i = 0; i < 6u; i++) {
        const uint8_t wire = data >> (40u - 8u * i);
        raw[i] = ~reverse8(wire);
        if (i < 5u)
            sum += raw[i];
    }
    if ((sum & 0xFFu) != raw[5] || sum == 0u || sum == 0xFFu * 5u)
        return false;
    const uint8_t button = raw[4] >> 4;
    const bool multi = (raw[4] & 4u) != 0u;
    const uint8_t matches = __builtin_popcount(button & 7u);
    if (matches == 0u || (matches > 1u) != multi)
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->serial = ((uint32_t)raw[0] << 24) | ((uint32_t)raw[1] << 16) |
                     ((uint32_t)raw[2] << 8) | raw[3];
    signal->button = button;
    return true;
}

static bool close_row(SubGhzChryslerCarDecoder *decoder,
                      SubGhzChryslerCarSignal *signal)
{
    const uint64_t data = decoder->count == 48u ? decoder->data : decoder->data >> 1;
    const bool found = decoder->count >= 48u && process(data, signal);
    decoder->data = 0;
    decoder->count = 0;
    return found;
}

void subghz_chrysler_car_init(SubGhzChryslerCarDecoder *decoder)
{
    decoder->data = 0;
    decoder->count = 0;
}

bool subghz_chrysler_car_feed(SubGhzChryslerCarDecoder *decoder, bool level,
                              uint32_t duration, SubGhzChryslerCarSignal *signal)
{
    if (!level)
        return duration > 4200u ? close_row(decoder, signal) : false;
    if (duration > 250u && duration < 450u) {
        decoder->data = (decoder->data << 1) | 1u;
        decoder->count++;
        return false;
    }
    if (duration > 600u && duration < 800u) {
        decoder->data <<= 1;
        decoder->count++;
        return false;
    }
    if (duration > 7250u && duration < 7450u)
        return decoder->count != 0u ? close_row(decoder, signal) : false;
    if (duration <= 250u)
        return false;
    return close_row(decoder, signal);
}
