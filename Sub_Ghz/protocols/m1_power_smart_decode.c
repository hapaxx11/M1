/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/power_smart.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

#define POWER_SMART_PACKET_HEADER      0xFD000000AA000000ULL
#define POWER_SMART_PACKET_HEADER_MASK 0xFF000000FF000000ULL

static bool power_smart_check_valid(uint64_t packet)
{
    return ((packet >> 40) & 0xFFFFU) == ((~packet >> 8) & 0xFFFFU) &&
           ((packet >> 32) & 0xFFU) == (((~packet) & 0xFFU) - 1u);
}

uint8_t subghz_decode_power_smart(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    ManchesterState state = ManchesterStateMid1;

    for (uint16_t i = 0;
         i < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
         i++)
    {
        uint16_t duration = subghz_decenc_ctl.pulse_times[i];
        bool is_high = (i & 1u) == 0;
        ManchesterEvent event = ManchesterEventReset;
        if (DURATION_DIFF(duration, te_short) < te_delta)
            event = is_high ? ManchesterEventShortHigh : ManchesterEventShortLow;
        else if (DURATION_DIFF(duration, te_long) < te_delta * 2u)
            event = is_high ? ManchesterEventLongHigh : ManchesterEventLongLow;

        if (event == ManchesterEventReset)
        {
            decoder.decode_data = 0;
            decoder.decode_count_bit = 0;
            manchester_advance(state, ManchesterEventReset, &state, NULL);
            continue;
        }

        bool data;
        if (manchester_advance(state, event, &state, &data))
            subghz_protocol_blocks_add_bit(&decoder, !data);
    }

    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found ||
        (decoder.decode_data & POWER_SMART_PACKET_HEADER_MASK) != POWER_SMART_PACKET_HEADER ||
        !power_smart_check_valid(decoder.decode_data))
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.btn = (uint8_t)(((decoder.decode_data >> 54) & 2u) |
                            ((decoder.decode_data >> 40) & 1u));
    generic.serial = ((uint32_t)(decoder.decode_data >> 33) & 0x3FFF00U) |
                     ((uint32_t)(decoder.decode_data >> 32) & 0xFFU);
    generic.cnt = (uint32_t)((decoder.decode_data >> 49) & 0x3FU);
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
