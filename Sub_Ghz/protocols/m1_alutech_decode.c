/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/alutech_at_4n.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"
#include "subghz_alutech_at_4n.h"

uint8_t subghz_decode_alutech(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    uint16_t start = pulsecount;

    for (uint16_t i = 0; i + 24u < pulsecount; i += 2)
    {
        bool preamble = true;
        for (uint8_t j = 0; j < 23u; j++)
        {
            if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + j], te_short) >= te_delta)
            {
                preamble = false;
                break;
            }
        }
        if (preamble &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 23u], te_short * 10u) < te_delta * 10u)
        {
            start = i + 24u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    uint64_t data = 0;
    uint8_t crc = 0;
    uint16_t count = 0;
    for (uint16_t i = start; i + 1u < pulsecount && count < 72u; i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        bool bit;
        if (low >= te_short * 2u + te_delta)
        {
            if (DURATION_DIFF(high, te_short) < te_delta)
                bit = true;
            else if (DURATION_DIFF(high, te_long) < te_delta * 2)
                bit = false;
            else
                return 1;
        }
        else if (DURATION_DIFF(high, te_short) < te_delta &&
                 DURATION_DIFF(low, te_long) < te_delta * 2)
            bit = true;
        else if (DURATION_DIFF(high, te_long) < te_delta * 2 &&
                 DURATION_DIFF(low, te_short) < te_delta)
            bit = false;
        else
            return 1;

        if (count < 64u)
            data = (data << 1) | bit;
        else
            crc = (uint8_t)((crc << 1) | bit);
        count++;
    }
    if (count != 72u)
        return 1;

    uint64_t reversed_data = subghz_protocol_blocks_reverse_key(data, 64);
    uint8_t reversed_crc = reverse8(crc);
    if (reversed_crc != alutech_at_4n_crc(reversed_data))
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = data;
    generic.data_count_bit = 72;
    subghz_block_generic_commit_to_m1(&generic, p);
    subghz_decenc_ctl.n32_key2 = crc;
    return 0;
}
