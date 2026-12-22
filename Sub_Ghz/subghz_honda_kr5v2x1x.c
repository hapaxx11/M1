/* See COPYING.txt for license details. */

/* Honda KR5V2X/1X decoder adapted from KAT/rtl_433 (BSD-3-Clause). */

#include "subghz_honda_kr5v2x1x.h"
#include "subghz_blocks_math.h"
#include <string.h>

static void add_bit(SubGhzHondaKr5v2x1xDecoder *decoder, bool bit)
{
    if (decoder->count < sizeof(decoder->bits))
        decoder->bits[decoder->count] = bit;
    else
        decoder->overflow = true;
    decoder->count++;
}

static uint8_t get_byte(const uint8_t *bits, uint16_t offset)
{
    uint8_t value = 0;
    for (uint8_t i = 0; i < 8u; i++)
        value = (value << 1) | bits[offset + i];
    return value;
}

static bool process(const SubGhzHondaKr5v2x1xDecoder *decoder,
                    SubGhzHondaKr5v2x1xSignal *signal)
{
    if (decoder->overflow || decoder->count < 150u || decoder->count > 184u)
        return false;
    for (uint16_t offset = 0; offset + 24u <= decoder->count; offset++) {
        if (get_byte(decoder->bits, offset) != 0xECu ||
            get_byte(decoder->bits, offset + 8u) != 0x0Fu ||
            get_byte(decoder->bits, offset + 16u) != 0x62u)
            continue;
        if (offset + 136u > decoder->count)
            return false;
        uint8_t raw[15];
        for (uint8_t i = 0; i < sizeof(raw); i++)
            raw[i] = get_byte(decoder->bits, offset + 16u + i * 8u);
        if (subghz_protocol_blocks_crc8(raw, 14u, 0x2Fu, 0u) != raw[14])
            return false;
        memset(signal, 0, sizeof(*signal));
        for (uint8_t i = 0; i < 8u; i++)
            signal->data = (signal->data << 8) | raw[i];
        for (uint8_t i = 8u; i < sizeof(raw); i++)
            signal->extra = (signal->extra << 8) | raw[i];
        signal->serial = ((uint32_t)raw[2] << 24) | ((uint32_t)raw[3] << 16) |
                         ((uint32_t)raw[4] << 8) | raw[5];
        signal->button = raw[6];
        signal->counter = ((uint16_t)raw[8] << 8) | raw[9];
        return true;
    }
    return false;
}

void subghz_honda_kr5v2x1x_init(SubGhzHondaKr5v2x1xDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->count = 1;
}

bool subghz_honda_kr5v2x1x_feed(SubGhzHondaKr5v2x1xDecoder *decoder, bool level,
                                uint32_t duration,
                                SubGhzHondaKr5v2x1xSignal *signal)
{
    if (level) {
        decoder->pulse = duration;
        decoder->have_pulse = true;
        return false;
    }
    if (!decoder->have_pulse)
        return false;
    decoder->have_pulse = false;
    if (2u * (decoder->pulse + decoder->time_since_last) > 180u) {
        add_bit(decoder, true);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += decoder->pulse;
    }
    if (duration > 1500u) {
        const bool found = process(decoder, signal);
        subghz_honda_kr5v2x1x_init(decoder);
        return found;
    }
    if (2u * (duration + decoder->time_since_last) > 180u) {
        add_bit(decoder, false);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += duration;
    }
    return false;
}
