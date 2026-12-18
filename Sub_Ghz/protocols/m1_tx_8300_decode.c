/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/tx_8300.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_tx_8300(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint32_t package1 = 0;
    uint32_t package2 = 0;
    uint16_t start = pulsecount;

    for (uint16_t i = 0; i + 1u < pulsecount; i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        if (DURATION_DIFF(high, te_short * 2u) < te_delta &&
            (DURATION_DIFF(low, te_short * 2u) < te_delta ||
             DURATION_DIFF(low, te_short * 3u) < te_delta))
        {
            start = i + 2u;
            decoder.decode_count_bit = 1;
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
        if (DURATION_DIFF(high, te_short) >= te_delta)
            break;
        if (DURATION_DIFF(low, te_long) < te_delta * 2u)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else if (DURATION_DIFF(low, te_short) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else
            break;

        if (decoder.decode_count_bit == 32u)
        {
            package1 = (uint32_t)decoder.decode_data;
            decoder.decode_data = 0;
        }
        else if (decoder.decode_count_bit == 64u)
        {
            package2 = (uint32_t)decoder.decode_data;
            decoder.decode_data = 0;
        }
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found ||
        i + 1u >= pulsecount || subghz_decenc_ctl.pulse_times[i + 1u] < te_short * 5u ||
        package2 == 0 || package1 != ~package2)
        return 1;

    uint16_t x = 0, y = 0;
    for (uint8_t bit = 0; bit < 32; bit += 4)
    {
        x += (package1 >> bit) & 0x0FU;
        y += (package1 >> bit) & 5U;
    }
    uint8_t crc = (uint8_t)(((~x & 0x0FU) << 4) | (~y & 0x0FU));
    if (crc != (uint8_t)decoder.decode_data)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = package1;
    generic.data_count_bit = 32;
    generic.serial = (package1 >> 12) & 0x7FU;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
