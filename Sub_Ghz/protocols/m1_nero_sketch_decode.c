/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/nero_sketch.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_nero_sketch(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;
    uint16_t header_count = 0;

    for (uint16_t i = 0; i + 1u < pulsecount; i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        if (DURATION_DIFF(high, te_short) < te_delta &&
            DURATION_DIFF(low, te_short) < te_delta)
            header_count++;
        else if (header_count > 40u && DURATION_DIFF(high, te_short * 4u) < te_delta &&
                 DURATION_DIFF(low, te_short) < te_delta)
        {
            start = i + 2u;
            break;
        }
        else
            header_count = 0;
    }
    if (start >= pulsecount)
        return 1;

    uint16_t i = start;
    for (; i + 1u < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
         i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        if (high >= te_short * 2u + te_delta * 2u)
            break;
        if (DURATION_DIFF(high, te_short) < te_delta &&
            DURATION_DIFF(low, te_long) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else if (DURATION_DIFF(high, te_long) < te_delta &&
                 DURATION_DIFF(low, te_short) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else
            break;
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found ||
        i >= pulsecount || subghz_decenc_ctl.pulse_times[i] < te_short * 2u + te_delta * 2u)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
