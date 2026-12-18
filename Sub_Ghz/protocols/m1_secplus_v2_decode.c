/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/secplus_v2.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

#define SECPLUS_V2_HEADER       0x3C0000000000ULL
#define SECPLUS_V2_HEADER_MASK  0xFFFF3C0000000000ULL
#define SECPLUS_V2_PACKET_MASK  0x030000000000ULL
#define SECPLUS_V2_PACKET_2     0x010000000000ULL

uint8_t subghz_decode_security_plus_20(uint16_t p, uint16_t pulsecount)
{
    static uint64_t packet1;
    static bool have_packet1;
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;

    if (pulsecount < 2u ||
        DURATION_DIFF(subghz_decenc_ctl.pulse_times[0], te_long * 130u) >= te_delta * 100u)
        return 1;

    SubGhzBlockDecoder decoder = {0};
    bool found = false;
    for (uint8_t initial = 0; initial < 4u && !found; initial++)
    for (uint16_t start = 1; start <= 3u && !found; start++)
    {
        decoder = (SubGhzBlockDecoder){0};
        ManchesterState state = (ManchesterState)initial;
        for (uint16_t i = start;
             i < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
             i++)
        {
            uint16_t duration = subghz_decenc_ctl.pulse_times[i];
            bool high = (i & 1u) != 0;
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
        uint8_t half[10] = {0};
        uint32_t fixed = 0;
        found = decoder.decode_count_bit == proto->timing.min_count_bit_for_found &&
                (decoder.decode_data & SECPLUS_V2_HEADER_MASK) == SECPLUS_V2_HEADER &&
                m1_secplus_v2_decode_half(decoder.decode_data, half, &fixed) == 0;
    }
    if (!found)
        return 1;

    bool second = (decoder.decode_data & SECPLUS_V2_PACKET_MASK) == SECPLUS_V2_PACKET_2;
    if (!second)
    {
        packet1 = decoder.decode_data;
        have_packet1 = true;
        return 1;
    }
    if (!have_packet1)
        return 1;

    uint32_t fixed[2] = {0};
    uint8_t halves[2][10] = {{0}};
    uint32_t rolling = 0;
    uint64_t decoded = 0;
    have_packet1 = false;
    int half1 = m1_secplus_v2_decode_half(packet1, halves[0], &fixed[0]);
    int half2 = m1_secplus_v2_decode_half(decoder.decode_data, halves[1], &fixed[1]);
    int whole = (half1 || half2) ? -1 : m1_secplus_v2_decode(fixed, halves, &rolling, &decoded);
    if (whole != 0)
        return 1;

    SubGhzBlockGeneric generic = {0};
    generic.data = decoded;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.serial = (fixed[0] << 20) | fixed[1];
    generic.cnt = rolling;
    generic.btn = (uint8_t)(fixed[0] >> 12);
    subghz_block_generic_commit_to_m1(&generic, p);
    subghz_decenc_ctl.n32_key2 = packet1;
    return 0;
}

uint8_t m1_secplus_v2_decode(uint32_t fixed[], uint8_t half_codes[][10],
                             uint32_t *rolling_code, uint64_t *out_bits)
{
    uint8_t digits[18] = {0};
    digits[0] = half_codes[1][8];
    digits[1] = half_codes[0][8];
    for (uint8_t i = 4; i < 8; i++) digits[i - 2] = half_codes[1][i];
    for (uint8_t i = 4; i < 8; i++) digits[i + 2] = half_codes[0][i];
    for (uint8_t i = 0; i < 4; i++) digits[i + 10] = half_codes[1][i];
    for (uint8_t i = 0; i < 4; i++) digits[i + 14] = half_codes[0][i];

    uint32_t rolling = 0;
    for (uint8_t i = 0; i < 18; i++) rolling = rolling * 3u + digits[i];
    if (rolling >= 0x10000000UL)
        return 1;
    *rolling_code = reverse32(rolling) >> 4;

    *out_bits = ((uint64_t)(fixed[0] & 0xFFU) << 32) |
                ((uint64_t)((fixed[0] >> 8) & 0xFFU) << 24) |
                ((uint64_t)((fixed[0] >> 16) & 0xFFU) << 16) |
                ((uint64_t)(fixed[1] & 0xFFU) << 12) |
                ((uint64_t)((fixed[1] >> 8) & 0xFFU) << 4) |
                ((fixed[1] >> 20) & 0x0FU);
    return 0;
}

uint8_t m1_secplus_v2_decode_half(uint64_t in_bits, uint8_t *half_code, uint32_t *out_bits)
{
    uint16_t p[3] = {0};
    uint8_t order = (in_bits >> 34) & 0x0FU;
    uint8_t invert = (in_bits >> 30) & 0x0FU;
    uint32_t data = (uint32_t)in_bits & 0x3FFFFFFFUL;

    for (int8_t i = 29; i >= 0; i -= 3)
    {
        p[0] = (uint16_t)((p[0] << 1) | ((data >> i) & 1U));
        p[1] = (uint16_t)((p[1] << 1) | ((data >> (i - 1)) & 1U));
        p[2] = (uint16_t)((p[2] << 1) | ((data >> (i - 2)) & 1U));
    }

    switch (invert)
    {
    case 0x00: p[0] = ~p[0] & 0x03FFU; p[1] = ~p[1] & 0x03FFU; break;
    case 0x01: p[1] = ~p[1] & 0x03FFU; break;
    case 0x02: p[2] = ~p[2] & 0x03FFU; break;
    case 0x04:
        p[0] = ~p[0] & 0x03FFU; p[1] = ~p[1] & 0x03FFU; p[2] = ~p[2] & 0x03FFU; break;
    case 0x05:
    case 0x0A: p[0] = ~p[0] & 0x03FFU; p[2] = ~p[2] & 0x03FFU; break;
    case 0x06: p[1] = ~p[1] & 0x03FFU; p[2] = ~p[2] & 0x03FFU; break;
    case 0x08: p[0] = ~p[0] & 0x03FFU; break;
    case 0x09: break;
    default: return 1;
    }

    uint16_t a = p[0], b = p[1], c = p[2];
    switch (order)
    {
    case 0x06:
    case 0x09: p[2] = a; p[1] = b; p[0] = c; break;
    case 0x08:
    case 0x04: p[1] = a; p[2] = b; p[0] = c; break;
    case 0x01: p[2] = a; p[0] = b; p[1] = c; break;
    case 0x00: p[0] = a; p[2] = b; p[1] = c; break;
    case 0x05: p[1] = a; p[0] = b; p[2] = c; break;
    case 0x02:
    case 0x0A: break;
    default: return 2;
    }

    uint8_t control = (uint8_t)((order << 4) | invert);
    uint8_t k = 0;
    for (int8_t i = 6; i >= 0; i -= 2) half_code[k++] = (control >> i) & 3U;
    for (int8_t i = 8; i >= 0; i -= 2) half_code[k++] = (p[2] >> i) & 3U;
    for (uint8_t i = 0; i < 9; i++)
        if (half_code[i] == 3U) return 1;
    *out_bits = (uint32_t)(p[0] << 10) | p[1];
    return 0;
}
