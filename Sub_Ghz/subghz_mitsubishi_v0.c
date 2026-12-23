/* See COPYING.txt for license details. */

/* Mitsubishi V0 96-bit codec adapted from KAT (BSD-3-Clause). */

#include "subghz_mitsubishi_v0.h"
#include <string.h>

static bool short_duration(uint32_t duration)
{
    const uint32_t diff = duration > 250u ? duration - 250u : 250u - duration;
    return diff < 100u;
}

static bool long_duration(uint32_t duration)
{
    const uint32_t diff = duration > 500u ? duration - 500u : 500u - duration;
    return diff < 100u;
}

void subghz_mitsubishi_v0_init(SubGhzMitsubishiV0Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static bool collect_pair(SubGhzMitsubishiV0Decoder *decoder,
                         uint32_t high, uint32_t low)
{
    bool bit;
    if (short_duration(high) && long_duration(low))
        bit = true;
    else if (long_duration(high) && short_duration(low))
        bit = false;
    else
        return false;
    if (decoder->bit_count < 96u) {
        if (bit)
            decoder->raw[decoder->bit_count / 8u] |= 0x80u >> (decoder->bit_count % 8u);
        decoder->bit_count++;
    }
    return true;
}

static void publish(const SubGhzMitsubishiV0Decoder *decoder,
                    SubGhzMitsubishiV0Signal *signal)
{
    uint8_t clear[12];
    memcpy(clear, decoder->raw, sizeof(clear));
    memset(signal, 0, sizeof(*signal));
    for (uint8_t i = 0; i < 8u; i++) {
        signal->data = (signal->data << 8) | decoder->raw[i];
        clear[i] = ~clear[i];
    }
    for (uint8_t i = 8; i < 12u; i++)
        signal->key2 = (signal->key2 << 8) | decoder->raw[i];
    const uint8_t hi = clear[4];
    const uint8_t lo = clear[5];
    const uint8_t mask = ((hi & 0xAAu) | (lo & 0x55u)) ^
                         ((lo & 0xAAu) | (hi & 0x55u));
    for (uint8_t i = 0; i < 5u; i++)
        clear[i] ^= mask;
    signal->serial = ((uint32_t)clear[0] << 24) | ((uint32_t)clear[1] << 16) |
                     ((uint32_t)clear[2] << 8) | clear[3];
    signal->counter = ((uint16_t)clear[4] << 8) | clear[5];
    signal->button = clear[6];
}

bool subghz_mitsubishi_v0_feed(SubGhzMitsubishiV0Decoder *decoder, bool level,
                               uint32_t duration, SubGhzMitsubishiV0Signal *signal)
{
    switch (decoder->step) {
    case 0:
        if (level) {
            decoder->high = duration;
            decoder->step = 2;
        }
        break;
    case 1:
        if (level) {
            decoder->high = duration;
            decoder->step = 2;
        } else {
            subghz_mitsubishi_v0_init(decoder);
        }
        break;
    case 2:
        if (!level) {
            if (collect_pair(decoder, decoder->high, duration)) {
                if (decoder->bit_count >= 96u) {
                    bool zero = true;
                    bool ones = true;
                    for (uint8_t i = 0; i < 12u; i++) {
                        zero &= decoder->raw[i] == 0u;
                        ones &= decoder->raw[i] == 0xFFu;
                    }
                    if (!zero && !ones)
                        publish(decoder, signal);
                    subghz_mitsubishi_v0_init(decoder);
                    return !zero && !ones;
                }
                decoder->step = 1;
            } else {
                subghz_mitsubishi_v0_init(decoder);
            }
        } else {
            decoder->high = duration;
        }
        break;
    default:
        subghz_mitsubishi_v0_init(decoder);
        break;
    }
    return false;
}

static uint8_t scramble_mask(uint16_t counter)
{
    const uint8_t hi = counter >> 8;
    const uint8_t lo = counter;
    return ((hi & 0xAAu) | (lo & 0x55u)) ^ ((lo & 0xAAu) | (hi & 0x55u));
}

static void fallback_frame(const SubGhzKeyParams *params, uint8_t raw[12])
{
    memset(raw, 0, 12);
    raw[0] = params->serial >> 24;
    raw[1] = params->serial >> 16;
    raw[2] = params->serial >> 8;
    raw[3] = params->serial;
    raw[4] = params->cnt >> 8;
    raw[5] = params->cnt;
    raw[6] = params->btn;
    raw[9] = 0x5A;
    raw[10] = 0xFF;
    raw[11] = 0xFF;
    const uint8_t mask = scramble_mask(params->cnt);
    for (uint8_t i = 0; i < 5u; i++)
        raw[i] ^= mask;
    for (uint8_t i = 0; i < 8u; i++)
        raw[i] = ~raw[i];
}

uint32_t subghz_mitsubishi_v0_required_pairs(const SubGhzKeyParams *params,
                                             uint8_t repetitions)
{
    return params && params->bit_count == 96u && repetitions == 1u
        ? 291u * 5u : 0u;
}

uint32_t subghz_mitsubishi_v0_encode(const SubGhzKeyParams *params,
                                     SubGhzRawPair *out, uint32_t max_pairs,
                                     uint8_t repetitions)
{
    if (!out || subghz_mitsubishi_v0_required_pairs(params, repetitions) > max_pairs ||
        subghz_mitsubishi_v0_required_pairs(params, repetitions) == 0u)
        return 0;
    uint8_t raw[12];
    if (params->key2_present) {
        for (uint8_t i = 0; i < 8u; i++)
            raw[i] = params->key_value >> (56u - 8u * i);
        for (uint8_t i = 0; i < 4u; i++)
            raw[i + 8u] = params->key2 >> (24u - 8u * i);
    } else {
        fallback_frame(params, raw);
    }
    uint32_t index = 0;
    for (uint8_t copy = 0; copy < 5u; copy++) {
        for (uint8_t i = 0; i < 195u; i++) {
            out[index].high_us = 250;
            out[index++].low_us = 250;
        }
        for (uint8_t i = 0; i < 12u; i++) {
            for (uint8_t bit = 0; bit < 8u; bit++) {
                const bool one = ((raw[i] >> (7u - bit)) & 1u) != 0u;
                out[index].high_us = one ? 250 : 500;
                out[index++].low_us = one ? 500 : 250;
            }
        }
    }
    return index;
}
