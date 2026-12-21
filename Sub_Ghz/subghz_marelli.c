/* See COPYING.txt for license details. */

/* MARELLI saved-key replay adapted from KAT (BSD-3-Clause). */

#include "subghz_marelli.h"
#include <string.h>

static uint8_t crc8(const uint8_t *data)
{
    uint8_t crc = 3u;
    for (uint8_t i = 0; i < 12u; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x80u) ? (uint8_t)(crc << 1) ^ 1u : (uint8_t)(crc << 1);
    }
    return crc;
}

void subghz_marelli_rebuild_frame(uint64_t key, uint32_t extra, uint8_t bits,
                                  uint8_t raw[13])
{
    memset(raw, 0, 13);
    for (uint8_t i = 0; i < 8u; i++)
        raw[i] = key >> (56u - 8u * i);
    const uint8_t extra_bits = bits > 64u ? bits - 64u : 0u;
    const uint8_t count = extra_bits < 32u ? extra_bits : 32u;
    for (uint8_t i = 0; i < count; i++) {
        const uint8_t shift = extra_bits - 1u - i;
        if (shift < 32u && ((extra >> shift) & 1u))
            raw[8u + i / 8u] |= 0x80u >> (i % 8u);
    }
    if (bits >= 104u)
        raw[12] = crc8(raw);
}

uint32_t subghz_marelli_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions)
{
    if (!params || repetitions != 1u || params->bit_count < 80u ||
        params->bit_count > 104u)
        return 0;
    return subghz_marelli_encode(params, NULL, 0, repetitions);
}

static bool emit_low(SubGhzRawPair *out, uint32_t max_pairs, uint32_t *index,
                     uint32_t *high, uint32_t duration)
{
    if (out) {
        if (*index >= max_pairs)
            return false;
        out[*index].high_us = *high;
        out[*index].low_us = duration;
    }
    (*index)++;
    *high = 0;
    return true;
}

uint32_t subghz_marelli_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions)
{
    if (!params || repetitions != 1u || params->bit_count < 80u ||
        params->bit_count > 104u)
        return 0;
    const uint32_t te = params->te ? params->te : 260u;
    uint8_t raw[13];
    subghz_marelli_rebuild_frame(params->key_value, params->key2,
                                 params->bit_count, raw);
    uint32_t index = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        for (uint8_t i = 0; i < 100u; i++) {
            if (out) {
                if (index >= max_pairs)
                    return 0;
                out[index].high_us = te;
                out[index].low_us = i == 99u ? 13u * te : te;
            }
            index++;
        }
        uint32_t high = 8u * te;
        bool mid1 = true;
        for (uint8_t i = 0; i < params->bit_count; i++) {
            const bool bit = ((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            if (mid1) {
                if (bit) {
                    if (!emit_low(out, max_pairs, &index, &high, te))
                        return 0;
                    high = te;
                } else {
                    if (!emit_low(out, max_pairs, &index, &high, 2u * te))
                        return 0;
                    mid1 = false;
                }
            } else if (bit) {
                high = 2u * te;
                mid1 = true;
            } else {
                high = te;
                if (!emit_low(out, max_pairs, &index, &high, te))
                    return 0;
            }
        }
        if (mid1) {
            if (!emit_low(out, max_pairs, &index, &high, 37u * te))
                return 0;
        } else if (out) {
            out[index - 1u].low_us = 37u * te;
        }
    }
    return index;
}
