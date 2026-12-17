/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/bresser_3ch.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"
#include "subghz_weather_parse.h"

static uint8_t bresser_commit(uint16_t p, uint64_t data, uint16_t bits)
{
    SubGhzWeatherFields fields;
    if (!subghz_weather_parse(p, data, bits, &fields))
        return 1;
    SubGhzBlockGeneric generic = {0};
    generic.data = data;
    generic.data_count_bit = bits;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}

uint8_t subghz_decode_bresser_3ch(uint16_t p, uint16_t pulsecount)
{
    SubGhzBlockDecoder decoder = {0};

    if (pulsecount >= 2u &&
        DURATION_DIFF(subghz_decenc_ctl.pulse_times[0], 475u) < 150u &&
        subghz_decenc_ctl.pulse_times[1] >= 3900u)
    {
        uint16_t i = 2;
        for (; i + 1u < pulsecount && decoder.decode_count_bit < 36u; i += 2)
        {
            uint16_t high = subghz_decenc_ctl.pulse_times[i];
            uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
            if (DURATION_DIFF(high, 475u) >= 150u)
                return 1;
            if (DURATION_DIFF(low, 950u) < 150u)
                subghz_protocol_blocks_add_bit(&decoder, 0);
            else if (DURATION_DIFF(low, 1900u) < 150u)
                subghz_protocol_blocks_add_bit(&decoder, 1);
            else
                return 1;
        }
        uint8_t tail = 0;
        for (; tail < 16u && i + 1u < pulsecount; tail++, i += 2)
        {
            if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], 475u) >= 150u ||
                DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1u], 950u) >= 150u)
                return 1;
        }
        if (tail != 16u)
            return 1;
        return bresser_commit(p, decoder.decode_data, 36);
    }

    uint16_t start = 0;
    bool preamble = true;
    for (uint8_t i = 0; i < 8u; i++)
    {
        if (i >= pulsecount ||
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], 750u) >= 150u)
        {
            preamble = false;
            break;
        }
    }
    if (preamble)
        start = 8u;

    for (uint16_t i = start;
         i + 1u < pulsecount && decoder.decode_count_bit < 40u; i += 2)
    {
        uint16_t high = subghz_decenc_ctl.pulse_times[i];
        uint16_t low = subghz_decenc_ctl.pulse_times[i + 1u];
        if (DURATION_DIFF(high, 250u) < 150u && DURATION_DIFF(low, 500u) < 150u)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else if (DURATION_DIFF(high, 500u) < 150u && DURATION_DIFF(low, 250u) < 150u)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else
            break;
    }
    return bresser_commit(p, decoder.decode_data, decoder.decode_count_bit);
}
