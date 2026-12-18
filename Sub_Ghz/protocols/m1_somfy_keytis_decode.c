/* See COPYING.txt for license details. */
/*
 * Ported from Momentum Firmware — https://github.com/Next-Flip/Momentum-Firmware
 * Original: lib/subghz/protocols/somfy_keytis.c
 * Licensed under GPLv3
 */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

#define SOMFY_KEYTIS_BIT_COUNT 80u
#define SOMFY_KEYTIS_DATA_BITS 56u

static uint8_t somfy_keytis_crc(uint64_t data)
{
    uint8_t crc = 0;
    data &= 0xFFF0FFFFFFFFFFULL;
    for (uint8_t i = 0; i < 56u; i += 8u)
        crc ^= (uint8_t)(data >> i) ^ (uint8_t)(data >> (i + 4u));
    return crc & 0x0Fu;
}

uint8_t subghz_decode_somfy_keytis(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    ManchesterState manchester_state = ManchesterStateMid0;
    uint32_t seed = 0;
    uint16_t start = pulsecount;

    for (uint16_t i = 4; i < pulsecount; i += 2)
    {
        bool preamble = true;
        for (uint8_t j = 0; j < 4u; j++)
        {
            if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i - 4u + j],
                              te_short * 4u) >= te_delta * 4u)
            {
                preamble = false;
                break;
            }
        }
        if (preamble &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_short * 7u) < te_delta * 4u)
        {
            start = i + 1u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    uint16_t i = start;
    for (; i < pulsecount && decoder.decode_count_bit < SOMFY_KEYTIS_BIT_COUNT; i++)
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
        if (!manchester_advance(manchester_state, event, &manchester_state, &data))
            continue;

        if (decoder.decode_count_bit < SOMFY_KEYTIS_DATA_BITS)
            decoder.decode_data = (decoder.decode_data << 1) | data;
        else
            seed = (seed << 1) | data;
        decoder.decode_count_bit++;
    }

    if (decoder.decode_count_bit != SOMFY_KEYTIS_BIT_COUNT)
        return 1;

    uint64_t decoded = decoder.decode_data ^ (decoder.decode_data >> 8);
    if (((decoded >> 40) & 0x0Fu) != somfy_keytis_crc(decoded))
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.btn = (uint8_t)((decoded >> 48) & 0x0Fu);
    generic.cnt = (uint16_t)((decoded >> 24) & 0xFFFFu);
    generic.serial = (uint32_t)(decoded & 0xFFFFFFu);
    subghz_block_generic_commit_to_m1(&generic, p);
    subghz_decenc_ctl.n32_key2 = seed;
    return 0;
}
