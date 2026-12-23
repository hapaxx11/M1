/* See COPYING.txt for license details. */

/* BelKorn codec adapted from KAT's validated RogueMaster/FoxFW port
 * (KAT BSD-3-Clause; references GPL-3.0). */

#include "subghz_belkorn.h"
#include <string.h>

#define BELKORN_BITS       118u
#define BELKORN_TE_SHORT   481u
#define BELKORN_TE_LONG    962u
#define BELKORN_DELTA      180u
#define BELKORN_GAP_MIN    2500u
#define BELKORN_SYNC       0x801u
#define BELKORN_L24_MASK   0xFFFFFFu

typedef struct {
    uint8_t serial_hi;
    uint32_t l24;
    uint8_t b3;
} BelKornOrigin;

typedef struct {
    uint32_t serial;
    uint16_t counter;
    BelKornOrigin origin;
    uint8_t button;
} BelKornFields;

static uint32_t belkorn_diff(uint32_t a, uint32_t b)
{
    return a > b ? a - b : b - a;
}

static uint32_t belkorn_get(uint64_t data, uint64_t data2,
                            uint8_t position, uint8_t length)
{
    const uint64_t mask = (1ULL << length) - 1u;
    const uint64_t value = position + length <= 64u
                               ? data >> (64u - position - length)
                               : data2 >> (BELKORN_BITS - position - length);
    return value & mask;
}

static void belkorn_put(uint8_t serial_hi, uint32_t serial, uint32_t l24,
                        uint8_t b3, uint8_t b4, uint8_t b5, uint8_t b6,
                        uint8_t c, uint8_t button, uint64_t *data,
                        uint64_t *data2)
{
    *data = ((uint64_t)BELKORN_SYNC << 52) |
            ((uint64_t)(serial_hi & 0xFu) << 48) |
            ((uint64_t)serial << 16) |
            ((uint64_t)(l24 & 0xFFu) << 8) | ((l24 >> 8) & 0xFFu);
    *data2 = ((uint64_t)((l24 >> 16) & 0xFFu) << 46) |
             ((uint64_t)b3 << 38) | ((uint64_t)b4 << 30) |
             ((uint64_t)b5 << 22) | ((uint64_t)b6 << 14) |
             ((uint64_t)c << 6) | (button & 0x3Fu);
}

static uint16_t belkorn_b6_wraps(uint16_t counter)
{
    return (counter >> 8) + ((counter & 0xFFu) > 0x45u);
}

static uint32_t belkorn_jitter(uint8_t lap, uint8_t c)
{
    const uint16_t value = (uint16_t)((c >> 1) - 3);
    uint32_t jitter = (uint32_t)lap << 21;
    for (uint8_t i = 0; i < 8u; i++) {
        if (((lap >> i) & 1u) == 0u)
            continue;
        if (((value >> (i + 1u)) & 1u) == 0u)
            jitter += 257u << (5u + i);
        if (i != 0u && ((value >> (i - 1u)) & 1u) == 0u)
            jitter += 1u << (3u + i);
    }
    return jitter;
}

static void belkorn_make_frame(const BelKornOrigin *origin, uint32_t serial,
                               uint16_t counter, uint8_t button,
                               uint64_t *data, uint64_t *data2)
{
    const uint8_t c = counter;
    const uint8_t lap = counter >> 8;
    const uint32_t k = counter >> 1;
    if (c & 1u) {
        const uint16_t wraps = belkorn_b6_wraps(counter);
        const uint32_t l24 = (origin->l24 + 0x0748CCu + k * 0x1028u -
                              (uint32_t)wraps * 0x80800u +
                              belkorn_jitter(lap, c)) & BELKORN_L24_MASK;
        const uint16_t b34 = (uint16_t)((0x5Au << 8) |
                                        (uint8_t)(origin->b3 - 0x30u)) +
                             (uint16_t)((uint32_t)wraps * 0x108u);
        belkorn_put(origin->serial_hi, serial, l24, b34, b34 >> 8, lap,
                    c + 0xBAu, c, button, data, data2);
    } else {
        const uint32_t l24 = (origin->l24 + k * 0x810u +
                              (uint32_t)lap * 0x1C282Cu) & BELKORN_L24_MASK;
        const uint8_t b3 = origin->b3 + (uint8_t)(k * 0x10u);
        belkorn_put(origin->serial_hi, serial, l24, b3, c, lap, lap,
                    c, button, data, data2);
    }
}

static BelKornFields belkorn_analyze(uint64_t data, uint64_t data2)
{
    BelKornFields fields;
    memset(&fields, 0, sizeof(fields));
    fields.origin.serial_hi = belkorn_get(data, data2, 12, 4);
    fields.serial = belkorn_get(data, data2, 16, 32);
    fields.button = belkorn_get(data, data2, 112, 6);
    const uint32_t l24 = belkorn_get(data, data2, 48, 8) |
                         (belkorn_get(data, data2, 56, 8) << 8) |
                         (belkorn_get(data, data2, 64, 8) << 16);
    const uint8_t b3 = belkorn_get(data, data2, 72, 8);
    const uint8_t b4 = belkorn_get(data, data2, 80, 8);
    const uint8_t b5 = belkorn_get(data, data2, 88, 8);
    const uint8_t b6 = belkorn_get(data, data2, 96, 8);
    const uint8_t c = belkorn_get(data, data2, 104, 8);
    fields.counter = ((uint16_t)(c & 1u ? b5 : b6) << 8) | c;
    const uint32_t k = fields.counter >> 1;
    const uint16_t lap = fields.counter >> 8;
    if (c & 1u) {
        const uint16_t wraps = belkorn_b6_wraps(fields.counter);
        fields.origin.l24 = (l24 - k * 0x1028u + (uint32_t)wraps * 0x80800u -
                             belkorn_jitter(lap, c) - 0x0748CCu) &
                            BELKORN_L24_MASK;
        const uint32_t b34 = b3 | ((uint32_t)b4 << 8);
        fields.origin.b3 = (uint8_t)(b34 - (uint32_t)wraps * 0x108u) + 0x30u;
    } else {
        fields.origin.l24 = (l24 - k * 0x810u - lap * 0x1C282Cu) &
                            BELKORN_L24_MASK;
        fields.origin.b3 = b3 - (uint8_t)(k * 0x10u);
    }
    return fields;
}

