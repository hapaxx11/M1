/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/jarolift.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_jarolift(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint64_t primary = 0;
    uint16_t start = pulsecount;
    uint8_t header_count = 0;

    for (uint16_t i = 0; i + 1u < pulsecount; i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        if (DURATION_DIFF(high, te_short) < te_delta &&
            DURATION_DIFF(low, te_short) < te_delta)
            header_count++;
        else if (header_count == 7u && DURATION_DIFF(high, te_short) < te_delta &&
                 DURATION_DIFF(low, te_long * 5u) < te_delta * 6u)
        {
            start = i + 2u;
            break;
        }
        else
            header_count = 0;
    }
    if (start >= pulsecount)
        return 1;

    for (uint16_t i = start; i + 1u < pulsecount; i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        if (decoder.decode_count_bit == 64u)
        {
            primary = decoder.decode_data;
            decoder.decode_data = 0;
        }
        if (DURATION_DIFF(high, te_short) < te_delta &&
            DURATION_DIFF(low, te_long) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else if (DURATION_DIFF(high, te_long) < te_delta &&
                 DURATION_DIFF(low, te_short) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else if (low >= te_long * 3u)
        {
            if (DURATION_DIFF(high, te_short) < te_delta)
                subghz_protocol_blocks_add_bit(&decoder, 1);
            else if (DURATION_DIFF(high, te_long) < te_delta)
                subghz_protocol_blocks_add_bit(&decoder, 0);
            else
                return 1;
        }
        else
            return 1;

        if (decoder.decode_count_bit == proto->timing.min_count_bit_for_found)
        {
            uint64_t reversed = subghz_protocol_blocks_reverse_key(primary, 64);
            SubGhzBlockGeneric generic = {0};
            generic.data = primary;
            generic.data_count_bit = decoder.decode_count_bit;
            generic.serial = (uint32_t)((reversed >> 32) & 0x0FFFFFFFU);
            subghz_block_generic_commit_to_m1(&generic, p);
            subghz_decenc_ctl.n32_key2 = decoder.decode_data;
            return 0;
        }
    }
    return 1;
}
