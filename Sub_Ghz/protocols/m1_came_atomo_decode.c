/* See COPYING.txt for license details. */
/*
 * Ported from Momentum Firmware — https://github.com/Next-Flip/Momentum-Firmware
 * Original: lib/subghz/protocols/came_atomo.c
 * Licensed under GPLv3
 */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_came_atomo(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    ManchesterState state = ManchesterStateMid1;
    uint16_t start = pulsecount;

    for (uint16_t i = 1; i < pulsecount; i += 2)
    {
        uint16_t duration = subghz_decenc_ctl.pulse_times[i];
        if (DURATION_DIFF(duration, te_long * 10u) < te_delta * 20u ||
            DURATION_DIFF(duration, te_long * 16u) < te_delta * 10u ||
            DURATION_DIFF(duration, te_long * 60u) < te_delta * 40u)
        {
            start = i + 1u;
            break;
        }
    }
    if (start + 1u >= pulsecount ||
        DURATION_DIFF(subghz_decenc_ctl.pulse_times[start], te_long) >= te_delta ||
        DURATION_DIFF(subghz_decenc_ctl.pulse_times[start + 1u], te_short) >= te_delta)
    {
        return 1;
    }

    decoder.decode_data = 1;
    decoder.decode_count_bit = 2;
    start += 2u;
    for (uint16_t i = start;
         i < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
         i++)
    {
        uint16_t duration = subghz_decenc_ctl.pulse_times[i];
        bool is_high = (i & 1u) == 0;
        ManchesterEvent event = ManchesterEventReset;
        if (DURATION_DIFF(duration, te_short) < te_delta)
            event = is_high ? ManchesterEventShortHigh : ManchesterEventShortLow;
        else if (DURATION_DIFF(duration, te_long) < te_delta)
            event = is_high ? ManchesterEventLongHigh : ManchesterEventLongLow;
        else
            return 1;

        bool data;
        if (manchester_advance(state, event, &state, &data))
            subghz_protocol_blocks_add_bit(&decoder, !data);
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