static bool belkorn_valid(uint64_t data, uint64_t data2)
{
    const uint8_t button = data2 & 0x3Fu;
    return (data >> 52) == BELKORN_SYNC && button != 0u &&
           (button & (button - 1u)) == 0u;
}

bool belkorn_decode_key(uint64_t data, uint64_t data2, BelKornSignal *signal)
{
    if (!signal || !belkorn_valid(data, data2))
        return false;
    const BelKornFields fields = belkorn_analyze(data, data2);
    signal->data = data;
    signal->data2 = data2;
    signal->serial = fields.serial;
    signal->counter = fields.counter;
    signal->button = fields.button;
    return true;
}

bool belkorn_create_data(uint64_t serial, uint8_t button, uint16_t counter,
                         uint64_t *data, uint64_t *data2)
{
    if (!data || !data2 || button == 0u || (button & (button - 1u)) != 0u)
        return false;
    const BelKornOrigin origin = {
        .serial_hi = (serial >> 32) & 0xFu,
        .l24 = 0xE0u,
        .b3 = 0,
    };
    belkorn_make_frame(&origin, (uint32_t)serial, counter, button, data, data2);
    return true;
}

void belkorn_decoder_reset(BelKornDecoder *decoder)
{
    if (decoder)
        memset(decoder, 0, sizeof(*decoder));
}

bool belkorn_feed(BelKornDecoder *decoder, bool level, uint32_t duration,
                  BelKornSignal *signal)
{
    if (!decoder || !signal)
        return false;
    if (decoder->step == 0u) {
        if (!level && duration >= BELKORN_GAP_MIN) {
            decoder->decode_data = 0;
            decoder->decode_count = 0;
            decoder->step = 1;
        }
        return false;
    }

    if (level != ((decoder->decode_count & 1u) == 0u)) {
        decoder->step = 0;
        return false;
    }
    bool bit;
    if (belkorn_diff(duration, BELKORN_TE_SHORT) < BELKORN_DELTA)
        bit = false;
    else if (belkorn_diff(duration, BELKORN_TE_LONG) < BELKORN_DELTA)
        bit = true;
    else {
        decoder->step = 0;
        return false;
    }
    decoder->decode_data = (decoder->decode_data << 1) | bit;
    decoder->decode_count++;
    if (decoder->decode_count == 64u) {
        decoder->data = decoder->decode_data;
        decoder->decode_data = 0;
    } else if (decoder->decode_count == BELKORN_BITS) {
        decoder->step = 0;
        return belkorn_decode_key(decoder->data, decoder->decode_data, signal);
    }
    return false;
}

static bool belkorn_pair(SubGhzRawPair *out, uint32_t *index,
                         uint32_t capacity, bool level, uint32_t duration)
{
    if (*index >= capacity)
        return false;
    out[*index].high_us = level ? duration : 0;
    out[*index].low_us = level ? 0 : duration;
    (*index)++;
    return true;
}

uint32_t belkorn_required_pairs(const SubGhzKeyParams *params,
                                uint8_t repetitions)
{
    return params && repetitions != 0u && params->bit_count == BELKORN_BITS
               ? 360u * repetitions : 0;
}

uint32_t belkorn_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                        uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = belkorn_required_pairs(params, repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0;
    uint64_t data2 = 0;
    for (uint8_t i = 0; i < 8u; i++)
        data2 = (data2 << 8) | params->extra[i];
    const BelKornFields captured = belkorn_analyze(params->key_value, data2);
    const uint16_t current = params->cnt_present ? (uint16_t)params->cnt
                                                 : captured.counter;
    const uint16_t counter = current + 1u;
    const uint8_t button = params->btn != 0u && params->btn <= 0x20u &&
                                   (params->btn & (params->btn - 1u)) == 0u
                               ? (uint8_t)params->btn
                               : captured.button;

    uint32_t index = 0;
    for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
        for (uint8_t frame = 0; frame < 3u; frame++) {
            uint64_t data;
            uint64_t encoded2;
            belkorn_make_frame(&captured.origin, captured.serial, counter,
                               button, &data, &encoded2);
            for (uint8_t bit = 0; bit < BELKORN_BITS; bit++) {
                const bool value = bit < 64u
                                       ? ((data >> (63u - bit)) & 1u) != 0
                                       : ((encoded2 >> (117u - bit)) & 1u) != 0;
                belkorn_pair(out, &index, max_pairs, (bit & 1u) == 0u,
                             value ? BELKORN_TE_LONG : BELKORN_TE_SHORT);
            }
            belkorn_pair(out, &index, max_pairs, true, BELKORN_TE_SHORT);
            belkorn_pair(out, &index, max_pairs, false, BELKORN_TE_SHORT * 16u);
        }
    }
    return index;
}
