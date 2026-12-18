/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/holtek.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

#define HOLTEK_HEADER_MASK 0xF000000000ULL
#define HOLTEK_HEADER      0x5000000000ULL

uint8_t subghz_decode_holtek_base(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;

    for (uint16_t i = 0; i + 1u < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_short * 36u) < te_delta * 36u &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1u], te_short) < te_delta)
        {
            start = i + 2u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    for (uint16_t i = start;
         i + 1u < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
         i += 2)
    {
        uint16_t low = subghz_decenc_ctl.pulse_times[i];
        uint16_t high = subghz_decenc_ctl.pulse_times[i + 1u];
        if (DURATION_DIFF(low, te_short) < te_delta &&
            DURATION_DIFF(high, te_long) < te_delta * 2u)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else if (DURATION_DIFF(low, te_long) < te_delta * 2u &&
                 DURATION_DIFF(high, te_short) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else
            break;
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found ||
        (decoder.decode_data & HOLTEK_HEADER_MASK) != HOLTEK_HEADER)
        return 1;

    uint16_t btn = (uint16_t)decoder.decode_data;
    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.serial = subghz_protocol_blocks_reverse_key((decoder.decode_data >> 16) & 0xFFFFFU, 20);
    if ((btn & 0x0FU) != 0x0AU)
        generic.btn = (uint8_t)(0x10U | (btn & 0x0FU));
    else if (((btn >> 4) & 0x0FU) != 0x0AU)
        generic.btn = (uint8_t)(0x20U | ((btn >> 4) & 0x0FU));
    else if (((btn >> 8) & 0x0FU) != 0x0AU)
        generic.btn = (uint8_t)(0x30U | ((btn >> 8) & 0x0FU));
    else if (((btn >> 12) & 0x0FU) != 0x0AU)
        generic.btn = (uint8_t)(0x40U | ((btn >> 12) & 0x0FU));
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
