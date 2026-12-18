/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/acurite_5n1.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_acurite_5n1(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;

    for (uint16_t i = 6; i + 1u < pulsecount; i += 2)
    {
        bool preamble = true;
        for (uint8_t j = 0; j < 4u; j++)
        {
            if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i - 6u + j * 2u],
                              te_short * 3u) >= te_delta * 2u ||
                DURATION_DIFF(subghz_decenc_ctl.pulse_times[i - 5u + j * 2u],
                              te_short * 3u) >= te_delta * 2u)
            {
                preamble = false;
                break;
            }
        }
        if (preamble)
        {
            start = i + 2u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    uint16_t i = start;
    for (; i + 1u < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
         i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        if (low >= te_short * 5u)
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
        i + 1u >= pulsecount || subghz_decenc_ctl.pulse_times[i + 1u] < te_short * 5u)
        return 1;

    uint8_t msg[7];
    for (uint8_t j = 0; j < 7; j++)
        msg[j] = (uint8_t)(decoder.decode_data >> (56 - j * 8));
    if (subghz_protocol_blocks_add_bytes(msg, 7) != (uint8_t)decoder.decode_data ||
        subghz_protocol_blocks_parity_bytes(&msg[2], 5) != 0 ||
        ((decoder.decode_data >> 40) & 0x3FU) != 0x38U)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.serial = (uint32_t)((decoder.decode_data >> 48) & 0x3FFFU);
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
