/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MANCHESTER_ROW_H
#define SUBGHZ_MANCHESTER_ROW_H

#include <stddef.h>
#include "subghz_key_encoder.h"

static inline void subghz_manchester_row_add(SubGhzRawPair *out, uint32_t *pos,
                                             bool *low, bool level,
                                             uint32_t duration)
{
    if (level) {
        if (*low) {
            (*pos)++;
            *low = false;
            if (out) {
                out[*pos].high_us = 0u;
                out[*pos].low_us = 0u;
            }
        }
    } else {
        *low = true;
    }
    if (out) {
        if (level)
            out[*pos].high_us += duration;
        else
            out[*pos].low_us += duration;
    }
}

static inline uint32_t subghz_manchester_row_write(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us,
    SubGhzRawPair *out, uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        subghz_manchester_row_add(out, &pos, &low, true, initial_high_us);
        for (uint16_t i = 1; i < bit_count; i++) {
            const bool bit = ((bits[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, bit, half_us);
            subghz_manchester_row_add(out, &pos, &low, !bit, half_us);
        }
        subghz_manchester_row_add(out, &pos, &low, false, closing_low_us);
    }
    return pos + 1u;
}

static inline uint32_t subghz_manchester_row_write_full(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us,
    SubGhzRawPair *out, uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        subghz_manchester_row_add(out, &pos, &low, true, initial_high_us);
        const bool first = (bits[0] & 0x80u) != 0u;
        subghz_manchester_row_add(out, &pos, &low, !first, half_us);
        for (uint16_t i = 1; i < bit_count; i++) {
            const bool bit = ((bits[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, bit, half_us);
            subghz_manchester_row_add(out, &pos, &low, !bit, half_us);
        }
        subghz_manchester_row_add(out, &pos, &low, false, closing_low_us);
    }
    return pos + 1u;
}

static inline uint32_t subghz_manchester_row_required_full_pairs(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us, uint8_t repetitions)
{
    if (!bits || bit_count < 1u || half_us == 0u || repetitions == 0u)
        return 0u;
    return subghz_manchester_row_write_full(bits, bit_count, half_us,
        initial_high_us, closing_low_us, NULL, repetitions);
}

static inline uint32_t subghz_manchester_row_encode_full(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us,
    SubGhzRawPair *out, uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = subghz_manchester_row_required_full_pairs(
        bits, bit_count, half_us, initial_high_us, closing_low_us, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return subghz_manchester_row_write_full(bits, bit_count, half_us,
        initial_high_us, closing_low_us, out, repetitions);
}

static inline uint32_t subghz_differential_row_write(
    uint64_t data, uint8_t preamble_bits, uint16_t half_us,
    uint32_t closing_us, SubGhzRawPair *out, uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < preamble_bits + 64u; i++) {
            const bool bit = i < preamble_bits ? (i & 1u) != 0u :
                ((data >> (63u - (i - preamble_bits))) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, !bit, half_us);
            subghz_manchester_row_add(out, &pos, &low, bit, half_us);
        }
        subghz_manchester_row_add(out, &pos, &low, (data & 1u) == 0u, closing_us);
    }
    return pos + 1u;
}

static inline uint32_t subghz_differential_row_required_pairs(
    uint64_t data, uint8_t preamble_bits, uint16_t half_us,
    uint32_t closing_us, uint8_t repetitions)
{
    if (preamble_bits == 0u || preamble_bits > 191u || half_us == 0u ||
        repetitions == 0u)
        return 0u;
    return subghz_differential_row_write(data, preamble_bits, half_us,
                                         closing_us, NULL, repetitions);
}

static inline uint32_t subghz_differential_row_encode(
    uint64_t data, uint8_t preamble_bits, uint16_t half_us,
    uint32_t closing_us, SubGhzRawPair *out, uint32_t max_pairs,
    uint8_t repetitions)
{
    const uint32_t required = subghz_differential_row_required_pairs(
        data, preamble_bits, half_us, closing_us, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return subghz_differential_row_write(data, preamble_bits, half_us,
                                         closing_us, out, repetitions);
}

static inline uint32_t subghz_manchester_row_required_pairs(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us, uint8_t repetitions)
{
    if (!bits || bit_count < 2u || half_us == 0u || repetitions == 0u)
        return 0u;
    return subghz_manchester_row_write(bits, bit_count, half_us, initial_high_us,
                                       closing_low_us, NULL, repetitions);
}

static inline uint32_t subghz_manchester_row_encode(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us,
    SubGhzRawPair *out, uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = subghz_manchester_row_required_pairs(
        bits, bit_count, half_us, initial_high_us, closing_low_us, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return subghz_manchester_row_write(bits, bit_count, half_us, initial_high_us,
                                       closing_low_us, out, repetitions);
}

#endif
