/* See COPYING.txt for license details. */
/*
 * Ported from Momentum Firmware — https://github.com/Next-Flip/Momentum-Firmware
 * Original: lib/subghz/protocols/revers_rb2.c
 * Licensed under GPLv3
 */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

#define REVERS_RB2_BIT_COUNT 64u

uint8_t subghz_decode_revers_rb2(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    ManchesterState manchester_state = ManchesterStateMid1;

    for (uint16_t i = 0; i < pulsecount; i++)
    {
        uint16_t duration = subghz_decenc_ctl.pulse_times[i];
        bool is_high = (i & 1u) == 0;
        ManchesterEvent event = ManchesterEventReset;

        if (DURATION_DIFF(duration, te_short) < te_delta)
            event = is_high ? ManchesterEventShortHigh : ManchesterEventShortLow;
        else if (DURATION_DIFF(duration, te_long) < te_delta)
            event = is_high ? ManchesterEventLongHigh : ManchesterEventLongLow;

        if (event == ManchesterEventReset)
        {
            decoder.decode_data = 0;
            decoder.decode_count_bit = 0;
            manchester_advance(manchester_state, ManchesterEventReset,
                               &manchester_state, NULL);
            continue;
        }

        bool data;
        if (!manchester_advance(manchester_state, event, &manchester_state, &data))
            continue;

        subghz_protocol_blocks_add_bit(&decoder, data);
        if (decoder.decode_count_bit < REVERS_RB2_BIT_COUNT)
            continue;

        if ((uint8_t)(decoder.decode_data >> 56) == 0xFFu &&
            (decoder.decode_data & 0x3FFu) == 0x200u)
        {
            SubGhzBlockGeneric generic = {0};
            generic.data = decoder.decode_data;
            generic.data_count_bit = decoder.decode_count_bit;
            generic.serial = (uint32_t)((decoder.decode_data & 0xFFFFFFFFFFFFULL) >> 10);
            subghz_block_generic_commit_to_m1(&generic, p);
            return 0;
        }

        decoder.decode_data = 0;
        decoder.decode_count_bit = 0;
    }

    return 1;
}
