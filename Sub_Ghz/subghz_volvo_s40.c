/* See COPYING.txt for license details. */

/* Volvo S40 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_volvo_s40.h"
#include <string.h>

static uint8_t reverse8(uint8_t value)
{
    value = (value >> 4) | (value << 4);
    value = ((value & 0xCCu) >> 2) | ((value & 0x33u) << 2);
    return ((value & 0xAAu) >> 1) | ((value & 0x55u) << 1);
}

bool subghz_volvo_s40_read_frame(uint64_t data, SubGhzVolvoS40Signal *signal)
{
    uint8_t frame[8], bytes[8], plain[6];
    for (uint8_t i = 0; i < 8u; i++)
        frame[i] = data >> (56u - 8u * i);
    const uint8_t sum = reverse8(frame[0]);
    for (uint8_t i = 0; i < 7u; i++)
        bytes[i + 1u] = (sum & 1u) ? frame[7u - i] : reverse8(frame[i + 1u]);
    const uint8_t n = bytes[1];
    uint8_t total = n;
    for (uint8_t i = 0; i < 6u; i++) {
        plain[i] = bytes[i + 2u] ^ n;
        total += plain[i];
    }
    const uint32_t serial = ((uint32_t)plain[0] << 24) | ((uint32_t)plain[1] << 16) |
                            ((uint32_t)plain[2] << 8) | plain[3];
    if (total != sum || serial == 0u || serial == UINT32_MAX)
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->serial = serial;
    signal->counter = n;
    signal->extra = ((uint16_t)plain[4] << 8) | plain[5];
    return true;
}

static bool zero_carrier(uint32_t duration)
{
    return duration >= 150u && duration <= 450u;
}

static bool one_carrier(uint32_t duration)
{
    return duration >= 451u && duration <= 750u;
}

static bool bit_pause(uint32_t duration)
{
    return duration >= 3000u && duration <= 4100u;
}

static void restart(SubGhzVolvoS40Decoder *decoder, bool level, uint32_t duration)
{
    decoder->pairs = 0;
    decoder->step = level && zero_carrier(duration) ? 1u : 0u;
}

void subghz_volvo_s40_init(SubGhzVolvoS40Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

bool subghz_volvo_s40_feed(SubGhzVolvoS40Decoder *decoder, bool level,
                           uint32_t duration, SubGhzVolvoS40Signal *signal)
{
    switch (decoder->step) {
    case 0:
        restart(decoder, level, duration);
        break;
    case 1:
        if (!level && bit_pause(duration)) {
            decoder->pairs++;
            decoder->step = 2;
        } else if (!level && decoder->pairs >= 16u &&
                   duration >= 12000u && duration <= 20000u) {
            decoder->step = 3;
            decoder->frame = 0;
            decoder->count = 0;
        } else {
            restart(decoder, level, duration);
        }
        break;
    case 2:
        if (level && zero_carrier(duration))
            decoder->step = 1;
        else
            restart(decoder, level, duration);
        break;
    case 3:
        if (level && zero_carrier(duration)) {
            decoder->bit_one = false;
            decoder->step = 4;
        } else if (level && one_carrier(duration)) {
            decoder->bit_one = true;
            decoder->step = 4;
        } else {
            restart(decoder, level, duration);
        }
        break;
    default:
        if (!level && bit_pause(duration) && decoder->count < 64u) {
            decoder->frame = (decoder->frame << 1) | decoder->bit_one;
            decoder->count++;
            decoder->step = 3;
        } else if (!level && duration > 8000u && decoder->count == 64u &&
                   !decoder->bit_one) {
            decoder->step = 0;
            return subghz_volvo_s40_read_frame(decoder->frame, signal);
        } else {
            restart(decoder, level, duration);
        }
        break;
    }
    return false;
}

uint32_t subghz_volvo_s40_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions)
{
    if (!params || params->bit_count != 64u || repetitions == 0u)
        return 0u;
    SubGhzVolvoS40Signal signal;
    if (!subghz_volvo_s40_read_frame(params->key_value, &signal))
        return 0u;
    return 155u * repetitions;
}

uint32_t subghz_volvo_s40_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions)
{
    const uint32_t required = subghz_volvo_s40_required_pairs(params, repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0u;
    uint32_t pos = 0;
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 24u; i++) {
            out[pos].high_us = 300u;
            out[pos++].low_us = 3700u;
        }
        out[pos].high_us = 300u;
        out[pos++].low_us = 15900u;
        for (uint8_t copy = 0; copy < 2u; copy++) {
            for (int8_t i = 63; i >= 0; i--) {
                const bool one = ((params->key_value >> i) & 1u) != 0u;
                out[pos].high_us = one ? 600u : 300u;
                out[pos++].low_us = one ? 3400u : 3700u;
            }
            out[pos].high_us = 300u;
            out[pos++].low_us = copy == 0u ? 15900u : 100000u;
        }
    }
    return pos;
}
