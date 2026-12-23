/* See COPYING.txt for license details. */

/* HondaV2&V3 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_honda_v2_v3.h"
#include "subghz_manchester_row.h"
#include <string.h>

void subghz_honda_v2_v3_init(SubGhzHondaV2V3Decoder *decoder)
{
    decoder->count = 0;
    decoder->manchester = 1;
    decoder->step = 0;
}

static bool manchester(SubGhzHondaV2V3Decoder *decoder, uint8_t event, bool *bit)
{
    static const uint8_t table[4] = {0x01, 0x91, 0x9B, 0xFB};
    if (event == 8u || decoder->manchester >= 4u) {
        decoder->manchester = 1;
        return false;
    }
    const uint8_t next = (table[decoder->manchester] >> event) & 3u;
    if (next == decoder->manchester)
        return false;
    decoder->manchester = next;
    if (next == 1u || next == 2u) {
        *bit = next == 1u;
        return true;
    }
    return false;
}

static bool v2_buttons(uint8_t first, uint8_t second)
{
    return (first == 0x40u && second == 0x20u) ||
           (first == 0x41u && second == 0x40u) ||
           (first == 0x41u && second == 0x20u) ||
           (first == 0x40u && second == 0x60u);
}

static uint8_t v3_crc(const uint8_t frame[15])
{
    uint16_t crc = 0;
    for (uint8_t i = 1; i < 14u; i++) {
        crc ^= (uint16_t)frame[i] << 8;
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x2627u) : (uint16_t)(crc << 1);
    }
    static const uint16_t masks[8] = {
        0x8181, 0x4141, 0x2121, 0x80F2, 0xAF15, 0x0606, 0x0202, 0,
    };
    uint8_t result = 0;
    for (uint8_t i = 0; i < 8u; i++) {
        const uint8_t parity = __builtin_parity(crc & masks[i]);
        result |= (parity ^ ((0x1Bu >> (7u - i)) & 1u)) << (7u - i);
    }
    return result;
}

static bool process_v2(const uint8_t *raw, uint8_t bytes,
                       SubGhzHondaV2V3Signal *signal)
{
    static const uint8_t sync[6] = {0x0E, 0x1E, 0x1E, 0x1E, 0x0D, 0x6C};
    uint8_t start = 0;
    bool found_sync = false;
    if (bytes >= 19u) {
        for (uint8_t i = 0; i + 19u <= bytes; i++) {
            if (memcmp(raw + i, sync, sizeof(sync)) == 0) {
                start = i + 6u;
                found_sync = true;
                break;
            }
        }
    }
    if (!found_sync) {
        if (bytes < 13u)
            return false;
        bool found = false;
        for (uint8_t i = 0; i + 13u <= bytes; i++) {
            if (v2_buttons(raw[i + 3u], raw[i + 4u])) {
                start = i;
                found = true;
                break;
            }
        }
        if (!found)
            return false;
    }
    const uint8_t *frame = raw + start;
    if (!v2_buttons(frame[3], frame[4]))
        return false;
    const uint32_t serial = ((uint32_t)frame[0] << 16) |
                            ((uint32_t)frame[1] << 8) | frame[2];
    uint32_t rolling = 0;
    for (uint8_t i = 8; i < 12u; i++)
        rolling = (rolling << 8) | frame[i];
    signal->data = ((uint64_t)serial << 40) |
                   ((uint64_t)frame[7] << 32) | rolling;
    signal->serial = serial;
    signal->button = frame[4];
    signal->counter = frame[7];
    signal->bit_count = 148;
    signal->crc_valid = false;
    signal->extra = frame[12] | ((uint64_t)frame[3] << 8) |
                    ((uint64_t)frame[5] << 24) | ((uint64_t)frame[6] << 16) |
                    ((uint64_t)found_sync << 32);
    return true;
}

static bool process_v3(const uint8_t *raw, uint8_t bytes,
                       SubGhzHondaV2V3Signal *signal)
{
    while (bytes > 15u && raw[bytes - 1u] == 0x55u)
        bytes--;
    if (bytes < 15u)
        return false;
    const uint8_t *frame = NULL;
    for (uint8_t i = 0; i + 15u <= bytes; i++) {
        if (raw[i] == 0x6Au) {
            frame = raw + i;
            break;
        }
    }
    if (!frame || v3_crc(frame) != frame[14])
        return false;
    const bool fixed = (frame[4] & 0xF0u) == 0x80u &&
                       (frame[5] == 0x82u || frame[5] == 0x83u);
    const uint32_t serial = fixed ? ((uint32_t)frame[2] << 8) | frame[3] : 0u;
    const uint8_t button = fixed ? frame[4] : 0u;
    signal->data = ((uint64_t)serial << 48) | ((uint64_t)button << 40) |
                   ((uint64_t)frame[1] << 32) | ((uint64_t)frame[14] << 24);
    signal->serial = serial;
    signal->button = button;
    signal->counter = frame[1] >> 2;
    signal->bit_count = 120;
    signal->crc_valid = true;
    signal->extra = 0;
    for (uint8_t i = 6; i < 14u; i++)
        signal->extra = (signal->extra << 8) | frame[i];
    memcpy(signal->raw, frame, sizeof(signal->raw));
    return true;
}

static bool process(SubGhzHondaV2V3Decoder *decoder, SubGhzHondaV2V3Signal *signal)
{
    uint8_t raw[32] = {0};
    for (uint16_t i = 0; i < decoder->count; i++) {
        if (decoder->bits[i])
            raw[i / 8u] |= 0x80u >> (i % 8u);
    }
    const uint8_t bytes = (decoder->count + 7u) / 8u;
    return decoder->variant == 0u ? process_v2(raw, bytes, signal)
                                  : process_v3(raw, bytes, signal);
}

static bool decode_timing(SubGhzHondaV2V3Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV2V3Signal *signal)
{
    const uint16_t short_te = decoder->variant == 0u ? 96u : 250u;
    const uint16_t long_te = decoder->variant == 0u ? 192u : 500u;
    const uint8_t tolerance = decoder->variant == 0u ? 50u : 80u;
    const uint32_t short_diff = duration > short_te ? duration - short_te : short_te - duration;
    const uint32_t long_diff = duration > long_te ? duration - long_te : long_te - duration;
    uint8_t event = 8u;
    if (short_diff <= tolerance)
        event = level ? 0u : 2u;
    else if (long_diff <= tolerance)
        event = level ? 4u : 6u;
    if (event == 8u) {
        const bool found = decoder->count >= 100u && process(decoder, signal);
        subghz_honda_v2_v3_init(decoder);
        return found;
    }
    bool bit;
    if (manchester(decoder, event, &bit)) {
        if (decoder->count < 200u)
            decoder->bits[decoder->count++] = bit;
        if (decoder->count >= 200u) {
            const bool found = process(decoder, signal);
            subghz_honda_v2_v3_init(decoder);
            return found;
        }
    }
    return false;
}

bool subghz_honda_v2_v3_feed(SubGhzHondaV2V3Decoder *decoder, bool level,
                             uint32_t duration, SubGhzHondaV2V3Signal *signal)
{
    if (decoder->step == 0u) {
        uint8_t best = UINT8_MAX;
        uint32_t best_diff = UINT32_MAX;
        const uint16_t shorts[2] = {96, 250};
        const uint8_t tolerances[2] = {50, 80};
        for (uint8_t variant = 0; variant < 2u; variant++) {
            const uint32_t diff = duration > shorts[variant] ? duration - shorts[variant]
                                                             : shorts[variant] - duration;
            if (diff <= tolerances[variant] && diff < best_diff) {
                best = variant;
                best_diff = diff;
            }
        }
        if (best == UINT8_MAX) {
            const uint16_t longs[2] = {192, 500};
            for (uint8_t variant = 0; variant < 2u; variant++) {
                const uint32_t diff = duration > longs[variant] ? duration - longs[variant]
                                                                : longs[variant] - duration;
                if (diff <= tolerances[variant] && diff < best_diff) {
                    best = variant;
                    best_diff = diff;
                }
            }
        }
        if (best == UINT8_MAX)
            return false;
        decoder->variant = best;
        decoder->step = 1;
        decoder->manchester = 1;
        decoder->count = 0;
    }
    const uint32_t min_gap = decoder->variant == 0u ? 500u : 1500u;
    if (duration > min_gap) {
        const bool found = decoder->count >= 100u && process(decoder, signal);
        subghz_honda_v2_v3_init(decoder);
        return found;
    }
    return decode_timing(decoder, level, duration, signal);
}

static bool honda_v2_v3_frame(const SubGhzKeyParams *params, uint8_t raw[19],
                              uint8_t *bytes, uint16_t *half, uint32_t *gap)
{
    if (params->bit_count == 148u) {
        if (!params->key2_present)
            return false;
        static const uint8_t sync[6] = {0x0E, 0x1E, 0x1E, 0x1E, 0x0D, 0x6C};
        memcpy(raw, sync, sizeof(sync));
        const bool has_sync = ((params->key2 >> 32) & 1u) != 0u;
        uint8_t *frame = has_sync ? raw + 6u : raw;
        const uint8_t btn1 = params->key2 >> 8;
        if (!v2_buttons(btn1, params->btn))
            return false;
        frame[0] = params->key_value >> 56;
        frame[1] = params->key_value >> 48;
        frame[2] = params->key_value >> 40;
        frame[3] = btn1;
        frame[4] = params->btn;
        frame[5] = params->key2 >> 24;
        frame[6] = params->key2 >> 16;
        frame[7] = params->key_value >> 32;
        for (uint8_t i = 0; i < 4u; i++)
            frame[8u + i] = params->key_value >> (24u - 8u * i);
        frame[12] = params->key2;
        *bytes = has_sync ? 19u : 13u;
        *half = 96u;
        *gap = 3000u;
        return true;
    }
    if (params->bit_count == 120u && params->extension &&
        params->extension->raw_len == 15u && params->extension->raw) {
        memcpy(raw, params->extension->raw, 15u);
        if (raw[0] != 0x6Au || v3_crc(raw) != raw[14])
            return false;
        *bytes = 15u;
        *half = 250u;
        *gap = 4000u;
        return true;
    }
    return false;
}

static uint32_t honda_v2_v3_write(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint8_t repetitions)
{
    uint8_t raw[19] = {0};
    uint8_t bytes;
    uint16_t half;
    uint32_t gap;
    if (!honda_v2_v3_frame(params, raw, &bytes, &half, &gap))
        return 0u;
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 17u; i++) {
            subghz_manchester_row_add(out, &pos, &low, true, half);
            subghz_manchester_row_add(out, &pos, &low, false, half);
        }
        for (uint16_t i = 0; i < (uint16_t)bytes * 8u; i++) {
            const bool bit = ((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, bit, half);
            subghz_manchester_row_add(out, &pos, &low, !bit, half);
        }
        subghz_manchester_row_add(out, &pos, &low, false, gap);
    }
    return pos + 1u;
}

uint32_t subghz_honda_v2_v3_required_pairs(const SubGhzKeyParams *params,
                                           uint8_t repetitions)
{
    if (!params || repetitions == 0u)
        return 0u;
    return honda_v2_v3_write(params, NULL, repetitions);
}

uint32_t subghz_honda_v2_v3_encode(const SubGhzKeyParams *params,
                                   SubGhzRawPair *out, uint32_t max_pairs,
                                   uint8_t repetitions)
{
    const uint32_t required = subghz_honda_v2_v3_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return honda_v2_v3_write(params, out, repetitions);
}
