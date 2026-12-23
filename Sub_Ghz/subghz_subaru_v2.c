/* See COPYING.txt for license details. */

/* Subaru V2 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_subaru_v2.h"
#include "subghz_manchester_row.h"
#include <string.h>

static bool plain_bit(const SubGhzSubaruV2Decoder *decoder, uint8_t phase,
                      uint16_t index, bool *bit)
{
    const uint16_t position = phase + 2u * index;
    if (position + 1u >= decoder->count)
        return false;
    const bool first = decoder->halves[position] != 0u;
    const bool second = decoder->halves[position + 1u] != 0u;
    if (first == second)
        return false;
    *bit = first;
    return true;
}

static uint16_t plain_count(const SubGhzSubaruV2Decoder *decoder, uint8_t phase)
{
    uint16_t count = 0;
    bool bit;
    while (plain_bit(decoder, phase, count, &bit))
        count++;
    return count;
}

static bool differential_bit(const SubGhzSubaruV2Decoder *decoder, uint8_t phase,
                             uint16_t index, bool *bit)
{
    bool previous;
    bool current;
    if (!plain_bit(decoder, phase, index, &previous) ||
        !plain_bit(decoder, phase, index + 1u, &current))
        return false;
    *bit = previous != current;
    return true;
}

static bool subaru_frame(SubGhzSubaruV2Decoder *decoder, uint8_t phase,
                         SubGhzSubaruV2Signal *signal)
{
    const uint16_t plain = plain_count(decoder, phase);
    if (plain < 137u)
        return false;
    const uint16_t count = plain - 1u;
    uint16_t i = 0;
    while (i < count) {
        bool bit;
        if (!differential_bit(decoder, phase, i, &bit))
            return false;
        if (bit) {
            i++;
            continue;
        }
        const uint16_t start = i;
        while (i < count) {
            if (!differential_bit(decoder, phase, i, &bit))
                return false;
            if (bit)
                break;
            i++;
        }
        const uint16_t run = i - start;
        if (run < 8u || run > 24u || i + 128u > count || start + 128u >= count)
            continue;
        bool next;
        bool before;
        if (!differential_bit(decoder, phase, start + 128u, &next) || next ||
            !differential_bit(decoder, phase, start + 127u, &before) || !before)
            continue;
        uint8_t bytes[16] = {0};
        for (uint16_t k = 0; k < 128u; k++) {
            if (!differential_bit(decoder, phase, i + k, &bit))
                return false;
            if (bit)
                bytes[k / 8u] |= 0x80u >> (k % 8u);
        }
        memset(signal, 0, sizeof(*signal));
        for (uint8_t k = 0; k < 8u; k++) {
            signal->data = (signal->data << 8) | bytes[k];
            signal->key2 = (signal->key2 << 8) | bytes[k + 8u];
        }
        signal->serial = ((uint32_t)bytes[8] << 24) |
                         ((uint32_t)bytes[9] << 16) |
                         ((uint32_t)bytes[10] << 8) | bytes[11];
        return true;
    }
    return false;
}

static bool flush(SubGhzSubaruV2Decoder *decoder, SubGhzSubaruV2Signal *signal)
{
    bool found = false;
    if (!decoder->overflow && decoder->count >= 272u) {
        for (uint8_t phase = 0; phase < 2u && !found; phase++)
            found = subaru_frame(decoder, phase, signal);
    }
    decoder->count = 0;
    decoder->overflow = false;
    return found;
}

void subghz_subaru_v2_init(SubGhzSubaruV2Decoder *decoder)
{
    decoder->count = 0;
    decoder->overflow = false;
}

bool subghz_subaru_v2_feed(SubGhzSubaruV2Decoder *decoder, bool level,
                           uint32_t duration, SubGhzSubaruV2Signal *signal)
{
    uint8_t units;
    if (duration >= 400u && duration <= 1050u)
        units = 1;
    else if (duration > 1050u && duration <= 1750u)
        units = 2;
    else
        return flush(decoder, signal);
    if (decoder->count + units > SUBARU_V2_MAX_HALVES) {
        decoder->overflow = true;
        return false;
    }
    for (uint8_t i = 0; i < units; i++)
        decoder->halves[decoder->count++] = level;
    return false;
}

static uint32_t subaru_v2_write(const SubGhzKeyParams *params, SubGhzRawPair *out,
                                uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t i = 0; i < 40u; i++) {
        subghz_manchester_row_add(out, &pos, &low, true, 700u);
        subghz_manchester_row_add(out, &pos, &low, false, 700u);
    }
    bool plain = true;
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 128u; i++) {
            const bool bit = i < 64u
                ? ((params->key_value >> (63u - i)) & 1u) != 0u
                : ((params->key2 >> (127u - i)) & 1u) != 0u;
            if (bit)
                plain = !plain;
            subghz_manchester_row_add(out, &pos, &low, plain, 700u);
            subghz_manchester_row_add(out, &pos, &low, !plain, 700u);
        }
    }
    subghz_manchester_row_add(out, &pos, &low, false, 20000u);
    return pos + 1u;
}

uint32_t subghz_subaru_v2_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions)
{
    if (!params || params->bit_count != 128u || !params->key2_present ||
        repetitions == 0u)
        return 0u;
    return subaru_v2_write(params, NULL, repetitions);
}

uint32_t subghz_subaru_v2_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions)
{
    const uint32_t required = subghz_subaru_v2_required_pairs(params, repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0u;
    return subaru_v2_write(params, out, repetitions);
}
