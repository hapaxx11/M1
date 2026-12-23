/* See COPYING.txt for license details. */

/* Renault/xHorse V4 decoder adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_renault_v4.h"
#include "subghz_manchester_row.h"
#include <string.h>

void subghz_renault_v4_init(SubGhzRenaultV4Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->man_state = 1;
}

static bool man_decode(uint8_t *state, uint8_t event, bool *bit)
{
    switch (event) {
    case 0:
        if (*state == 0u || *state == 2u) {
            *state = 1;
            return false;
        }
        *bit = false;
        *state = *state == 1u ? 0u : 2u;
        return true;
    case 1:
        if (*state == 0u || *state == 2u) {
            *state = 3;
            return false;
        }
        *bit = true;
        *state = *state == 1u ? 2u : 0u;
        return true;
    case 2:
        if (*state == 1u || *state == 3u) {
            *state = 1;
            return false;
        }
        *bit = false;
        *state = 0;
        return true;
    default:
        if (*state == 1u || *state == 3u) {
            *state = 3;
            return false;
        }
        *bit = true;
        *state = 2;
        return true;
    }
}

static bool process(SubGhzRenaultV4Decoder *decoder, SubGhzRenaultV4Signal *signal)
{
    for (uint8_t inverted_preamble = 0; inverted_preamble < 2u; inverted_preamble++) {
        const uint8_t value = inverted_preamble ? 0u : 1u;
        uint8_t preamble = 0;
        while (preamble < decoder->bit_count && decoder->bits[preamble] == value)
            preamble++;
        if (preamble < 10u)
            continue;
        const uint8_t start = preamble + 1u;
        const uint8_t length = decoder->bit_count - start;
        if (length < 88u || length > 92u)
            continue;
        uint8_t frame[11] = {0};
        for (uint8_t i = 0; i < 88u; i++) {
            if (decoder->bits[start + i])
                frame[i >> 3] |= 0x80u >> (i & 7u);
        }
        uint8_t check = 0;
        for (uint8_t i = 0; i < 11u; i++)
            check ^= frame[i];
        const uint8_t button = frame[4] >> 4;
        if (check != 0xFFu ||
            (button != 0x0Eu && button != 0x0Du && button != 0x0Bu && button != 7u) ||
            ((frame[4] >> 2) & 3u) != 1u)
            continue;
        if (decoder->last_valid && memcmp(decoder->last_key, frame, 11) == 0)
            return false;
        memcpy(decoder->last_key, frame, 11);
        decoder->last_valid = true;
        signal->data = 0;
        for (uint8_t i = 0; i < 8u; i++)
            signal->data = (signal->data << 8) | frame[i];
        signal->tail = ((uint32_t)frame[8] << 16) |
                       ((uint32_t)frame[9] << 8) | frame[10];
        signal->serial = signal->data >> 32;
        signal->button = button;
        signal->counter = ((frame[4] & 3u) << 6) | ((frame[5] >> 2) & 0x3Fu);
        return true;
    }
    return false;
}

bool subghz_renault_v4_feed(SubGhzRenaultV4Decoder *decoder, bool level,
                            uint32_t duration, SubGhzRenaultV4Signal *signal)
{
    if (!decoder->synced) {
        if (level && duration >= 800u) {
            decoder->synced = true;
            decoder->bit_count = 0;
            decoder->man_state = 1;
        }
        return false;
    }
    const uint32_t short_diff = duration > 125u ? duration - 125u : 125u - duration;
    const uint32_t long_diff = duration > 250u ? duration - 250u : 250u - duration;
    const bool short_pulse = short_diff < 70u;
    const bool long_pulse = long_diff < 70u;
    if (short_pulse || long_pulse) {
        const uint8_t event = long_pulse ? (level ? 2u : 3u) : (level ? 0u : 1u);
        bool bit;
        if (man_decode(&decoder->man_state, event, &bit) &&
            decoder->bit_count < sizeof(decoder->bits))
            decoder->bits[decoder->bit_count++] = bit;
        return false;
    }
    const bool found = process(decoder, signal);
    if (level && duration >= 800u) {
        decoder->bit_count = 0;
        decoder->man_state = 1;
    } else {
        decoder->synced = false;
    }
    return found;
}

static bool renault_v4_valid(const SubGhzKeyParams *params)
{
    if (!params || params->bit_count != 88u || !params->key2_present ||
        params->key2 > 0xFFFFFFu)
        return false;
    uint8_t raw[11];
    for (uint8_t i = 0; i < 8u; i++)
        raw[i] = params->key_value >> (56u - 8u * i);
    raw[8] = params->key2 >> 16;
    raw[9] = params->key2 >> 8;
    raw[10] = params->key2;
    uint8_t check = 0;
    for (uint8_t i = 0; i < 11u; i++)
        check ^= raw[i];
    const uint8_t button = raw[4] >> 4;
    return check == 0xFFu &&
           (button == 0x0Eu || button == 0x0Du || button == 0x0Bu || button == 7u) &&
           ((raw[4] >> 2) & 3u) == 1u;
}

static uint32_t renault_v4_write(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        subghz_manchester_row_add(out, &pos, &low, true, 800u);
        for (uint8_t i = 0; i < 99u; i++) {
            bool bit;
            if (i < 10u)
                bit = true;
            else if (i == 10u)
                bit = false;
            else if (i < 75u)
                bit = ((params->key_value >> (74u - i)) & 1u) != 0u;
            else
                bit = ((params->key2 >> (98u - i)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, !bit, 125u);
            subghz_manchester_row_add(out, &pos, &low, bit, 125u);
        }
        subghz_manchester_row_add(out, &pos, &low, false, 1000u);
    }
    return pos + 1u;
}

uint32_t subghz_renault_v4_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions)
{
    if (!renault_v4_valid(params) || repetitions == 0u)
        return 0u;
    return renault_v4_write(params, NULL, repetitions);
}

uint32_t subghz_renault_v4_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions)
{
    const uint32_t required = subghz_renault_v4_required_pairs(params, repetitions);
    if (!renault_v4_valid(params) || !out || required == 0u || required > max_pairs)
        return 0u;
    return renault_v4_write(params, out, repetitions);
}
