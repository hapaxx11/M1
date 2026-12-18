/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/somfy_telis.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

static uint8_t somfy_telis_crc(uint64_t data)
{
    uint8_t crc = 0;
    data &= 0xFFF0FFFFFFFFFFULL;
    for (uint8_t i = 0; i < 56; i += 8)
        crc ^= (uint8_t)(data >> i) ^ (uint8_t)(data >> (i + 4));
    return crc & 0x0FU;
}

uint8_t subghz_decode_somfy_telis(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;

    for (uint16_t i = 2; i < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i - 2u], te_short * 4u) < te_delta * 4u &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i - 1u], te_short * 4u) < te_delta * 4u &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], 4550u) < te_delta * 4u)
        {
            start = i + 1u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    ManchesterState state = ManchesterStateMid1;
    manchester_advance(state, ManchesterEventLongHigh, &state, NULL);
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
            subghz_protocol_blocks_add_bit(&decoder, data);
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found)
        return 1;

    uint64_t plain = decoder.decode_data ^ (decoder.decode_data >> 8);
    if (((plain >> 40) & 0x0FU) != somfy_telis_crc(plain))
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.btn = (uint8_t)((plain >> 44) & 0x0FU);
    generic.cnt = (uint32_t)((plain >> 24) & 0xFFFFU);
    generic.serial = (uint32_t)(plain & 0xFFFFFFU);
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
