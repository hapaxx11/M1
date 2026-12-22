/* See COPYING.txt for license details. */

/* Siemens 5WY72XX decoder adapted from KAT/rtl_433 (BSD-3-Clause). */

#include "subghz_siemens_5wy72xx.h"
#include <string.h>

static void add_bit(SubGhzSiemens5wy72xxDecoder *decoder, bool bit)
{
    if (decoder->count < sizeof(decoder->bits))
        decoder->bits[decoder->count] = bit;
    decoder->count++;
}

static uint16_t get_bits(const uint8_t *bits, uint16_t offset, uint8_t count)
{
    uint16_t value = 0;
    for (uint8_t i = 0; i < count; i++)
        value = (value << 1) | bits[offset + i];
    return value;
}

static uint8_t get_byte(const uint8_t *bits, uint16_t offset)
{
    return get_bits(bits, offset, 8);
}

static bool process(const SubGhzSiemens5wy72xxDecoder *decoder,
                    SubGhzSiemens5wy72xxSignal *signal)
{
    if (decoder->count < 113u)
        return false;
    uint16_t sync = 25;
    for (uint16_t i = 0; i <= 24u; i++) {
        if (get_bits(decoder->bits, i, 16) == 0x6001u) {
            sync = i;
            break;
        }
    }
    if (sync > 24u || sync + 112u > decoder->count)
        return false;
    uint8_t raw[12];
    uint32_t sum = 0;
    uint8_t check = 0;
    for (uint8_t i = 0; i < sizeof(raw); i++) {
        raw[i] = get_byte(decoder->bits, sync + 16u + i * 8u);
        sum += raw[i];
        check ^= raw[i];
    }
    if (sum == 0u || sum == 0xFFu * 12u || check != 0u)
        return false;
    memset(signal, 0, sizeof(*signal));
    for (uint8_t i = 0; i < 8u; i++)
        signal->data = (signal->data << 8) | raw[i];
    for (uint8_t i = 8u; i < sizeof(raw); i++)
        signal->extra = (signal->extra << 8) | raw[i];
    signal->serial = (uint32_t)raw[0] | ((uint32_t)raw[1] << 8) |
                     ((uint32_t)raw[2] << 16) | ((uint32_t)raw[3] << 24);
    signal->button = raw[4];
    signal->counter = ((uint16_t)raw[5] << 8) | raw[6];
    return true;
}

void subghz_siemens_5wy72xx_init(SubGhzSiemens5wy72xxDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->count = 1;
}

bool subghz_siemens_5wy72xx_feed(SubGhzSiemens5wy72xxDecoder *decoder, bool level,
                                 uint32_t duration,
                                 SubGhzSiemens5wy72xxSignal *signal)
{
    if (level) {
        decoder->pulse = duration;
        decoder->have_pulse = true;
        return false;
    }
    if (!decoder->have_pulse)
        return false;
    decoder->have_pulse = false;
    if (2u * (decoder->pulse + decoder->time_since_last) > 660u) {
        add_bit(decoder, true);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += decoder->pulse;
    }
    if (duration > 10000u) {
        const bool found = process(decoder, signal);
        subghz_siemens_5wy72xx_init(decoder);
        return found;
    }
    if (2u * (duration + decoder->time_since_last) > 660u) {
        add_bit(decoder, false);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += duration;
    }
    return false;
}
