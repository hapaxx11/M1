/* See COPYING.txt for license details. */

/* Honda V4 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_honda_v4.h"
#include "subghz_manchester_row.h"

static bool near(uint32_t duration, uint32_t expected, uint32_t tolerance)
{
    const uint32_t diff = duration > expected ? duration - expected : expected - duration;
    return diff < tolerance;
}

void subghz_honda_v4_init(SubGhzHondaV4Decoder *decoder)
{
    decoder->data = 0;
    decoder->last_low = 0;
    decoder->count = 0;
    decoder->preamble = 0;
    decoder->step = 0;
}

static bool publish(const SubGhzHondaV4Decoder *decoder, SubGhzHondaV4Signal *signal)
{
    const uint8_t button = decoder->data >> 24;
    if (decoder->count < 48u || (uint8_t)(decoder->data >> 16) != (uint8_t)(0xFFu - button))
        return false;
    signal->data = decoder->data;
    signal->serial = (decoder->data >> 32) & 0x7FFFFu;
    signal->button = button;
    signal->counter = decoder->data;
    return true;
}

bool subghz_honda_v4_feed(SubGhzHondaV4Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV4Signal *signal)
{
    const bool preamble = near(duration, 1500u, 300u);
    const bool data_width = near(duration, 750u, 200u) || near(duration, 1100u, 200u);
    bool found = false;
    switch (decoder->step) {
    case 0:
        if (!level && preamble) {
            decoder->preamble = 0;
            decoder->data = 0;
            decoder->count = 0;
            decoder->step = 1;
        }
        break;
    case 1:
        if (level && preamble) {
            decoder->preamble++;
            decoder->step = 2;
        } else {
            decoder->step = 0;
        }
        break;
    case 2:
        if (!level && preamble) {
            decoder->step = 1;
        } else if (!level && decoder->preamble >= 3u && data_width) {
            decoder->last_low = duration;
            decoder->data = 0;
            decoder->count = 0;
            decoder->step = 3;
        } else {
            decoder->step = 0;
        }
        break;
    case 3:
        if (level) {
            decoder->data = (decoder->data << 1) |
                            (near(decoder->last_low, 1100u, 200u) ? 1u : 0u);
            decoder->count++;
            if (decoder->count >= 51u) {
                found = publish(decoder, signal);
                decoder->step = 0;
            } else {
                decoder->step = 4;
            }
        } else {
            decoder->step = 0;
        }
        break;
    case 4:
        if (!level && data_width) {
            decoder->last_low = duration;
            decoder->step = 3;
        } else if (!level && preamble) {
            found = publish(decoder, signal);
            decoder->preamble = 0;
            decoder->data = 0;
            decoder->count = 0;
            decoder->step = 1;
        } else {
            if (!level)
                found = publish(decoder, signal);
            decoder->step = 0;
        }
        break;
    default:
        decoder->step = 0;
        break;
    }
    return found;
}

static bool honda_v4_valid(const SubGhzKeyParams *params)
{
    if (!params || params->bit_count != 51u)
        return false;
    const uint8_t button = params->key_value >> 24;
    return (uint8_t)(params->key_value >> 16) == (uint8_t)(0xFFu - button);
}

static uint32_t honda_v4_write(uint64_t data, SubGhzRawPair *out,
                               uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 4u; i++) {
            subghz_manchester_row_add(out, &pos, &low, false, 1500u);
            subghz_manchester_row_add(out, &pos, &low, true, 1500u);
        }
        for (int8_t i = 50; i >= 0; i--) {
            subghz_manchester_row_add(out, &pos, &low, false,
                                      ((data >> i) & 1u) ? 1100u : 750u);
            subghz_manchester_row_add(out, &pos, &low, true, 750u);
        }
        subghz_manchester_row_add(out, &pos, &low, false, 9000u);
    }
    return pos + 1u;
}

uint32_t subghz_honda_v4_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    if (!honda_v4_valid(params) || repetitions == 0u)
        return 0u;
    return honda_v4_write(params->key_value, NULL, repetitions);
}

uint32_t subghz_honda_v4_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    const uint32_t required = subghz_honda_v4_required_pairs(params, repetitions);
    if (!honda_v4_valid(params) || !out || required == 0u || required > max_pairs)
        return 0u;
    return honda_v4_write(params->key_value, out, repetitions);
}
