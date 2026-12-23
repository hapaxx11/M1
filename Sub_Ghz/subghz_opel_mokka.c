/* See COPYING.txt for license details. */

/* Opel Mokka decoder adapted from KAT/rtl_433 (BSD-3-Clause). */

#include "subghz_opel_mokka.h"
#include "subghz_manchester_row.h"
#include <string.h>

static void add_bit(SubGhzOpelMokkaDecoder *decoder, bool bit)
{
    if (decoder->count < sizeof(decoder->bits))
        decoder->bits[decoder->count] = bit;
    else
        decoder->overflow = true;
    decoder->count++;
}

static uint16_t get_bits(const uint8_t *bits, uint16_t offset, uint8_t count)
{
    uint16_t value = 0;
    for (uint8_t i = 0; i < count; i++)
        value = (value << 1) | bits[offset + i];
    return value;
}

static bool process(const SubGhzOpelMokkaDecoder *decoder,
                    SubGhzOpelMokkaSignal *signal)
{
    if (decoder->overflow || decoder->count != 268u)
        return false;
    for (uint8_t i = 0; i < 88u; i++) {
        if (decoder->bits[i])
            return false;
    }
    const uint16_t id = get_bits(decoder->bits, 90, 11);
    if (id == 0u || id != get_bits(decoder->bits, 187, 11))
        return false;
    memset(signal, 0, sizeof(*signal));
    for (uint8_t i = 0; i < 64u; i++)
        signal->data = (signal->data << 1) | decoder->bits[89u + i];
    for (uint8_t i = 0; i < 18u; i++)
        signal->extra = (signal->extra << 1) | decoder->bits[153u + i];
    signal->serial = id;
    signal->button = get_bits(decoder->bits, 101, 5);
    return true;
}

void subghz_opel_mokka_init(SubGhzOpelMokkaDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->count = 1;
}

bool subghz_opel_mokka_feed(SubGhzOpelMokkaDecoder *decoder, bool level,
                            uint32_t duration, SubGhzOpelMokkaSignal *signal)
{
    if (level) {
        decoder->pulse = duration;
        decoder->have_pulse = true;
        return false;
    }
    if (!decoder->have_pulse)
        return false;
    decoder->have_pulse = false;
    if (2u * (decoder->pulse + decoder->time_since_last) > 300u) {
        add_bit(decoder, true);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += decoder->pulse;
    }
    if (duration > 1000u) {
        const bool found = process(decoder, signal);
        subghz_opel_mokka_init(decoder);
        return found;
    }
    if (2u * (duration + decoder->time_since_last) > 300u) {
        add_bit(decoder, false);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += duration;
    }
    return false;
}

static bool opel_mokka_row(const SubGhzKeyParams *params, uint8_t row[34])
{
    if (!params || params->bit_count != 82u || !params->key2_present ||
        params->key2 > 0x3FFFFu || (params->key_value >> 63) == 0u ||
        ((params->key_value >> 52) & 0x7FFu) == 0u)
        return false;
    memset(row, 0, 34u);
    for (uint8_t i = 0; i < 82u; i++) {
        const bool value = i < 64u
            ? ((params->key_value >> (63u - i)) & 1u) != 0u
            : ((params->key2 >> (81u - i)) & 1u) != 0u;
        if (value) {
            const uint16_t first = 89u + i;
            const uint16_t second = 186u + i;
            row[first / 8u] |= 0x80u >> (first % 8u);
            row[second / 8u] |= 0x80u >> (second % 8u);
        }
    }
    return true;
}

uint32_t subghz_opel_mokka_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions)
{
    uint8_t row[34];
    if (!opel_mokka_row(params, row))
        return 0u;
    return subghz_manchester_row_required_pairs(row, 268u, 100u, 100u, 30000u,
                                                repetitions);
}

uint32_t subghz_opel_mokka_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions)
{
    uint8_t row[34];
    if (!opel_mokka_row(params, row))
        return 0u;
    return subghz_manchester_row_encode(row, 268u, 100u, 100u, 30000u,
                                        out, max_pairs, repetitions);
}
