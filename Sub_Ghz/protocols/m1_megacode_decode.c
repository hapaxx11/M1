/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/megacode.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_megacode(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;

    for (uint16_t i = 1; i + 1u < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_short * 13u) < te_delta * 17u &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1u], te_short) < te_delta)
        {
            start = i + 1u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    subghz_protocol_blocks_add_bit(&decoder, 1);
    bool last_bit = true;
    uint16_t i = start + 1u;
    for (; i + 1u < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
         i += 2)
    {
        uint16_t low = subghz_decenc_ctl.pulse_times[i];
        uint16_t high = subghz_decenc_ctl.pulse_times[i + 1u];
        if (low >= te_short * 10u)
            break;
        if (!last_bit)
        {
            if (low < te_short * 3u)
                return 1;
            low -= te_short * 3u;
        }
        if (DURATION_DIFF(high, te_short) >= te_delta)
            return 1;

        if (DURATION_DIFF(low, te_short * 5u) < te_delta * 5u)
            last_bit = true;
        else if (DURATION_DIFF(low, te_short * 2u) < te_delta * 2u)
            last_bit = false;
        else
            return 1;
        subghz_protocol_blocks_add_bit(&decoder, last_bit);
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    if ((decoder.decode_data >> 23) == 1u)
    {
        generic.serial = (uint32_t)((decoder.decode_data >> 3) & 0xFFFFu);
        generic.btn = (uint8_t)(decoder.decode_data & 7u);
        generic.cnt = (uint32_t)((decoder.decode_data >> 19) & 0x0Fu);
    }
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
