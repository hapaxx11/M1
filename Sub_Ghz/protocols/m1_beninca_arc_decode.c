/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/beninca_arc.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_beninca_arc(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    uint64_t words[2] = {0};
    uint16_t start = pulsecount;
    uint16_t count = 0;

    for (uint16_t i = 0; i < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_long * 16u) < te_delta * 15u)
        {
            start = i + 1u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    for (uint16_t i = start; i + 1u < pulsecount && count < 128u; i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        bool bit;
        if (DURATION_DIFF(high, te_short) < te_delta &&
            DURATION_DIFF(low, te_long) < te_delta)
            bit = true;
        else if (DURATION_DIFF(high, te_long) < te_delta &&
                 DURATION_DIFF(low, te_short) < te_delta)
            bit = false;
        else
            break;
        words[count / 64u] = (words[count / 64u] << 1) | bit;
        count++;
    }
    if (count != 128u || words[0] == 0)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = words[0];
    generic.data_count_bit = count;
    subghz_block_generic_commit_to_m1(&generic, p);
    subghz_decenc_ctl.n32_key2 = words[1];
    return 0;
}
