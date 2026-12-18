/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/oregon2.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

static uint32_t oregon2_reverse_nibbles(uint32_t value)
{
    value = ((value & 0x55555555U) << 1) | ((value & 0xAAAAAAAAU) >> 1);
    return ((value & 0x33333333U) << 2) | ((value & 0xCCCCCCCCU) >> 2);
}

static uint8_t oregon2_var_bits(uint16_t sensor)
{
    switch (sensor)
    {
        case 0xEC40U:
        case 0x9CD3U:
        case 0xACD3U:
        case 0xBCD3U:
        case 0xCCD3U:
        case 0xDCD3U:
            return 16;
        case 0x1D20U:
            return 24;
        default:
            return 0;
    }
}

static bool oregon2_checksum_valid(uint32_t fixed, uint32_t var)
{
    uint8_t sum = fixed & 0x0FU;
    uint32_t payload = var >> 8;
    for (uint8_t i = 1; i < 8; i++)
    {
        fixed >>= 4;
        payload >>= 4;
        sum = (uint8_t)(sum + (fixed & 0x0FU) + (payload & 0x0FU));
    }
    sum = (uint8_t)((sum >> 4) | (sum << 4));
    return sum == (uint8_t)var;
}

uint8_t subghz_decode_oregon_v2(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    ManchesterState state = ManchesterStateMid1;
    uint32_t fixed = 0;
    uint8_t phase = 0;
    uint8_t var_bits = 0;
    bool previous = false;
    bool have_previous = false;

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
            have_previous = false;
            manchester_advance(state, ManchesterEventReset, &state, NULL);
            continue;
        }

        bool data;
        if (manchester_advance(state, event, &state, &data))
        {
            if (!have_previous)
            {
                previous = data;
                have_previous = true;
            }
            else
            {
                have_previous = false;
                if (!previous && data)
                    subghz_protocol_blocks_add_bit(&decoder, 1);
                else if (previous && !data)
                    subghz_protocol_blocks_add_bit(&decoder, 0);
                else
                {
                    decoder.decode_data = 0;
                    decoder.decode_count_bit = 0;
                    phase = 0;
                    manchester_advance(state, ManchesterEventReset, &state, NULL);
                    continue;
                }
            }
        }

        if (phase == 0)
        {
            if (decoder.decode_count_bit >= 19u &&
                (decoder.decode_data & 0x7FFFFU) == 0x7FFF5U)
            {
                decoder.decode_data = 0;
                decoder.decode_count_bit = 0;
                phase = 1;
            }
        }
        else if (phase == 1 && decoder.decode_count_bit == 32u)
        {
            fixed = oregon2_reverse_nibbles((uint32_t)decoder.decode_data);
            decoder.decode_data = 0;
            decoder.decode_count_bit = 0;
            var_bits = oregon2_var_bits(fixed >> 16);
            if (var_bits != 0)
            {
                phase = 2;
            }
            else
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
        else if (phase == 2 && decoder.decode_count_bit == var_bits + 8u)
        {
            uint32_t var = oregon2_reverse_nibbles((uint32_t)decoder.decode_data);
            if (!oregon2_checksum_valid(fixed, var))
                return 1;
            subghz_decenc_ctl.n32_key2 = var;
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
