/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/hormann_bisecur.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

static bool bisecur_manchester_advance(ManchesterState state, ManchesterEvent event,
                                       ManchesterState *next, bool *data)
{
    bool result = false;
    ManchesterState next_state = ManchesterStateMid1;
    if (state == ManchesterStateStart1)
    {
        if (event == ManchesterEventShortLow)
        {
            next_state = ManchesterStateMid1;
            result = true;
            *data = false;
        }
        else if (event == ManchesterEventLongLow)
        {
            next_state = ManchesterStateStart0;
            result = true;
            *data = false;
        }
    }
    else if (state == ManchesterStateMid1)
    {
        if (event == ManchesterEventShortHigh) next_state = ManchesterStateStart1;
        else if (event == ManchesterEventShortLow) next_state = ManchesterStateStart0;
    }
    else if (state == ManchesterStateStart0)
    {
        if (event == ManchesterEventShortHigh)
        {
            next_state = ManchesterStateMid0;
            result = true;
            *data = true;
        }
        else if (event == ManchesterEventLongHigh)
        {
            next_state = ManchesterStateStart1;
            result = true;
            *data = true;
        }
    }
    else
    {
        if (event == ManchesterEventShortLow) next_state = ManchesterStateStart0;
        else if (event == ManchesterEventShortHigh) next_state = ManchesterStateStart1;
    }
    *next = next_state;
    return result;
}

uint8_t subghz_decode_hormann_bisecur(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    uint16_t start = pulsecount;

    for (uint16_t i = 41; i + 4u < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_long * 4u) >= te_delta ||
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1u], te_long) >= te_delta ||
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 2u], te_long) >= te_delta ||
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 3u], te_long) >= te_delta ||
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 4u], te_long) >= te_delta)
            continue;
        start = i + 5u;
        break;
    }
    if (start >= pulsecount)
        return 1;

    uint8_t bytes[22] = {0};
    uint16_t count = 0;
    ManchesterState state = ManchesterStateMid1;
    for (uint16_t i = start; i < pulsecount && count < 176u; i++)
    {
        uint16_t duration = subghz_decenc_ctl.pulse_times[i];
        bool high = (i & 1u) != 0;
        ManchesterEvent event = ManchesterEventReset;
        if (DURATION_DIFF(duration, te_short) < te_delta)
            event = high ? ManchesterEventShortLow : ManchesterEventShortHigh;
        else if (DURATION_DIFF(duration, te_long) < te_delta)
            event = high ? ManchesterEventLongLow : ManchesterEventLongHigh;
        else
            return 1;
        bool data;
        if (bisecur_manchester_advance(state, event, &state, &data))
        {
            if (data) bytes[count / 8u] |= (uint8_t)(1U << (7u - count % 8u));
            count++;
        }
    }
    if (count != 176u)
        return 1;

    uint8_t crc;
    if (bytes[0] == 0x50U)
        crc = (uint8_t)~(subghz_protocol_blocks_crc8(bytes + 1, 20, 0x07, 0) ^ 0x55U);
    else if (bytes[0] == 0x70U)
        crc = subghz_protocol_blocks_crc8le(bytes, 21, 0x07, 0xFF);
    else
        return 1;
    if (crc != bytes[21])
        return 1;

    uint32_t serial = 0;
    uint64_t key = 0, key2 = 0;
    for (uint8_t i = 1; i < 5; i++) serial = (serial << 8) | bytes[i];
    for (uint8_t i = 5; i < 13; i++) key = (key << 8) | bytes[i];
    for (uint8_t i = 13; i < 21; i++) key2 = (key2 << 8) | bytes[i];
    SubGhzBlockGeneric generic = {0};
    generic.data = key;
    generic.data_count_bit = count;
    generic.serial = serial;
    generic.btn = bytes[0];
    subghz_block_generic_commit_to_m1(&generic, p);
    subghz_decenc_ctl.n32_key2 = key2;
    return 0;
}
