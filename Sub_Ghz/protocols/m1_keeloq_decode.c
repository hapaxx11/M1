/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/keeloq.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_keeloq(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;

    for (uint16_t i = 0; i + 23u < pulsecount; i += 2)
    {
        bool preamble = true;
        for (uint8_t j = 0; j < 22u; j++)
        {
            if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + j], te_short) >= te_delta)
            {
                preamble = false;
                break;
            }
        }
        if (preamble &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 22u], te_short) < te_delta &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 23u], te_short * 10u) < te_delta * 10u)
        {
            start = i + 24u;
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
        if (DURATION_DIFF(high, te_short) < te_delta &&
            DURATION_DIFF(low, te_long) < te_delta * 2)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else if (DURATION_DIFF(high, te_long) < te_delta * 2 &&
                 DURATION_DIFF(low, te_short) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else
            break;
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found)
        return 1;

    uint64_t reversed = subghz_protocol_blocks_reverse_key(decoder.decode_data, 64);
    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.serial = (uint32_t)((reversed >> 32) & 0x0FFFFFFFU);
    generic.btn = (uint8_t)((reversed >> 32) >> 28);
    generic.cnt = (uint32_t)reversed;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
