/* See COPYING.txt for license details. */

/* Honda V5 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_honda_v5.h"
#include "subghz_manchester_row.h"
#include <string.h>

static uint8_t crc8(const uint8_t *data, uint8_t length, uint8_t poly,
                    uint8_t initial, bool reflected)
{
    uint8_t crc = initial;
    for (uint8_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8u; bit++) {
            if (reflected)
                crc = (crc & 1u) ? (crc >> 1) ^ poly : crc >> 1;
            else
                crc = (crc & 0x80u) ? (crc << 1) ^ poly : crc << 1;
        }
    }
    return crc;
}

static uint64_t be64(const uint8_t *data)
{
    uint64_t value = 0;
    for (uint8_t i = 0; i < 8u; i++)
        value = (value << 8) | data[i];
    return value;
}

static bool process(SubGhzHondaV5Decoder *decoder, SubGhzHondaV5Signal *signal)
{
    uint16_t start = 0;
    while (start < decoder->count && decoder->bits[start] == 1u)
        start++;
    uint16_t length = decoder->count - start;
    if (length >= 168u) {
        uint8_t raw[22] = {0};
        for (uint16_t i = 0; i < 168u; i++) {
            if (decoder->bits[start + i])
                raw[i / 8u] |= 0x80u >> (i % 8u);
        }
        if (raw[0] == 0x64u && raw[1] == 0x28u) {
            if (crc8(raw, 20, 0x4D, 0, true) != raw[20])
                return false;
            memset(signal, 0, sizeof(*signal));
            signal->data = be64(raw);
            signal->key2 = be64(raw + 8);
            signal->serial = ((uint32_t)raw[13] << 24) |
                             ((uint32_t)raw[14] << 16) |
                             ((uint32_t)raw[15] << 8) | raw[16];
            signal->button = raw[17];
            signal->counter = raw[14];
            signal->bit_count = 168;
            memcpy(signal->tail, raw + 16, sizeof(signal->tail));
            return true;
        }
    }
    if (length < 135u) {
        const uint16_t missing = 135u - length;
        if (missing > 2u || start < missing)
            return false;
        start -= missing;
        for (uint16_t i = 0; i < missing; i++)
            decoder->bits[start + i] = 1;
        length = 135;
    }
    if (length < 135u)
        return false;
    uint8_t raw[17] = {0};
    for (uint16_t i = 0; i < 135u; i++) {
        const uint16_t position = i + 1u;
        if (decoder->bits[start + i])
            raw[position / 8u] |= 0x80u >> (position % 8u);
    }
    if (raw[0] != 0x6Cu || raw[1] != 0x0Fu || raw[2] != 0x62u ||
        crc8(raw, 16, 0x2F, 0x03, false) != raw[16])
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = be64(raw);
    signal->key2 = be64(raw + 8);
    signal->serial = ((uint32_t)raw[4] << 24) | ((uint32_t)raw[5] << 16) |
                     ((uint32_t)raw[6] << 8) | raw[7];
    signal->button = raw[8];
    signal->counter = ((uint16_t)raw[10] << 8) | raw[11];
    signal->bit_count = 135;
    return true;
}

static uint8_t timing_type(bool level, uint32_t duration)
{
    const uint32_t short_diff = duration > 63u ? duration - 63u : 63u - duration;
    if (short_diff <= 20u)
        return level ? 0u : 2u;
    const uint32_t long_diff = duration > 126u ? duration - 126u : 126u - duration;
    if (long_diff <= 20u)
        return level ? 4u : 6u;
    return 8;
}

static bool man_step(SubGhzHondaV5Decoder *decoder, uint8_t type, bool *bit)
{
    static const uint8_t lut[4] = {0x01, 0x91, 0x9B, 0xFB};
    if (type == 8u || decoder->man_state >= 4u) {
        decoder->man_state = 1;
        return false;
    }
    const uint8_t next = (lut[decoder->man_state] >> type) & 3u;
    if (decoder->man_state == next)
        return false;
    decoder->man_state = next;
    if (next == 2u) {
        *bit = false;
        return true;
    }
    if (next == 1u) {
        *bit = true;
        return true;
    }
    return false;
}

static void reset_collect(SubGhzHondaV5Decoder *decoder)
{
    decoder->step = 0;
    decoder->man_state = 1;
    decoder->count = 0;
}

static bool decode_timing(SubGhzHondaV5Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV5Signal *signal)
{
    const uint8_t type = timing_type(level, duration);
    bool bit;
    if (type != 8u) {
        if (man_step(decoder, type, &bit)) {
            if (decoder->count < 400u)
                decoder->bits[decoder->count++] = bit;
            if (decoder->count == 400u) {
                const bool found = process(decoder, signal);
                reset_collect(decoder);
                return found;
            }
        }
        return false;
    }
    const bool found = decoder->count >= 130u && process(decoder, signal);
    reset_collect(decoder);
    return found;
}

void subghz_honda_v5_init(SubGhzHondaV5Decoder *decoder)
{
    reset_collect(decoder);
}

bool subghz_honda_v5_feed(SubGhzHondaV5Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV5Signal *signal)
{
    if (decoder->step == 0u) {
        const uint32_t diff = duration > 63u ? duration - 63u : 63u - duration;
        if (diff <= 20u) {
            decoder->step = 1;
            decoder->man_state = 1;
            decoder->count = 0;
            return decode_timing(decoder, level, duration, signal);
        }
        return false;
    }
    if (duration > 186u) {
        const bool found = decoder->count >= 130u && process(decoder, signal);
        reset_collect(decoder);
        return found;
    }
    return decode_timing(decoder, level, duration, signal);
}

static bool honda_v5_row(const SubGhzKeyParams *params, uint8_t row[23])
{
    if (!params || (params->bit_count != 135u && params->bit_count != 168u) ||
        !params->key2_present)
        return false;
    uint8_t raw[22] = {0};
    for (uint8_t i = 0; i < 8u; i++) {
        raw[i] = params->key_value >> (56u - 8u * i);
        raw[8u + i] = params->key2 >> (56u - 8u * i);
    }
    const bool alternate = params->bit_count == 168u;
    if (alternate) {
        if (!params->extra_present || raw[0] != 0x64u || raw[1] != 0x28u)
            return false;
        for (uint8_t i = 0; i < 6u; i++)
            raw[16u + i] = params->extra[i];
        if (crc8(raw, 20, 0x4D, 0, true) != raw[20])
            return false;
    } else {
        if (raw[0] != 0x6Cu || raw[1] != 0x0Fu || raw[2] != 0x62u)
            return false;
        raw[16] = crc8(raw, 16, 0x2F, 0x03, false);
    }
    const uint8_t preamble = alternate ? 12u : 20u;
    memset(row, 0, 23u);
    for (uint8_t i = 0; i < preamble; i++)
        row[i / 8u] |= 0x80u >> (i % 8u);
    const uint16_t payload_bits = alternate ? 168u : 135u;
    for (uint16_t i = 0; i < payload_bits; i++) {
        const uint16_t source = alternate ? i : i + 1u;
        if (((raw[source / 8u] >> (7u - source % 8u)) & 1u) != 0u) {
            const uint16_t pos = preamble + i;
            row[pos / 8u] |= 0x80u >> (pos % 8u);
        }
    }
    return true;
}

uint32_t subghz_honda_v5_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    uint8_t row[23];
    if (!honda_v5_row(params, row))
        return 0u;
    const uint16_t count = params->bit_count == 168u ? 180u : 155u;
    return subghz_manchester_row_required_full_pairs(row, count, 63u, 63u,
                                                     1000u, repetitions);
}

uint32_t subghz_honda_v5_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    uint8_t row[23];
    if (!honda_v5_row(params, row))
        return 0u;
    const uint16_t count = params->bit_count == 168u ? 180u : 155u;
    return subghz_manchester_row_encode_full(row, count, 63u, 63u, 1000u,
                                             out, max_pairs, repetitions);
}
