/* See COPYING.txt for license details. */

/* BMW V2 codec adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_bmw_v2.h"
#include "subghz_manchester_row.h"
#include <string.h>

void subghz_bmw_v2_init(SubGhzBmwV2Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static bool try_emit(const SubGhzBmwV2Decoder *decoder, SubGhzBmwV2Signal *signal)
{
    if (decoder->decode_count_bit < 56u)
        return false;
    uint64_t data = decoder->decode_data;
    if (decoder->decode_count_bit > 56u)
        data >>= decoder->decode_count_bit - 56u;
    if (((data >> 48) & 0xFFu) != 0xCFu || (data & 0xFFu) != 0x3Au)
        return false;
    const uint32_t serial = (data >> 24) & 0xFFFFFFu;
    if (serial == 0u || serial == 0xFFFFFFu ||
        serial == 0x555555u || serial == 0xAAAAAAu)
        return false;
    signal->data = data & 0x00FFFFFFFFFFFFFFULL;
    signal->serial = serial;
    signal->counter = (data >> 8) & 0xFFFFu;
    return true;
}

static void start_gap(SubGhzBmwV2Decoder *decoder)
{
    decoder->step = BmwV2WaitGap;
    decoder->decode_data = 0;
    decoder->decode_count_bit = 0;
    decoder->te_last = 0;
}

static void add_bit(SubGhzBmwV2Decoder *decoder, bool level)
{
    decoder->decode_data = (decoder->decode_data << 1) | !level;
    decoder->decode_count_bit++;
}

bool subghz_bmw_v2_feed(SubGhzBmwV2Decoder *decoder, bool level,
                        uint32_t duration, SubGhzBmwV2Signal *signal)
{
    const uint32_t short_diff = duration > 500u ? duration - 500u : 500u - duration;
    const uint32_t long_diff = duration > 1000u ? duration - 1000u : 1000u - duration;
    const bool is_short = short_diff <= 150u;
    const bool is_long = long_diff <= 150u;
    switch (decoder->step) {
    case BmwV2Reset:
        if (!level && duration > 1700u)
            start_gap(decoder);
        return false;
    case BmwV2WaitGap:
        if (level) {
            if (is_short || is_long) {
                decoder->te_last = duration;
                decoder->step = BmwV2Manchester;
            } else {
                decoder->step = BmwV2Reset;
            }
        } else if (duration <= 1700u) {
            decoder->step = BmwV2Reset;
        }
        return false;
    case BmwV2Manchester:
        if (!is_short && !is_long) {
            const bool found = try_emit(decoder, signal);
            decoder->step = BmwV2Reset;
            if (!level && duration > 1700u)
                start_gap(decoder);
            return found;
        }
        if (is_short) {
            if (decoder->te_last == 0u) {
                decoder->te_last = duration;
            } else {
                add_bit(decoder, level);
                decoder->te_last = 0;
            }
        } else {
            add_bit(decoder, level);
            decoder->te_last = decoder->te_last != 0u ? 500u : 0u;
        }
        if (decoder->decode_count_bit > 64u) {
            const bool found = try_emit(decoder, signal);
            decoder->step = BmwV2Reset;
            return found;
        }
        return false;
    default:
        subghz_bmw_v2_init(decoder);
        return false;
    }
}

static bool bmw_v2_valid(const SubGhzKeyParams *params)
{
    if (!params || params->bit_count != 56u ||
        ((params->key_value >> 48) & 0xFFu) != 0xCFu ||
        (params->key_value & 0xFFu) != 0x3Au)
        return false;
    const uint32_t serial = (params->key_value >> 24) & 0xFFFFFFu;
    return serial != 0u && serial != 0xFFFFFFu &&
           serial != 0x555555u && serial != 0xAAAAAAu;
}

static uint32_t bmw_v2_write(uint64_t frame, SubGhzRawPair *out,
                             uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        subghz_manchester_row_add(out, &pos, &low, false, 2000u);
        subghz_manchester_row_add(out, &pos, &low, true, 500u);
        bool pending = true;
        bool previous = true;
        for (int8_t index = 55; index >= 0; index--) {
            const uint8_t wanted = (frame >> index) & 1u;
            bool found = false;
            for (uint8_t needed = 1; needed <= 3u && !found; needed++) {
                for (uint8_t combo = 0; combo < (1u << needed) && !found; combo++) {
                    bool sim_pending = pending;
                    bool sim_previous = previous;
                    bool levels[3];
                    uint32_t durations[3];
                    int got = -1;
                    uint8_t used = 0;
                    for (uint8_t k = 0; k < needed; k++) {
                        sim_previous = !sim_previous;
                        const bool long_pulse = ((combo >> k) & 1u) != 0u;
                        levels[k] = sim_previous;
                        durations[k] = long_pulse ? 1000u : 500u;
                        used++;
                        if (long_pulse || sim_pending)
                            got = !sim_previous;
                        sim_pending = long_pulse ? sim_pending : !sim_pending;
                        if (got >= 0)
                            break;
                    }
                    if (got == wanted) {
                        for (uint8_t k = 0; k < used; k++)
                            subghz_manchester_row_add(out, &pos, &low,
                                                      levels[k], durations[k]);
                        pending = sim_pending;
                        previous = sim_previous;
                        found = true;
                    }
                }
            }
        }
        subghz_manchester_row_add(out, &pos, &low, !previous, 3000u);
    }
    return pos + 1u;
}

uint32_t subghz_bmw_v2_required_pairs(const SubGhzKeyParams *params,
                                      uint8_t repetitions)
{
    if (!bmw_v2_valid(params) || repetitions == 0u)
        return 0u;
    return bmw_v2_write(params->key_value, NULL, repetitions);
}

uint32_t subghz_bmw_v2_encode(const SubGhzKeyParams *params,
                              SubGhzRawPair *out, uint32_t max_pairs,
                              uint8_t repetitions)
{
    const uint32_t required = subghz_bmw_v2_required_pairs(params, repetitions);
    if (!bmw_v2_valid(params) || !out || required == 0u || required > max_pairs)
        return 0u;
    return bmw_v2_write(params->key_value, out, repetitions);
}
