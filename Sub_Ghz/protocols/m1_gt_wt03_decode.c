/* See COPYING.txt for license details. */
/*
 * Ported from Momentum Firmware — https://github.com/Next-Flip/Momentum-Firmware
 * Original: lib/subghz/protocols/gt_wt_03.c
 * Licensed under GPLv3
 */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"
#include "subghz_weather_parse.h"

#define GT_WT03_BIT_COUNT 41u
#define GT_WT03_PREAMBLE_PAIRS 4u

uint8_t subghz_decode_gt_wt03(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t data_start = 0;
    bool preamble = true;

    for (uint16_t i = 0; i < GT_WT03_PREAMBLE_PAIRS * 2u; i += 2)
    {
        if (i + 1 >= pulsecount ||
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_short * 3u) >= te_delta * 2u ||
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1], te_short * 3u) >= te_delta * 2u)
        {
            preamble = false;
            break;
        }
    }
    if (preamble)
        data_start = GT_WT03_PREAMBLE_PAIRS * 2u;

    for (uint16_t i = data_start;
         i + 1 < pulsecount && decoder.decode_count_bit < GT_WT03_BIT_COUNT;
         i += 2)
    {
        uint16_t t_hi = subghz_decenc_ctl.pulse_times[i];
        uint16_t t_lo = subghz_decenc_ctl.pulse_times[i + 1];

        if (DURATION_DIFF(t_hi, te_short * 3u) < te_delta * 2u &&
            DURATION_DIFF(t_lo, te_short * 3u) < te_delta * 2u)
        {
            break;
        }
        if (DURATION_DIFF(t_hi, te_short) < te_delta &&
            DURATION_DIFF(t_lo, te_long) < te_delta)
        {
            subghz_protocol_blocks_add_bit(&decoder, 0);
        }
        else if (DURATION_DIFF(t_hi, te_long) < te_delta &&
                 DURATION_DIFF(t_lo, te_short) < te_delta)
        {
            subghz_protocol_blocks_add_bit(&decoder, 1);
        }
        else
        {
            break;
        }
    }

    SubGhzWeatherFields fields;
    if (decoder.decode_count_bit != GT_WT03_BIT_COUNT ||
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
