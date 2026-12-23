/* See COPYING.txt for license details. */

/* Opel V0 burst-width decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_opel_v0.h"
#include "subghz_manchester_row.h"
#include <string.h>

void subghz_opel_v0_init(SubGhzOpelV0Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static void push_burst(SubGhzOpelV0Decoder *decoder)
{
    if (decoder->current_burst > 500u && decoder->bit_count < 150u) {
        decoder->widths[decoder->bit_count++] =
            decoder->current_burst > 0xFFFFu ? 0xFFFFu : decoder->current_burst;
    }
}

static bool process_frame(SubGhzOpelV0Decoder *decoder,
                          SubGhzOpelV0Signal *signal)
{
    const uint8_t count = decoder->bit_count < 96u ? decoder->bit_count : 96u;
    if (count < 62u || count > 66u)
        return false;
    uint64_t data = 0;
    uint32_t extra = 0;
    for (uint8_t i = 0; i < count; i++) {
        const uint8_t bit = decoder->widths[i] > 3200u;
        if (i < 64u)
            data = (data << 1) | bit;
        else
            extra = (extra << 1) | bit;
    }
    const uint64_t mask = count >= 64u ? UINT64_MAX : (1ULL << count) - 1u;
    const bool all_zero = data == 0u && extra == 0u;
    const bool all_one = data == mask &&
        (count <= 64u || extra == (1u << (count - 64u)) - 1u);
    if (all_zero || all_one)
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = count < 64u ? data << (64u - count) : data;
    signal->bit_count = count;
    if (count > 64u) {
        signal->extra = extra << (32u - (count - 64u));
        signal->extra_present = true;
    }
    return true;
}

bool subghz_opel_v0_feed(SubGhzOpelV0Decoder *decoder, bool level,
                         uint32_t duration, SubGhzOpelV0Signal *signal)
{
    switch (decoder->step) {
    case 0:
        if (level) {
            decoder->current_burst = duration;
            decoder->preamble = 0;
            decoder->bit_count = 0;
            decoder->step = 1;
        }
        break;
    case 1:
        if (level || duration < 120u) {
            decoder->current_burst += duration;
        } else if (duration < 7000u) {
            decoder->preamble += decoder->current_burst;
            if (decoder->preamble >= 50000u) {
                decoder->step = 2;
                decoder->bit_count = 0;
            }
            decoder->current_burst = 0;
        } else {
            decoder->step = 0;
        }
        break;
    case 2:
        if (level) {
            decoder->current_burst += duration;
            if (decoder->current_burst > 10000u) {
                const bool found = process_frame(decoder, signal);
                decoder->preamble = decoder->current_burst;
                decoder->current_burst = 0;
                decoder->bit_count = 0;
                decoder->step = 1;
                return found;
            }
        } else if (duration < 120u) {
            decoder->current_burst += duration;
        } else if (duration >= 4000u && duration <= 7000u) {
            push_burst(decoder);
            decoder->current_burst = 0;
        } else if (duration > 20000u) {
            push_burst(decoder);
            const bool found = process_frame(decoder, signal);
            subghz_opel_v0_init(decoder);
            return found;
        } else if (decoder->current_burst > 0u) {
            decoder->current_burst += duration;
        }
        break;
    default:
        subghz_opel_v0_init(decoder);
        break;
    }
    return false;
}

static uint32_t opel_v0_write(const SubGhzKeyParams *params, SubGhzRawPair *out,
                              uint8_t repetitions)
{
    const uint8_t count = params->bit_count;
    uint64_t data = 0;
    uint32_t extra = 0;
    for (uint8_t i = 0; i < count; i++) {
        const bool bit = i < 64u ? ((params->key_value >> (63u - i)) & 1u) != 0u
                                 : ((params->key2 >> (95u - i)) & 1u) != 0u;
        if (i < 64u)
            data = (data << 1) | bit;
        else
            extra = (extra << 1) | bit;
    }
    const uint64_t mask = count >= 64u ? UINT64_MAX : (1ULL << count) - 1u;
    const bool all_zero = data == 0u && extra == 0u;
    const bool all_one = data == mask &&
        (count <= 64u || extra == (1u << (count - 64u)) - 1u);
    if (all_zero || all_one)
        return 0u;
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        subghz_manchester_row_add(out, &pos, &low, true, 55000u);
        subghz_manchester_row_add(out, &pos, &low, false, 5400u);
        for (uint8_t i = 0; i < count; i++) {
            const bool bit = i < 64u ? ((params->key_value >> (63u - i)) & 1u) != 0u
                                     : ((params->key2 >> (95u - i)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, true, bit ? 3500u : 2500u);
            subghz_manchester_row_add(out, &pos, &low, false,
                                      i + 1u == count ? 25000u : 5400u);
        }
    }
    return pos + 1u;
}

uint32_t subghz_opel_v0_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions)
{
    if (!params || params->bit_count < 62u || params->bit_count > 66u ||
        (params->bit_count > 64u && !params->key2_present) || repetitions == 0u)
        return 0u;
    return opel_v0_write(params, NULL, repetitions);
}

uint32_t subghz_opel_v0_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions)
{
    const uint32_t required = subghz_opel_v0_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return opel_v0_write(params, out, repetitions);
}
