/* See COPYING.txt for license details. */

/* Honda V10 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_honda_v10.h"
#include "subghz_continental.h"
#include "subghz_manchester_row.h"
#include <string.h>

void subghz_honda_v10_init(SubGhzHondaV10Decoder *decoder)
{
    decoder->count = 0;
}

static uint8_t decode_at(const uint8_t *samples, uint16_t count,
                         uint16_t start, bool invert, uint8_t raw[13])
{
    memset(raw, 0, 13);
    if (start + 1u >= count)
        return 0;
    uint16_t alternate = start;
    while (alternate + 1u < count) {
        uint16_t end = alternate + 1u;
        while (end < count && samples[end] != samples[end - 1u])
            end++;
        if ((uint16_t)(end - alternate) >= 20u && end < count) {
            uint16_t position = end;
            while (position + 1u < count && samples[position] == samples[position + 1u])
                position++;
            uint8_t bits = 0;
            while (position + 1u < count && bits < 96u) {
                const uint8_t first = samples[position];
                const uint8_t second = samples[position + 1u];
                if (first == second)
                    break;
                const bool bit = invert ? first == 1u && second == 0u
                                        : first == 0u && second == 1u;
                if (bit)
                    raw[bits >> 3] |= 0x80u >> (bits & 7u);
                bits++;
                position += 2;
            }
            return bits >= 88u ? bits : 0u;
        }
        alternate = end;
    }
    return 0;
}

bool subghz_honda_v10_validate_key(uint64_t data, uint32_t tail)
{
    (void)tail;
    const uint32_t serial = ((uint32_t)(data >> 56) << 16) |
                            ((uint32_t)(data >> 48) << 8) |
                            ((data >> 40) & 0xFFu);
    const uint8_t button = ((data >> 32) & 0xFFu) >> 4;
    const uint8_t flags = (data >> 32) & 0x0Fu;
    return (button == 0x0Fu || button == 0x0Eu) && flags == 7u &&
           serial != 0u && serial != 0xFFFFFFu;
}

static bool try_at(const SubGhzHondaV10Decoder *decoder, bool invert,
                   uint16_t start, SubGhzHondaV10Signal *signal)
{
    uint8_t raw[13];
    if (decode_at(decoder->samples, decoder->count, start, invert, raw) == 0u)
        return false;
    uint64_t data = 0;
    uint32_t tail = 0;
    for (uint8_t i = 0; i < 8u; i++)
        data = (data << 8) | raw[i];
    for (uint8_t i = 8; i < 12u; i++)
        tail = (tail << 8) | raw[i];
    if (!subghz_honda_v10_validate_key(data, tail))
        return false;
    signal->data = data;
    signal->tail = tail;
    signal->serial = ((uint32_t)raw[0] << 16) |
                     ((uint32_t)raw[1] << 8) | raw[2];
    signal->button = raw[3] >> 4;
    signal->counter = (uint16_t)(0xFFFFFFu ^
        (((uint32_t)raw[4] << 16) | ((uint32_t)raw[5] << 8) | raw[6]));
    return true;
}

static bool try_decode(const SubGhzHondaV10Decoder *decoder,
                       SubGhzHondaV10Signal *signal)
{
    uint16_t offset = 0;
    while (offset + 36u <= decoder->count) {
        if (try_at(decoder, false, offset, signal) ||
            try_at(decoder, true, offset, signal))
            return true;
        uint16_t skip = offset + 1u;
        while (skip < decoder->count &&
               decoder->samples[skip] != decoder->samples[skip - 1u])
            skip++;
        offset = skip > offset ? skip : offset + 1u;
    }
    return false;
}

bool subghz_honda_v10_feed(SubGhzHondaV10Decoder *decoder, bool level,
                           uint32_t duration, SubGhzHondaV10Signal *signal)
{
    const uint32_t short_diff = duration > 104u ? duration - 104u : 104u - duration;
    const uint32_t long_diff = duration > 208u ? duration - 208u : 208u - duration;
    if (short_diff <= 35u || long_diff <= 35u) {
        const uint8_t width = short_diff <= 35u ? 1u : 2u;
        if (decoder->count + width <= sizeof(decoder->samples)) {
            decoder->samples[decoder->count++] = level;
            if (width == 2u)
                decoder->samples[decoder->count++] = level;
        }
        return false;
    }
    bool found = false;
    if (decoder->count >= 36u) {
        SubGhzContinentalSignal continental;
        found = try_decode(decoder, signal) &&
            !subghz_continental_frame_in_half_bits(decoder->samples,
                                                   decoder->count, &continental);
    }
    decoder->count = 0;
    return found;
}

static bool honda_v10_row(const SubGhzKeyParams *params, uint8_t row[15])
{
    if (!params || params->bit_count != 96u || !params->key2_present ||
        params->key2 > 0xFFFFFFFFULL ||
        !subghz_honda_v10_validate_key(params->key_value, params->key2))
        return false;
    memset(row, 0, 15u);
    for (uint8_t i = 0; i < 96u; i++) {
        const bool value = i < 64u
            ? ((params->key_value >> (63u - i)) & 1u) != 0u
            : ((params->key2 >> (95u - i)) & 1u) != 0u;
        if (value)
            row[i / 8u] |= 0x80u >> (i % 8u);
    }
    return true;
}

static uint32_t honda_v10_write(const uint8_t row[15], SubGhzRawPair *out,
                                uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 96u; i++) {
            const bool bit = ((row[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, !bit, 104u);
            subghz_manchester_row_add(out, &pos, &low, bit, 104u);
        }
        subghz_manchester_row_add(out, &pos, &low, true, 104u);
        subghz_manchester_row_add(out, &pos, &low, false, 9000u);
    }
    return pos + 1u;
}

uint32_t subghz_honda_v10_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions)
{
    uint8_t row[15];
    if (!honda_v10_row(params, row) || repetitions == 0u)
        return 0u;
    const uint32_t frame = honda_v10_write(row, NULL, 1u);
    return (30u + frame) * repetitions;
}

uint32_t subghz_honda_v10_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions)
{
    uint8_t row[15];
    const uint32_t required = subghz_honda_v10_required_pairs(params, repetitions);
    if (!honda_v10_row(params, row) || !out || required == 0u || required > max_pairs)
        return 0u;
    uint32_t pos = 0;
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 30u; i++) {
            out[pos].high_us = 104u;
            out[pos++].low_us = 104u;
        }
        pos += honda_v10_write(row, out + pos, 1u);
    }
    return pos;
}
