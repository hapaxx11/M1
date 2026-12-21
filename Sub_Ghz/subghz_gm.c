/* See COPYING.txt for license details. */

/* GM PPM codec adapted from KAT (BSD-3-Clause). */

#include "subghz_gm.h"
#include <string.h>

void subghz_gm_init(SubGhzGmDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static bool valid_frame(const uint8_t raw[14])
{
    if (raw[0] != 0xFFu)
        return false;
    const uint32_t button_check = (raw[2] >> 4) + (raw[2] & 0x0Fu);
    if (button_check == 0u || (button_check & 0x0Fu) != 0u)
        return false;
    uint32_t sum = 0;
    for (uint8_t i = 1; i < 14u; i++)
        sum += raw[i];
    return sum != 0u && (sum & 0xFFu) == 0u;
}

static void push_bit(SubGhzGmDecoder *decoder, bool bit)
{
    uint8_t carry = bit;
    for (uint8_t i = 14; i-- > 0u;) {
        const uint8_t next = decoder->bits[i] >> 7;
        decoder->bits[i] = (decoder->bits[i] << 1) | carry;
        carry = next;
    }
    if (decoder->bit_count < 0xFFFFu)
        decoder->bit_count++;
}

static bool report(SubGhzGmDecoder *decoder, SubGhzGmSignal *signal)
{
    if (decoder->bit_count < 112u || !valid_frame(decoder->bits) ||
        (decoder->last_valid && memcmp(decoder->last, decoder->bits, 14) == 0))
        return false;
    memcpy(decoder->last, decoder->bits, 14);
    decoder->last_valid = true;
    memset(signal, 0, sizeof(*signal));
    for (uint8_t i = 0; i < 8u; i++)
        signal->data = (signal->data << 8) | decoder->bits[i];
    for (uint8_t i = 8; i < 14u; i++)
        signal->key2 = (signal->key2 << 8) | decoder->bits[i];
    signal->serial = ((uint32_t)decoder->bits[3] << 24) |
                     ((uint32_t)decoder->bits[4] << 16) |
                     ((uint32_t)decoder->bits[5] << 8) | decoder->bits[6];
    signal->counter = ((uint16_t)decoder->bits[8] << 8) | decoder->bits[9];
    signal->button = decoder->bits[2] & 7u;
    return true;
}

static bool finish(SubGhzGmDecoder *decoder, SubGhzGmSignal *signal)
{
    const bool found = report(decoder, signal);
    decoder->active = false;
    decoder->bit_count = 0;
    memset(decoder->bits, 0, sizeof(decoder->bits));
    return found;
}

bool subghz_gm_feed(SubGhzGmDecoder *decoder, bool level, uint32_t duration,
                    SubGhzGmSignal *signal)
{
    const bool pulse_ok = duration >= 100u && duration <= 1000u;
    if (!decoder->active) {
        if (level && pulse_ok) {
            decoder->active = true;
            decoder->bit_count = 0;
            memset(decoder->bits, 0, sizeof(decoder->bits));
        }
        return false;
    }
    if (level) {
        if (!pulse_ok)
            return finish(decoder, signal);
        return false;
    }
    if (duration >= 12000u)
        return finish(decoder, signal);
    const uint32_t short_diff = duration > 300u ? duration - 300u : 300u - duration;
    if (short_diff < 120u) {
        push_bit(decoder, false);
        return report(decoder, signal);
    }
    const uint32_t long_diff = duration > 500u ? duration - 500u : 500u - duration;
    if (long_diff < 120u) {
        push_bit(decoder, true);
        return report(decoder, signal);
    }
    return finish(decoder, signal);
}

uint32_t subghz_gm_required_pairs(const SubGhzKeyParams *params,
                                  uint8_t repetitions)
{
    if (!params || params->bit_count != 112u || repetitions == 0u)
        return 0;
    uint8_t raw[14];
    for (uint8_t i = 0; i < 8u; i++)
        raw[i] = params->key_value >> (56u - 8u * i);
    for (uint8_t i = 0; i < 6u; i++)
        raw[i + 8u] = params->key2 >> (40u - 8u * i);
    return valid_frame(raw) ? 113u * repetitions : 0u;
}

uint32_t subghz_gm_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                          uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = subghz_gm_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0;
    uint32_t index = 0;
    for (uint8_t copy = 0; copy < repetitions; copy++) {
        for (uint8_t i = 0; i < 112u; i++) {
            const uint8_t byte = i < 64u ? params->key_value >> (63u - i)
                : params->key2 >> (111u - i);
            const bool bit = byte & 1u;
            out[index].high_us = 300;
            out[index++].low_us = bit ? 500 : 300;
        }
        out[index].high_us = 300;
        out[index++].low_us = 12000;
    }
    return index;
}
