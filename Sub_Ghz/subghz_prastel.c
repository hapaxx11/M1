/* See COPYING.txt for license details. */

/* Prastel codec adapted from KAT's Flipper-ARF/doctor-firmware port
 * (KAT BSD-3-Clause; references GPL-3.0). */

#include "subghz_prastel.h"
#include <string.h>

#define PRASTEL_TE_SHORT    320u
#define PRASTEL_TE_LONG     640u
#define PRASTEL_DELTA       150u
#define PRASTEL_BITS        42u
#define PRASTEL_KEY_MASK    0x3FFFFFFFFFFULL
#define PRASTEL_HEADER      24320u

static const uint8_t prastel_button_map[8] = { 4, 0, 0, 0, 3, 0, 2, 1 };
static const uint8_t prastel_raw_map[5] = { 0, 0xE, 0xD, 0xB, 0x7 };

static uint32_t prastel_diff(uint32_t a, uint32_t b)
{
    return a > b ? a - b : b - a;
}

static uint8_t prastel_reverse(uint8_t value)
{
    value = (uint8_t)((value >> 4) | (value << 4));
    value = (uint8_t)(((value & 0xCCu) >> 2) | ((value & 0x33u) << 2));
    return (uint8_t)(((value & 0xAAu) >> 1) | ((value & 0x55u) << 1));
}

static uint8_t prastel_parity(uint8_t value)
{
    value ^= value >> 4;
    return (0x6996u >> (value & 0x0Fu)) & 1u;
}

static void prastel_unpack(uint64_t data, uint8_t p[7])
{
    const uint64_t payload = ((data >> 30) & 0xFFFu) << 32 |
                             (uint32_t)(data << 2);
    for (uint8_t i = 0; i < 7u; i++)
        p[i] = payload >> (48u - i * 8u);
}

static uint64_t prastel_pack(const uint8_t p[7])
{
    uint64_t payload = 0;
    for (uint8_t i = 0; i < 7u; i++)
        payload |= (uint64_t)p[i] << (48u - i * 8u);
    return (payload >> 2) & PRASTEL_KEY_MASK;
}

static void prastel_unscramble(uint8_t p[7])
{
    uint8_t carry = 0;
    for (uint8_t round = 0; round < 3u; round++) {
        for (uint8_t i = 2; i < 7u; i++) {
            const uint8_t current = p[i];
            p[i] = (carry << 7) | (current >> 1);
            carry = current & 1u;
        }
    }
    p[0] = prastel_reverse(p[0]);
    const uint8_t t2 = p[2] & 0xDFu;
    p[1] = prastel_reverse(p[1]);
    p[3] = prastel_reverse(p[3]);
    p[4] = prastel_reverse(p[4]);
    const uint8_t swapped = (t2 << 4) | (t2 >> 4);
    p[2] = prastel_reverse((uint8_t)~swapped);
    const uint8_t p6 = p[6];
    p[5] = prastel_reverse(p[5]);
    if (p6 & 1u)
        p[5] ^= 1u;

    uint8_t t = (uint8_t)((p[5] * 21u + 1u) * 21u);
    uint8_t x = prastel_reverse(p6);
    const uint8_t n = t + 1u;
    if (n != 0u) {
        const uint8_t limit = (uint8_t)~t;
        uint8_t i = 0;
        do {
            x = x * 21u + 1u;
            i++;
        } while (limit > i);
    }
    p[5] = n ^ 0xA7u;
    p[6] = x ^ 0x69u;
}

static void prastel_scramble(uint8_t p[7])
{
    uint8_t n = p[5] ^ 0xA7u;
    uint8_t x = p[6] ^ 0x69u;
    for (uint8_t i = 0; n > i; i++)
        x = x * 21u + 1u;
    for (uint8_t i = 0; i < 254u; i++)
        n = n * 21u + 1u;
    const bool flip = (x & 0x80u) != 0;

    p[0] = prastel_reverse(p[0]);
    p[1] = prastel_reverse(p[1]);
    p[3] = prastel_reverse(p[3]);
    p[4] = prastel_reverse(p[4]);
    if (flip)
        n ^= 1u;
    if (p[2] == 0u)
        p[2] = 0xF0u;
    const uint8_t w = ~prastel_reverse(p[2]);
    p[2] = ((w << 4) & 0xD0u) | ((w >> 4) & 0x0Fu);
    p[5] = prastel_reverse(n);
    p[6] = prastel_reverse(x);
    const uint8_t parity5 = prastel_parity(p[5]);
    const uint8_t parity6 = prastel_parity(p[6]);

    uint8_t carry = 0;
    for (uint8_t round = 0; round < 3u; round++) {
        for (int8_t i = 6; i >= 2; i--) {
            const uint8_t current = p[i];
            p[i] = (current << 1) | carry;
            carry = current >> 7;
        }
    }
    if (parity5 == parity6)
        p[6] &= ~0x04u;
    else
        p[6] |= 0x04u;
}

static uint8_t prastel_button_from_raw(uint8_t raw)
{
    const uint8_t index = (raw & 0x0Fu) - 7u;
    return index <= 7u ? prastel_button_map[index] : 0;
}

static uint8_t prastel_button_to_raw(uint8_t button)
{
    return button >= 1u && button <= 4u ? prastel_raw_map[button] : 0;
}

