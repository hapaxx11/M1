/* See COPYING.txt for license details. */

/* Honda V9 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_honda_v9.h"
#include "subghz_manchester_row.h"
#include <string.h>

static uint8_t classify(uint32_t duration)
{
    const uint32_t short_diff = duration > 63u ? duration - 63u : 63u - duration;
    const uint32_t long_diff = duration > 126u ? duration - 126u : 126u - duration;
    if (short_diff <= 25u)
        return 1;
    if (long_diff <= 25u)
        return 2;
    return 0;
}

void subghz_honda_v9_init(SubGhzHondaV9Decoder *decoder)
{
    decoder->count = 0;
}

static uint8_t crc8(const uint8_t *data)
{
    uint8_t crc = 0;
    for (uint8_t i = 0; i < 16u; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x2Fu) : (uint8_t)(crc << 1);
    }
    return crc ^ 0x0Cu;
}

static void frame_bytes(uint64_t data, uint64_t tail, uint8_t raw[17])
{
    for (uint8_t i = 0; i < 8u; i++) {
        raw[i] = data >> (56u - 8u * i);
        raw[i + 8u] = tail >> (56u - 8u * i);
    }
    raw[16] = 0;
}

uint8_t subghz_honda_v9_received_crc(uint64_t data, uint64_t tail,
                                     uint8_t bits)
{
    if (bits < 134u || bits > 136u)
        return 0;
    uint8_t raw[17];
    frame_bytes(data, tail, raw);
    const uint8_t shift = 8u - (bits - 128u);
    return (uint8_t)(crc8(raw) >> shift) << shift;
}

bool subghz_honda_v9_validate_frame(uint64_t data, uint64_t tail, uint8_t crc,
                                    uint8_t bits)
{
    if (bits < 134u || bits > 136u)
        return false;
    uint8_t raw[17];
    frame_bytes(data, tail, raw);
    raw[16] = crc;
    const uint8_t shift = 8u - (bits - 128u);
    if ((crc8(raw) >> shift) != (crc >> shift))
        return false;
    const uint32_t serial = ((uint32_t)raw[1] << 12) |
                            ((uint32_t)raw[2] << 4) | (raw[3] >> 4);
    const uint32_t fingerprint = ((uint32_t)raw[4] << 24) |
                                 ((uint32_t)raw[5] << 16) |
                                 ((uint32_t)raw[6] << 8) | raw[7];
    return serial != 0u && serial != 0xFFFFFu && fingerprint != 0u &&
           fingerprint != UINT32_MAX;
}

static bool decode_polarity(const SubGhzHondaV9Decoder *decoder, bool invert,
                            SubGhzHondaV9Signal *signal)
{
    const uint8_t *samples = decoder->samples;
    const uint16_t count = decoder->count;
    uint16_t alternate = 1;
    while (alternate < count && samples[alternate] != samples[alternate - 1u])
        alternate++;
    if (alternate == count || alternate < 20u)
        return false;
    uint16_t position = alternate >= 110u ? 110u : alternate;
    if (alternate < 110u) {
        while (position + 1u < count && samples[position] == samples[position + 1u])
            position++;
    }
    uint8_t raw[17] = {0};
    uint8_t bits = 0;
    while (position + 1u < count && bits < 136u) {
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
    if (bits < 64u)
        return false;
    uint64_t data = 0;
    uint64_t tail = 0;
    for (uint8_t i = 0; i < 8u; i++) {
        data = (data << 8) | raw[i];
        tail = (tail << 8) | raw[i + 8u];
    }
    if (!subghz_honda_v9_validate_frame(data, tail, raw[16], bits))
        return false;
    signal->data = data;
    signal->tail = tail;
    signal->serial = ((uint32_t)raw[1] << 12) |
                     ((uint32_t)raw[2] << 4) | (raw[3] >> 4);
    signal->button = raw[8];
    signal->counter = ((uint16_t)raw[12] << 8) | raw[13];
    signal->bit_count = bits;
    return true;
}

bool subghz_honda_v9_feed(SubGhzHondaV9Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV9Signal *signal)
{
    const uint8_t width = classify(duration);
    if (width == 1u || width == 2u) {
        if (decoder->count + width <= sizeof(decoder->samples)) {
            decoder->samples[decoder->count++] = level;
            if (width == 2u)
                decoder->samples[decoder->count++] = level;
        }
        return false;
    }
    bool found = false;
    if (decoder->count >= 36u) {
        found = decode_polarity(decoder, false, signal) ||
                decode_polarity(decoder, true, signal);
    }
    decoder->count = 0;
    return found;
}

static uint32_t honda_v9_write(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    uint8_t raw[17];
    for (uint8_t i = 0; i < 8u; i++) {
        raw[i] = params->key_value >> (56u - 8u * i);
        raw[8u + i] = params->key2 >> (56u - 8u * i);
    }
    raw[16] = subghz_honda_v9_received_crc(params->key_value, params->key2,
                                           params->bit_count);
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 55u; i++) {
            subghz_manchester_row_add(out, &pos, &low, true, 63u);
            subghz_manchester_row_add(out, &pos, &low, false, 63u);
        }
        for (uint8_t i = 0; i < params->bit_count; i++) {
            const bool bit = ((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, !bit, 63u);
            subghz_manchester_row_add(out, &pos, &low, bit, 63u);
        }
        subghz_manchester_row_add(out, &pos, &low, true, 63u);
        subghz_manchester_row_add(out, &pos, &low, false, 9000u);
    }
    return pos + 1u;
}

uint32_t subghz_honda_v9_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    if (!params || !params->key2_present || repetitions == 0u)
        return 0u;
    const uint8_t crc = subghz_honda_v9_received_crc(
        params->key_value, params->key2, params->bit_count);
    if (!subghz_honda_v9_validate_frame(params->key_value, params->key2,
                                        crc, params->bit_count))
        return 0u;
    return honda_v9_write(params, NULL, repetitions);
}

uint32_t subghz_honda_v9_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    const uint32_t required = subghz_honda_v9_required_pairs(params, repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0u;
    return honda_v9_write(params, out, repetitions);
}
