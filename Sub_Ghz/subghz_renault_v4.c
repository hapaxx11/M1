/* See COPYING.txt for license details. */

/* Renault/xHorse V4 decoder adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_renault_v4.h"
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
