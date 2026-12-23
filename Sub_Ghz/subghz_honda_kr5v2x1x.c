/* See COPYING.txt for license details. */

/* Honda KR5V2X/1X decoder adapted from KAT/rtl_433 (BSD-3-Clause). */

#include "subghz_honda_kr5v2x1x.h"
#include "subghz_manchester_row.h"
#include "subghz_blocks_math.h"
#include <string.h>

static void add_bit(SubGhzHondaKr5v2x1xDecoder *decoder, bool bit)
{
    if (decoder->count < sizeof(decoder->bits))
        decoder->bits[decoder->count] = bit;
    else
        decoder->overflow = true;
    decoder->count++;
}

static uint8_t get_byte(const uint8_t *bits, uint16_t offset)
{
    uint8_t value = 0;
    for (uint8_t i = 0; i < 8u; i++)
        value = (value << 1) | bits[offset + i];
    return value;
}

static bool process(const SubGhzHondaKr5v2x1xDecoder *decoder,
                    SubGhzHondaKr5v2x1xSignal *signal)
{
    if (decoder->overflow || decoder->count < 150u || decoder->count > 184u)
        return false;
    for (uint16_t offset = 0; offset + 24u <= decoder->count; offset++) {
        if (get_byte(decoder->bits, offset) != 0xECu ||
            get_byte(decoder->bits, offset + 8u) != 0x0Fu ||
            get_byte(decoder->bits, offset + 16u) != 0x62u)
            continue;
        if (offset + 136u > decoder->count)
            return false;
        uint8_t raw[15];
        for (uint8_t i = 0; i < sizeof(raw); i++)
            raw[i] = get_byte(decoder->bits, offset + 16u + i * 8u);
        if (subghz_protocol_blocks_crc8(raw, 14u, 0x2Fu, 0u) != raw[14])
            return false;
        memset(signal, 0, sizeof(*signal));
        for (uint8_t i = 0; i < 8u; i++)
            signal->data = (signal->data << 8) | raw[i];
        for (uint8_t i = 8u; i < sizeof(raw); i++)
            signal->extra = (signal->extra << 8) | raw[i];
        signal->serial = ((uint32_t)raw[2] << 24) | ((uint32_t)raw[3] << 16) |
                         ((uint32_t)raw[4] << 8) | raw[5];
        signal->button = raw[6];
        signal->counter = ((uint16_t)raw[8] << 8) | raw[9];
        return true;
    }
    return false;
}

void subghz_honda_kr5v2x1x_init(SubGhzHondaKr5v2x1xDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->count = 1;
}

bool subghz_honda_kr5v2x1x_feed(SubGhzHondaKr5v2x1xDecoder *decoder, bool level,
                                uint32_t duration,
                                SubGhzHondaKr5v2x1xSignal *signal)
{
    if (level) {
        decoder->pulse = duration;
        decoder->have_pulse = true;
        return false;
    }
    if (!decoder->have_pulse)
        return false;
    decoder->have_pulse = false;
    if (2u * (decoder->pulse + decoder->time_since_last) > 180u) {
        add_bit(decoder, true);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += decoder->pulse;
    }
    if (duration > 1500u) {
        const bool found = process(decoder, signal);
        subghz_honda_kr5v2x1x_init(decoder);
        return found;
    }
    if (2u * (duration + decoder->time_since_last) > 180u) {
        add_bit(decoder, false);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += duration;
    }
    return false;
}

static void honda_kr_set(uint8_t *row, uint16_t pos, bool value)
{
    if (value)
        row[pos / 8u] |= 0x80u >> (pos % 8u);
}

static bool honda_kr_row(const SubGhzKeyParams *params, uint8_t row[19])
{
    if (!params || params->bit_count != 120u || !params->key2_present ||
        params->key2 > 0x00FFFFFFFFFFFFFFULL)
        return false;
    uint8_t raw[15];
    for (uint8_t i = 0; i < 8u; i++)
        raw[i] = params->key_value >> (56u - 8u * i);
    for (uint8_t i = 8; i < 15u; i++)
        raw[i] = params->key2 >> (8u * (14u - i));
    if (raw[0] != 0x62u || subghz_protocol_blocks_crc8(raw, 14u, 0x2Fu, 0u) != raw[14])
        return false;
    memset(row, 0, 19u);
    for (uint8_t i = 0; i < 13u; i++)
        honda_kr_set(row, i, (i & 1u) == 0u);
    for (uint8_t i = 0; i < 16u; i++)
        honda_kr_set(row, 13u + i, ((0xEC0Fu >> (15u - i)) & 1u) != 0u);
    for (uint8_t i = 0; i < 120u; i++)
        honda_kr_set(row, 29u + i,
                     ((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u);
    return true;
}

static uint32_t honda_kr_write(const uint8_t row[19], SubGhzRawPair *out,
                               uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        subghz_manchester_row_add(out, &pos, &low, true, 60u);
        for (uint16_t i = 0; i < 149u; i++) {
            const bool bit = ((row[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, bit, 60u);
            subghz_manchester_row_add(out, &pos, &low, !bit, 60u);
        }
        subghz_manchester_row_add(out, &pos, &low, false, 50000u);
    }
    return pos + 1u;
}

uint32_t subghz_honda_kr5v2x1x_required_pairs(const SubGhzKeyParams *params,
                                              uint8_t repetitions)
{
    uint8_t row[19];
    if (!honda_kr_row(params, row) || repetitions == 0u)
        return 0u;
    return honda_kr_write(row, NULL, repetitions) + 1u;
}

uint32_t subghz_honda_kr5v2x1x_encode(const SubGhzKeyParams *params,
                                      SubGhzRawPair *out, uint32_t max_pairs,
                                      uint8_t repetitions)
{
    uint8_t row[19];
    const uint32_t required = subghz_honda_kr5v2x1x_required_pairs(params, repetitions);
    if (!honda_kr_row(params, row) || !out || required == 0u || required > max_pairs)
        return 0u;
    out[0].high_us = 0u;
    out[0].low_us = 50000u;
    const uint32_t written = honda_kr_write(row, out + 1u, repetitions);
    return written != 0u && written < max_pairs ? written + 1u : 0u;
}
