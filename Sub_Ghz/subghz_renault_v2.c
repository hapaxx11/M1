/* See COPYING.txt for license details. */

/* Renault V2 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_renault_v2.h"
#include "subghz_manchester_row.h"
#include <string.h>

#define RENAULT_V2_SHORT 230u
#define RENAULT_V2_LONG 460u
#define RENAULT_V2_DELTA 60u
#define RENAULT_V2_SYNC 0x71EAu

static bool timing_match(uint32_t duration, uint32_t expected)
{
    return duration + RENAULT_V2_DELTA >= expected &&
           duration <= expected + RENAULT_V2_DELTA;
}

void subghz_renault_v2_init(SubGhzRenaultV2Decoder *decoder)
{
    decoder->count = 0;
    decoder->active = false;
    decoder->half_bit = false;
}

static bool process(const SubGhzRenaultV2Decoder *decoder,
                    SubGhzRenaultV2Signal *signal)
{
    const uint8_t count = decoder->count;
    if (count < 60u)
        return false;
    for (uint8_t start = 0; start <= count - 60u; start++) {
        bool match = true;
        for (uint8_t i = 0; i < 16u; i++) {
            if (decoder->bits[start + i] != ((RENAULT_V2_SYNC >> (15u - i)) & 1u)) {
                match = false;
                break;
            }
        }
        if (!match)
            continue;
        const uint8_t frame_bits = count - start;
        if (frame_bits < 82u || frame_bits > 86u)
            return false;
        uint64_t data = 0;
        uint32_t tail = 0;
        for (uint8_t i = 0; i < 64u; i++)
            data = (data << 1) | decoder->bits[start + i];
        for (uint8_t i = 64u; i < 82u; i++)
            tail = (tail << 1) | decoder->bits[start + i];
        signal->data = data;
        signal->tail = tail;
        return true;
    }
    return false;
}

static bool finish(SubGhzRenaultV2Decoder *decoder, SubGhzRenaultV2Signal *signal)
{
    const bool found = process(decoder, signal);
    subghz_renault_v2_init(decoder);
    return found;
}

bool subghz_renault_v2_feed(SubGhzRenaultV2Decoder *decoder, bool level,
                            uint32_t duration, SubGhzRenaultV2Signal *signal)
{
    if (!decoder->active) {
        if (timing_match(duration, RENAULT_V2_SHORT)) {
            decoder->active = true;
            decoder->half_bit = true;
        }
        return false;
    }
    if (decoder->count >= 190u)
        return finish(decoder, signal);
    if (timing_match(duration, RENAULT_V2_LONG)) {
        if (decoder->half_bit)
            return finish(decoder, signal);
        decoder->bits[decoder->count++] = level;
    } else if (timing_match(duration, RENAULT_V2_SHORT)) {
        if (decoder->half_bit) {
            decoder->bits[decoder->count++] = level;
            decoder->half_bit = false;
        } else {
            decoder->half_bit = true;
        }
    } else {
        return finish(decoder, signal);
    }
    return false;
}

static uint32_t renault_v2_write(const uint8_t row[12], SubGhzRawPair *out,
                                 uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 89u; i++) {
            const bool bit = ((row[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, bit, RENAULT_V2_SHORT);
            subghz_manchester_row_add(out, &pos, &low, !bit, RENAULT_V2_SHORT);
        }
        subghz_manchester_row_add(out, &pos, &low, false, 3000u);
    }
    return pos + 1u;
}

static bool renault_v2_row(const SubGhzKeyParams *params, uint8_t row[12])
{
    if (!params || params->bit_count != 82u || !params->key2_present ||
        params->key2 > 0x3FFFFu || (params->key_value >> 48) != RENAULT_V2_SYNC)
        return false;
    memset(row, 0, 12u);
    row[0] = 0x26;
    for (uint8_t i = 0; i < 64u; i++) {
        if (((params->key_value >> (63u - i)) & 1u) != 0u) {
            const uint8_t pos = 7u + i;
            row[pos / 8u] |= 0x80u >> (pos % 8u);
        }
    }
    for (uint8_t i = 0; i < 18u; i++) {
        if (((params->key2 >> (17u - i)) & 1u) != 0u) {
            const uint8_t pos = 71u + i;
            row[pos / 8u] |= 0x80u >> (pos % 8u);
        }
    }
    return true;
}

uint32_t subghz_renault_v2_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions)
{
    uint8_t row[12];
    if (!renault_v2_row(params, row) || repetitions == 0u)
        return 0u;
    return renault_v2_write(row, NULL, repetitions);
}

uint32_t subghz_renault_v2_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions)
{
    uint8_t row[12];
    const uint32_t required = subghz_renault_v2_required_pairs(params, repetitions);
    if (!renault_v2_row(params, row) || !out || required == 0u || required > max_pairs)
        return 0u;
    return renault_v2_write(row, out, repetitions);
}
