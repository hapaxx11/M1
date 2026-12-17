/* See COPYING.txt for license details. */
/*
 * Ported from Momentum Firmware — https://github.com/Next-Flip/Momentum-Firmware
 * Original: lib/subghz/protocols/honeywell.c
 * Licensed under GPLv3
 */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

static uint16_t honeywell_crc16(const uint8_t *msg, uint8_t len, uint16_t polynomial)
{
    uint16_t remainder = 0;
    for (uint8_t byte = 0; byte < len; byte++)
    {
        remainder ^= (uint16_t)msg[byte] << 8;
        for (uint8_t bit = 0; bit < 8; bit++)
        {
            remainder = (remainder & 0x8000u) ?
                (uint16_t)((remainder << 1) ^ polynomial) : (uint16_t)(remainder << 1);
        }
    }
    return remainder;
}

uint8_t subghz_decode_honeywell(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    ManchesterState state = ManchesterStateMid1;

    for (uint16_t i = 0; i < pulsecount; i++)
    {
        uint16_t duration = subghz_decenc_ctl.pulse_times[i];
        bool is_high = (i & 1u) == 0;
        ManchesterEvent event = ManchesterEventReset;
        if (DURATION_DIFF(duration, te_short) < te_delta)
            event = is_high ? ManchesterEventShortHigh : ManchesterEventShortLow;
        else if (DURATION_DIFF(duration, te_long) < te_delta * 2)
            event = is_high ? ManchesterEventLongHigh : ManchesterEventLongLow;

        if (event == ManchesterEventReset)
        {
            decoder.decode_data = 0;
            decoder.decode_count_bit = 0;
            manchester_advance(state, ManchesterEventReset, &state, NULL);
            continue;
        }

        bool data;
        if (!manchester_advance(state, event, &state, &data))
            continue;
        subghz_protocol_blocks_add_bit(&decoder, data);
        if (decoder.decode_count_bit < 62u)
            continue;

        uint16_t preamble = (uint16_t)(decoder.decode_data >> 48);
        if (preamble != 0x3FFEu && preamble != 0x7FFEu && preamble != 0xFFFEu)
        {
            if (decoder.decode_count_bit >= 64u)
            {
                decoder.decode_data = 0;
                decoder.decode_count_bit = 0;
            }
            continue;
        }

        uint8_t body[] = {
            (uint8_t)(decoder.decode_data >> 40),
            (uint8_t)(decoder.decode_data >> 32),
            (uint8_t)(decoder.decode_data >> 24),
            (uint8_t)(decoder.decode_data >> 16),
        };
        uint8_t channel = (uint8_t)((decoder.decode_data >> 44) & 0x0Fu);
        uint16_t polynomial;
        if (channel == 2u || channel == 4u || channel == 10u)
            polynomial = 0x8050;
        else if (channel == 8u)
            polynomial = 0x8005;
        else
            return 1;

        if (honeywell_crc16(body, 4, polynomial) != (uint16_t)decoder.decode_data)
            return 1;

        SubGhzBlockGeneric generic = {0};
        generic.data = 0xFFFE000000000000ULL |
                       (decoder.decode_data & 0xFFFFFFFFFFFFULL);
        generic.data_count_bit = 64;
        generic.serial = (uint32_t)((generic.data >> 24) & 0xFFFFFu);
        generic.btn = (uint8_t)(generic.data >> 16);
        subghz_block_generic_commit_to_m1(&generic, p);
        return 0;
    }
    return 1;
}
