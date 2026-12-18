/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/dooya.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_dooya(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;

    for (uint16_t i = 1; i + 2u < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_long * 12u) < te_delta * 20u &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1u], te_short * 13u) < te_delta * 5u &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 2u], te_long * 2u) < te_delta * 3u)
        {
            start = i + 3u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    for (uint16_t i = start;
         i + 1u < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
         i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        if (low >= te_long * 4u)
        {
            if (DURATION_DIFF(high, te_short) < te_delta)
                subghz_protocol_blocks_add_bit(&decoder, 0);
            else if (DURATION_DIFF(high, te_long) < te_delta * 2)
                subghz_protocol_blocks_add_bit(&decoder, 1);
            else
                return 1;
            break;
        }
        if (DURATION_DIFF(high, te_short) < te_delta &&
            DURATION_DIFF(low, te_long) < te_delta * 2)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else if (DURATION_DIFF(high, te_long) < te_delta * 2 &&
                 DURATION_DIFF(low, te_short) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else
            break;
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.serial = (uint32_t)(decoder.decode_data >> 16);
    generic.cnt = ((decoder.decode_data >> 12) & 0x0Fu) ?
        (uint32_t)((decoder.decode_data >> 8) & 0x0Fu) : 0xFFu;
    generic.btn = (uint8_t)decoder.decode_data;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
