/* See COPYING.txt for license details. */
/*
 * Ported from Momentum Firmware — https://github.com/Next-Flip/Momentum-Firmware
 * Original: lib/subghz/protocols/solight_te44.c
 * Licensed under GPLv3
 */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"
#include "subghz_weather_parse.h"

#define SOLIGHT_TE44_BIT_COUNT 36u

uint8_t subghz_decode_solight_te44(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t i = 0;

    if (pulsecount >= 2u &&
        DURATION_DIFF(subghz_decenc_ctl.pulse_times[0], te_short) < te_delta &&
        DURATION_DIFF(subghz_decenc_ctl.pulse_times[1], te_short * 8u) < te_delta * 2u)
    {
        i = 2;
    }

    for (; i + 1 < pulsecount && decoder.decode_count_bit < SOLIGHT_TE44_BIT_COUNT; i += 2)
    {
        uint16_t t_hi = subghz_decenc_ctl.pulse_times[i];
        uint16_t t_lo = subghz_decenc_ctl.pulse_times[i + 1];
        if (DURATION_DIFF(t_hi, te_short) >= te_delta)
            break;

        if (DURATION_DIFF(t_lo, te_short * 2u) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else if (DURATION_DIFF(t_lo, te_short * 4u) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else
            break;
    }

    SubGhzWeatherFields fields;
    if (decoder.decode_count_bit != SOLIGHT_TE44_BIT_COUNT ||
        !subghz_weather_parse(p, decoder.decode_data, decoder.decode_count_bit, &fields))
    {
        return 1;
    }

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
