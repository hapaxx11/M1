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

bool subghz_chrysler_car_validate(uint64_t data, SubGhzChryslerCarSignal *signal)
{
    return process(data, signal);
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

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || params->bit_count != 48u || repetitions != 1u)
        return 0u;
    SubGhzChryslerCarSignal signal;
    if (!subghz_chrysler_car_validate(params->key_value, &signal))
        return 0u;
    const uint32_t count = 1u + 25u + 49u + 48u;
    if (!out)
        return count;
    if (count > max_pairs)
        return 0u;
    uint32_t pos = 0;
    out[pos].high_us = 7377u;
    out[pos++].low_us = 4128u;
    for (uint8_t i = 0; i < 25u; i++) {
        out[pos].high_us = 350u;
        out[pos++].low_us = i == 24u ? 16300u : 3830u;
    }
    for (uint8_t packet = 0; packet < 2u; packet++) {
        const uint8_t bits = packet == 0u ? 49u : 48u;
        for (uint8_t i = 0; i < bits; i++) {
            const bool bit = i < 48u
                ? ((params->key_value >> (47u - i)) & 1u) != 0u : true;
            out[pos].high_us = bit ? 350u : 700u;
            out[pos++].low_us = i + 1u == bits
                ? (packet == 0u ? 16290u : 80000u)
                : (bit ? 3830u : 3510u);
        }
    }
    return count;
}

uint32_t subghz_chrysler_car_required_pairs(const SubGhzKeyParams *params,
                                            uint8_t repetitions)
{
    return encode_internal(params, NULL, 0u, repetitions);
}

uint32_t subghz_chrysler_car_encode(const SubGhzKeyParams *params,
                                    SubGhzRawPair *out, uint32_t max_pairs,
                                    uint8_t repetitions)
{
    if (!out)
        return 0u;
    return encode_internal(params, out, max_pairs, repetitions);
}
