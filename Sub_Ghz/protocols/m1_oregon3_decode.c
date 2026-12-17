/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/oregon3.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

#define OREGON3_PREAMBLE 0x0FFFFFF5UL
#define OREGON3_SENSOR_THGR221 0xF824U

static uint32_t oregon3_reverse_nibbles(uint32_t value)
{
    value = ((value & 0x55555555U) << 1) | ((value & 0xAAAAAAAAU) >> 1);
    return ((value & 0x33333333U) << 2) | ((value & 0xCCCCCCCCU) >> 2);
}

uint8_t subghz_decode_oregon3(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    ManchesterState state = ManchesterStateMid1;
    uint32_t fixed = 0;
    uint8_t phase = 0;

    for (uint16_t i = 0; i < pulsecount; i++)
    {
        uint16_t duration = subghz_decenc_ctl.pulse_times[i];
        bool high = (i & 1u) != 0;
        ManchesterEvent event = ManchesterEventReset;
        if (DURATION_DIFF(duration, te_short) < te_delta)
            event = high ? ManchesterEventShortHigh : ManchesterEventShortLow;
        else if (DURATION_DIFF(duration, te_long) < te_delta)
            event = high ? ManchesterEventLongHigh : ManchesterEventLongLow;
        if (event == ManchesterEventReset)
        {
            decoder.decode_data = 0;
            decoder.decode_count_bit = 0;
            phase = 0;
            manchester_advance(state, ManchesterEventReset, &state, NULL);
            continue;
        }

        bool data;
        if (manchester_advance(state, event, &state, &data))
            subghz_protocol_blocks_add_bit(&decoder, data);

        if (phase == 0)
        {
            if (decoder.decode_count_bit >= 28u &&
                (decoder.decode_data & 0x0FFFFFFFU) == OREGON3_PREAMBLE)
            {
                decoder.decode_data = 0;
                decoder.decode_count_bit = 0;
                phase = 1;
            }
        }
        else if (phase == 1 && decoder.decode_count_bit == 32u)
        {
            fixed = oregon3_reverse_nibbles((uint32_t)decoder.decode_data);
            if ((fixed >> 16) != OREGON3_SENSOR_THGR221)
                return 1;
            decoder.decode_data = 0;
            decoder.decode_count_bit = 0;
            phase = 2;
        }
        else if (phase == 2 && decoder.decode_count_bit == 36u)
        {
            SubGhzBlockGeneric generic = {0};
            generic.data = fixed;
            generic.data_count_bit = 32;
            generic.serial = fixed >> 16;
            generic.btn = (uint8_t)((fixed >> 12) & 0x0FU);
            subghz_block_generic_commit_to_m1(&generic, p);
            return 0;
        }
    }
    return 1;
}
