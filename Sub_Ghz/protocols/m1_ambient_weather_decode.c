/* See COPYING.txt for license details. */
/*
 * Ported from Momentum Firmware — https://github.com/Next-Flip/Momentum-Firmware
 * Original: lib/subghz/protocols/ambient_weather.c
 * Licensed under GPLv3
 */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"
#include "subghz_weather_parse.h"

#define AMBIENT_WEATHER_BIT_COUNT 60u
#define AMBIENT_WEATHER_PAYLOAD_BITS 48u
#define AMBIENT_WEATHER_HEADER_1 0x0FFD440000000000ULL
#define AMBIENT_WEATHER_HEADER_2 0x0001440000000000ULL
#define AMBIENT_WEATHER_HEADER_MASK 0x0FFFFC0000000000ULL

uint8_t subghz_decode_ambient_weather(uint16_t p, uint16_t pulsecount)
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
        else if (DURATION_DIFF(duration, te_long) < te_delta * 2)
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

        subghz_protocol_blocks_add_bit(&decoder, !data);
        if (decoder.decode_count_bit < AMBIENT_WEATHER_BIT_COUNT)
            continue;

        uint64_t header = decoder.decode_data & AMBIENT_WEATHER_HEADER_MASK;
        if (header != AMBIENT_WEATHER_HEADER_1 && header != AMBIENT_WEATHER_HEADER_2)
            continue;

        uint64_t payload = decoder.decode_data & 0xFFFFFFFFFFFFULL;
        SubGhzWeatherFields fields;
        if (!subghz_weather_parse(p, payload, AMBIENT_WEATHER_PAYLOAD_BITS, &fields))
            return 1;

        SubGhzBlockGeneric generic = {0};
        generic.data = payload;
        generic.data_count_bit = AMBIENT_WEATHER_PAYLOAD_BITS;
        subghz_block_generic_commit_to_m1(&generic, p);
        return 0;
    }

    return 1;
}
