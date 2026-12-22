/* See COPYING.txt for license details. */

/* Alps FWB1U545 decoder adapted from KAT/rtl_433 (BSD-3-Clause). */

#include "subghz_alps_fwb1u545.h"
#include <string.h>

bool subghz_alps_fwb1u545_validate(uint64_t data, uint16_t extra,
                                   SubGhzAlpsFwb1u545Signal *signal)
{
    uint8_t raw[10];
    for (uint8_t i = 0; i < 8u; i++)
        raw[i] = data >> (56u - 8u * i);
    raw[8] = extra >> 4;
    raw[9] = (extra & 0x0Fu) << 4;
    if ((extra >> 12) != 0u || raw[0] != 0x55u || raw[5] != raw[6])
        return false;
    const uint32_t id = ((uint32_t)raw[1] << 24) | ((uint32_t)raw[2] << 16) |
                        ((uint32_t)raw[3] << 8) | raw[4];
    if (id == 0u || id == 0xFFFFFFFFu)
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->extra = extra;
    signal->serial = id;
    signal->button = raw[5] >> 4;
    signal->counter = ((uint16_t)raw[7] << 8) | raw[8];
    return true;
}

static void add_bit(SubGhzAlpsFwb1u545Decoder *decoder, bool bit)
{
    if (decoder->count < sizeof(decoder->bits))
        decoder->bits[decoder->count] = bit;
    else
        decoder->overflow = true;
    decoder->count++;
}

static bool process(const SubGhzAlpsFwb1u545Decoder *decoder,
                    SubGhzAlpsFwb1u545Signal *signal)
{
    if (decoder->overflow || decoder->count != 76u)
        return false;
    uint64_t data = 0;
    uint16_t extra = 0;
    for (uint8_t i = 0; i < 64u; i++)
        data = (data << 1) | decoder->bits[i];
    for (uint8_t i = 64; i < 76u; i++)
        extra = (extra << 1) | decoder->bits[i];
    return subghz_alps_fwb1u545_validate(data, extra, signal);
}

void subghz_alps_fwb1u545_init(SubGhzAlpsFwb1u545Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->count = 1;
}

bool subghz_alps_fwb1u545_feed(SubGhzAlpsFwb1u545Decoder *decoder, bool level,
                               uint32_t duration,
                               SubGhzAlpsFwb1u545Signal *signal)
{
    if (level) {
        decoder->pulse = duration;
        decoder->have_pulse = true;
        return false;
    }
    if (!decoder->have_pulse)
        return false;
    decoder->have_pulse = false;
    if (2u * (decoder->pulse + decoder->time_since_last) > 1500u) {
        add_bit(decoder, true);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += decoder->pulse;
    }
    if (duration > 1500u) {
        const bool found = process(decoder, signal);
        subghz_alps_fwb1u545_init(decoder);
        return found;
    }
    if (2u * (duration + decoder->time_since_last) > 1500u) {
        add_bit(decoder, false);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += duration;
    }
    return false;
}
