/* See COPYING.txt for license details. */

/* MIC 6SC2 decoder adapted from KAT/rtl_433 (BSD-3-Clause). */

#include "subghz_mic6sc2.h"
#include "bit_util.h"
#include <string.h>

static void add_bit(SubGhzMic6sc2Decoder *decoder, bool bit)
{
    if (decoder->count < sizeof(decoder->bits))
        decoder->bits[decoder->count] = bit;
    else
        decoder->overflow = true;
    decoder->count++;
}

static bool process(const SubGhzMic6sc2Decoder *decoder,
                    SubGhzMic6sc2Signal *signal)
{
    if (decoder->overflow || decoder->count < 48u || decoder->count > 88u)
        return false;
    uint8_t raw[11] = {0};
    for (uint16_t i = 0; i < decoder->count; i++) {
        if (decoder->bits[i])
            raw[i / 8u] |= 0x80u >> (i % 8u);
    }
    if (raw[0] != 0x55u || raw[1] != 0x54u)
        return false;
    uint8_t check = 0;
    for (uint8_t i = 2; i < sizeof(raw); i++)
        check ^= raw[i];
    if (check != 0u)
        return false;
    memset(signal, 0, sizeof(*signal));
    const uint8_t data_bits = decoder->count < 64u ? decoder->count : 64u;
    for (uint8_t i = 0; i < data_bits; i++)
        signal->data = (signal->data << 1) | decoder->bits[i];
    for (uint16_t i = 64u; i < decoder->count; i++)
        signal->extra = (signal->extra << 1) | decoder->bits[i];
    signal->button = reverse8(raw[6]) & 0x0Fu;
    signal->counter = ((uint16_t)reverse8(raw[8]) << 8) | reverse8(raw[7]);
    signal->bit_count = decoder->count;
    return true;
}

void subghz_mic6sc2_init(SubGhzMic6sc2Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->count = 1;
}

bool subghz_mic6sc2_feed(SubGhzMic6sc2Decoder *decoder, bool level,
                         uint32_t duration, SubGhzMic6sc2Signal *signal)
{
    if (level) {
        decoder->pulse = duration;
        decoder->have_pulse = true;
        return false;
    }
    if (!decoder->have_pulse)
        return false;
    decoder->have_pulse = false;
    if (2u * (decoder->pulse + decoder->time_since_last) > 750u) {
        add_bit(decoder, true);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += decoder->pulse;
    }
    if (duration > 10000u) {
        const bool found = process(decoder, signal);
        subghz_mic6sc2_init(decoder);
        return found;
    }
    if (2u * (duration + decoder->time_since_last) > 750u) {
        add_bit(decoder, false);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += duration;
    }
    return false;
}
