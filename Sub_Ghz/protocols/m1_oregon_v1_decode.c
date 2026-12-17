/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/oregon_v1.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_oregon_v1(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    ManchesterState state = ManchesterStateMid1;
    uint16_t start = pulsecount;

    for (uint16_t i = 0; i + 1u < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_short * 4u) < te_delta * 4u &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1u], te_short * 3u) < te_delta * 4u)
        {
            start = i + 2u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    for (uint16_t i = start;
         i < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
         i++)
    {
        uint16_t duration = subghz_decenc_ctl.pulse_times[i];
        bool high = (i & 1u) == 0;
        ManchesterEvent event = ManchesterEventReset;
        if (DURATION_DIFF(duration, te_short) < te_delta)
            event = high ? ManchesterEventShortHigh : ManchesterEventShortLow;
        else if (DURATION_DIFF(duration, te_long) < te_delta)
            event = high ? ManchesterEventLongHigh : ManchesterEventLongLow;
        else
            break;
        bool data;
        if (manchester_advance(state, event, &state, &data))
            subghz_protocol_blocks_add_bit(&decoder, !data);
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found || decoder.decode_data == 0)
        return 1;

    uint32_t decoded = (uint32_t)subghz_protocol_blocks_reverse_key(decoder.decode_data, 32);
    uint16_t crc = (decoded & 0xFFU) + ((decoded >> 8) & 0xFFU) + ((decoded >> 16) & 0xFFU);
    crc = (crc & 0xFFU) + (crc >> 8);
    if (crc != ((decoded >> 24) & 0xFFU))
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.serial = decoded & 0xFFU;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
