/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/acurite_986.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_acurite_986(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;
    uint8_t sync_count = 0;

    for (uint16_t i = 1; i < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_long) < te_delta * 15u)
        {
            if (++sync_count == 4u)
            {
                start = i + 1u;
                break;
            }
        }
        else
            sync_count = 0;
    }
    if (start >= pulsecount)
        return 1;

    for (uint16_t i = start;
         i + 1u < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
         i += 2)
    {
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        if (low >= te_short * 5u)
            break;
        if (DURATION_DIFF(low, te_short) < te_delta * 10u)
            subghz_protocol_blocks_add_bit(&decoder, low > te_short);
        else
            break;
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found || decoder.decode_data == 0)
        return 1;

    uint8_t msg[4];
    for (uint8_t j = 0; j < 4; j++)
        msg[j] = (uint8_t)(decoder.decode_data >> (32 - j * 8));
    if (subghz_protocol_blocks_crc8(msg, 4, 0x07, 0) != (uint8_t)decoder.decode_data)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.serial = subghz_protocol_blocks_reverse_key((decoder.decode_data >> 24) & 0xFFU, 8) << 8;
    generic.serial |= subghz_protocol_blocks_reverse_key((decoder.decode_data >> 16) & 0xFFU, 8);
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
