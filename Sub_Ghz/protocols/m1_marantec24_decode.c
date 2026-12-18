/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/marantec24.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_marantec24(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;

    for (uint16_t i = 0; i < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_long * 9u) < te_delta * 4u)
        {
            start = i + 1u;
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
        if (DURATION_DIFF(low, te_long * 9u) <= te_delta * 4u)
        {
            if (DURATION_DIFF(high, te_long) < te_delta)
                subghz_protocol_blocks_add_bit(&decoder, 0);
            else if (DURATION_DIFF(high, te_short) < te_delta)
                subghz_protocol_blocks_add_bit(&decoder, 1);
            break;
        }
        if (DURATION_DIFF(high, te_long) < te_delta &&
            DURATION_DIFF(low, te_short * 3u) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else if (DURATION_DIFF(high, te_short) < te_delta &&
                 DURATION_DIFF(low, te_long * 2u) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else
            break;
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.serial = (uint32_t)(decoder.decode_data >> 4);
    generic.btn = (uint8_t)(decoder.decode_data & 0x0FU);
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
