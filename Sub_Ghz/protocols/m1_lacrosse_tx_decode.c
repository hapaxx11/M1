/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/lacrosse_tx.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_lacrosse_tx(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;
    uint8_t gaps = 0;

    for (uint16_t i = 0; i + 1u < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], 1000u) < te_delta * 2u)
        {
            gaps++;
            if (gaps == 3u && DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1u], te_short) < te_delta)
            {
                start = i + 1u;
                break;
            }
        }
        else
            gaps = 0;
    }
    if (start >= pulsecount)
        return 1;

    uint16_t i = start;
    for (; i + 1u < pulsecount && decoder.decode_count_bit < 44u; i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        if (low > 3000u)
            break;
        if (DURATION_DIFF(low, 1000u) >= te_delta * 2u)
            break;
        if (DURATION_DIFF(high, te_short) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else if (DURATION_DIFF(high, te_long) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else
            break;
    }
    if (decoder.decode_count_bit != 44u || decoder.decode_data == 0 ||
        (decoder.decode_data & 0x0F000000000ULL) != 0x0A000000000ULL)
        return 1;

    uint8_t crc = 0;
    for (int8_t shift = 36; shift >= 4; shift -= 4)
        crc += (uint8_t)(decoder.decode_data >> shift) & 0x0FU;
    if ((crc & 0x0FU) != (decoder.decode_data & 0x0FU))
        return 1;

    uint8_t type = (uint8_t)(decoder.decode_data >> 32) & 0x0FU;
    if (type != 0x00U && type != 0x0EU)
        return 1;
    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.serial = (uint32_t)((((decoder.decode_data >> 28) & 0x0FU) << 3) |
                               (((decoder.decode_data >> 24) & 0x0FU) >> 1));
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
