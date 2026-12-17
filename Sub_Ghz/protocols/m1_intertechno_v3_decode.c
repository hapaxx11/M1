/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/intertechno_v3.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_intertechno_v3(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;

    for (uint16_t i = 0; i + 3u < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_short) < te_delta &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1u], te_short * 37u) <
                te_delta * 15u &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 2u], te_short) < te_delta &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 3u], te_short * 10u) < te_delta * 3u)
        {
            start = i + 4u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    uint16_t i = start;
    while (i + 1u < pulsecount)
    {
        uint16_t high1 = subghz_decenc_ctl.pulse_times[i];
        uint16_t low1 = subghz_decenc_ctl.pulse_times[i + 1u];
        if (DURATION_DIFF(high1, te_short) < te_delta && low1 >= te_short * 11u)
            break;
        if (i + 3u >= pulsecount || DURATION_DIFF(high1, te_short) >= te_delta ||
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 2u], te_short) >= te_delta)
            return 1;

        uint16_t high2 = subghz_decenc_ctl.pulse_times[i + 2u];
        uint16_t low2 = subghz_decenc_ctl.pulse_times[i + 3u];
        (void)high2;
        if (DURATION_DIFF(low1, te_short) < te_delta &&
            DURATION_DIFF(low2, te_long) < te_delta * 2u)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else if (DURATION_DIFF(low1, te_long) < te_delta * 2u &&
                 DURATION_DIFF(low2, te_short) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else if (decoder.decode_count_bit == 27u &&
                 DURATION_DIFF(low1, te_short) < te_delta * 2u &&
                 DURATION_DIFF(low2, te_short) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else
            return 1;
        i += 4u;
    }

    if (decoder.decode_count_bit != 32u && decoder.decode_count_bit != 36u)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    if (decoder.decode_count_bit == 32u)
    {
        generic.serial = (uint32_t)((decoder.decode_data >> 6) & 0x3FFFFFFU);
        generic.cnt = ((decoder.decode_data >> 5) & 1u) ? 0x20U : (~decoder.decode_data & 0x0FU);
        generic.btn = (uint8_t)((decoder.decode_data >> 4) & 1u);
    }
    else
    {
        generic.serial = (uint32_t)((decoder.decode_data >> 10) & 0x3FFFFFFU);
        generic.cnt = ((decoder.decode_data >> 9) & 1u) ?
                          0x20U : ((~(decoder.decode_data >> 4)) & 0x0FU);
        generic.btn = (uint8_t)(decoder.decode_data & 0x0FU);
    }
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