static void prastel_fields(uint64_t data, PrastelSignal *signal)
{
    uint8_t p[7];
    prastel_unpack(data, p);
    prastel_unscramble(p);
    memset(signal, 0, sizeof(*signal));
    signal->data = data & PRASTEL_KEY_MASK;
    signal->serial = ((uint32_t)(p[1] & 0xF0u) << 8) | p[3] |
                     ((uint32_t)p[4] << 12 & 0xF0000u) |
                     ((uint32_t)(p[2] & 0x0Fu) << 8) |
                     ((uint32_t)(p[2] & 0x80u) << 13);
    signal->button = prastel_button_from_raw(p[4]);
    signal->raw_button = p[4] & 0x0Fu;
    signal->counter = p[5] | ((uint16_t)p[6] << 8);
}

bool prastel_decode_key(uint64_t data, PrastelSignal *signal)
{
    if (!signal)
        return false;
    prastel_fields(data, signal);
    return true;
}

void prastel_decoder_reset(PrastelDecoder *decoder)
{
    if (decoder)
        memset(decoder, 0, sizeof(*decoder));
}

bool prastel_feed(PrastelDecoder *decoder, bool level, uint32_t duration,
                  PrastelSignal *signal)
{
    if (!decoder || !signal)
        return false;
    switch (decoder->step) {
    case 0:
        if (!level && duration > PRASTEL_TE_SHORT * 12u &&
            duration < PRASTEL_TE_SHORT * 86u)
            decoder->step = 1;
        break;
    case 1:
        if (!level)
            break;
        if (prastel_diff(duration, PRASTEL_TE_SHORT) < PRASTEL_DELTA) {
            decoder->decode_data = 0;
            decoder->decode_count = 0;
            decoder->step = 2;
        } else {
            decoder->step = 0;
        }
        break;
    case 2:
        if (level) {
            decoder->step = 0;
            return false;
        }
        if (duration >= PRASTEL_TE_SHORT * 4u) {
            decoder->step = 1;
            if (decoder->decode_count == PRASTEL_BITS) {
                prastel_fields(decoder->decode_data, signal);
                return true;
            }
            return false;
        }
        decoder->te_last = duration;
        decoder->step = 3;
        break;
    case 3:
        if (!level) {
            decoder->step = 0;
            return false;
        }
        if (prastel_diff(decoder->te_last, PRASTEL_TE_SHORT) < PRASTEL_DELTA &&
            prastel_diff(duration, PRASTEL_TE_LONG) < PRASTEL_DELTA) {
            decoder->decode_data <<= 1;
        } else if (prastel_diff(decoder->te_last, PRASTEL_TE_LONG) < PRASTEL_DELTA &&
                   prastel_diff(duration, PRASTEL_TE_SHORT) < PRASTEL_DELTA) {
            decoder->decode_data = (decoder->decode_data << 1) | 1u;
        } else {
            decoder->step = 0;
            return false;
        }
        decoder->decode_count++;
        decoder->step = 2;
        break;
    default:
        decoder->step = 0;
        break;
    }
    return false;
}

static uint64_t prastel_gen_data(uint64_t data, uint8_t raw_button,
                                 uint16_t counter)
{
    uint8_t p[7];
    prastel_unpack(data, p);
    prastel_unscramble(p);
    p[4] = (p[4] & 0xF0u) | (raw_button & 0x0Fu);
    p[5] = counter;
    p[6] = counter >> 8;
    prastel_scramble(p);
    return prastel_pack(p);
}

static uint8_t prastel_raw_for_button(uint8_t button,
                                      const PrastelSignal *captured)
{
    if (button == captured->button)
        return captured->raw_button;
    if (captured->button >= 1u && captured->button <= 4u &&
        button >= 1u && button <= 4u)
        return prastel_button_to_raw(button);
    if (captured->raw_button != 0u) {
        const uint8_t other = captured->raw_button == 0x0Bu ? 0x0Cu : 0x0Bu;
        if (button == prastel_button_from_raw(other))
            return other;
    }
    return captured->raw_button;
}

static bool prastel_pair(SubGhzRawPair *out, uint32_t *index, uint32_t capacity,
                         bool level, uint32_t duration)
{
    if (*index >= capacity)
        return false;
    out[*index].high_us = level ? duration : 0;
    out[*index].low_us = level ? 0 : duration;
    (*index)++;
    return true;
}

uint32_t prastel_required_pairs(const SubGhzKeyParams *params,
                                uint8_t repetitions)
{
    return params && repetitions != 0u && params->bit_count == PRASTEL_BITS
               ? 86u * repetitions : 0;
}

uint32_t prastel_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                        uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = prastel_required_pairs(params, repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0;
    PrastelSignal captured;
    prastel_fields(params->key_value, &captured);
    const uint16_t current = params->cnt_present ? (uint16_t)params->cnt
                                                 : captured.counter;
    const uint16_t counter = current == 0xFFFFu ? 0u : current + 1u;
    const uint8_t raw = prastel_raw_for_button(params->btn, &captured);
    const uint64_t data = prastel_gen_data(params->key_value & PRASTEL_KEY_MASK,
                                           raw, counter);

    uint32_t index = 0;
    for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
        prastel_pair(out, &index, max_pairs, false, PRASTEL_HEADER);
        prastel_pair(out, &index, max_pairs, true, PRASTEL_TE_SHORT);
        for (int8_t bit = PRASTEL_BITS - 1; bit >= 0; bit--) {
            const bool value = ((data >> bit) & 1u) != 0;
            prastel_pair(out, &index, max_pairs, false,
                         value ? PRASTEL_TE_LONG : PRASTEL_TE_SHORT);
            prastel_pair(out, &index, max_pairs, true,
                         value ? PRASTEL_TE_SHORT : PRASTEL_TE_LONG);
        }
    }
    return index;
}
