/* See COPYING.txt for license details. */
/*
 * Ported from Momentum Firmware — https://github.com/Next-Flip/Momentum-Firmware
 * Original: lib/subghz/protocols/lacrosse_tx141thbv2.c
 * Licensed under GPLv3
 *
 * m1_lacrosse_tx141thbv2_decode.c
 * LaCrosse TX141THBv2 weather sensor — 40/41 bits, PWM
 * te=208/417µs
 */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

#define LACROSSE_TX141THBV2_BIT_COUNT 41u
#define LACROSSE_TX141THBV2_PREAMBLE_PAIRS 4u

uint8_t subghz_decode_lacrosse_tx141thbv2(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t data_start = 0;
    bool preamble = true;

    for (uint16_t i = 0; i < LACROSSE_TX141THBV2_PREAMBLE_PAIRS * 2u; i += 2)
    {
        if (i + 1 >= pulsecount ||
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_short * 4u) >= te_delta * 2u ||
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1], te_short * 4u) >= te_delta * 2u)
        {
            preamble = false;
            break;
        }
    }
    if (preamble)
        data_start = LACROSSE_TX141THBV2_PREAMBLE_PAIRS * 2u;

    for (uint16_t i = data_start;
         i + 1 < pulsecount && decoder.decode_count_bit < LACROSSE_TX141THBV2_BIT_COUNT;
         i += 2)
    {
        uint16_t t_hi = subghz_decenc_ctl.pulse_times[i];
        uint16_t t_lo = subghz_decenc_ctl.pulse_times[i + 1];

        if (decoder.decode_count_bit >= proto->timing.min_count_bit_for_found &&
            DURATION_DIFF(t_hi, te_short * 3u) < te_delta * 2u &&
            DURATION_DIFF(t_lo, te_short * 4u) < te_delta * 2u)
        {
            break;
        }
        if (DURATION_DIFF(t_hi + t_lo, te_short + te_long) >= (uint16_t)(te_delta * 2u))
            break;
        subghz_protocol_blocks_add_bit(&decoder, t_hi > t_lo ? 1 : 0);
    }

    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found &&
        decoder.decode_count_bit != LACROSSE_TX141THBV2_BIT_COUNT)
    {
        return 1;
    }

    uint64_t data = decoder.decode_data;
    uint64_t normalized = data;
    if (decoder.decode_count_bit == LACROSSE_TX141THBV2_BIT_COUNT)
        normalized >>= 1;

    uint8_t msg[] = {
        (uint8_t)(normalized >> 32),
        (uint8_t)(normalized >> 24),
        (uint8_t)(normalized >> 16),
        (uint8_t)(normalized >> 8),
    };
    if (subghz_protocol_blocks_lfsr_digest8_reflect(msg, 4, 0x31, 0xF4) !=
        (uint8_t)(normalized & 0xFFu))
    {
        return 1;
    }

    SubGhzBlockGeneric generic = {0};
    generic.data = data;
    generic.data_count_bit = decoder.decode_count_bit;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
