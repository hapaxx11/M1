/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/phoenix_v2.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

static uint16_t phoenix_v2_decrypt_counter(uint64_t full_key)
{
    uint16_t encrypted = (uint16_t)(full_key >> 40);
    uint8_t byte1 = (uint8_t)(encrypted >> 8);
    uint8_t byte2 = (uint8_t)encrypted;
    uint8_t xor_key1 = (uint8_t)(full_key >> 24);
    uint8_t xor_key2 = (uint8_t)(full_key >> 16);

    for (uint8_t i = 0; i < 16u; i++)
    {
        uint8_t msb = byte1 & 0x80U;
        uint8_t lsb = byte2 & 1U;
        byte2 = (uint8_t)((byte2 >> 1) | msb);
        byte1 = (uint8_t)((byte1 << 1) | lsb);
        if (msb == 0)
        {
            byte1 ^= xor_key1;
            byte2 = (uint8_t)((byte2 ^ xor_key2) & 0x7FU);
        }
    }
    return (uint16_t)((uint16_t)byte2 << 8) | byte1;
}

uint8_t subghz_decode_phoenix_v2(uint16_t p, uint16_t pulsecount)
{
    const SubGhzProtocolDef *proto = &subghz_protocol_registry[p];
    const uint16_t te_short = proto->timing.te_short;
    const uint16_t te_long = proto->timing.te_long;
    const uint16_t te_delta = proto->timing.te_delta;
    SubGhzBlockDecoder decoder = {0};
    uint16_t start = pulsecount;

    for (uint16_t i = 0; i + 1u < pulsecount; i += 2)
    {
        if (DURATION_DIFF(subghz_decenc_ctl.pulse_times[i], te_short * 60u) < te_delta * 30u &&
            DURATION_DIFF(subghz_decenc_ctl.pulse_times[i + 1u], te_short * 6u) < te_delta * 4u)
        {
            start = i + 2u;
            break;
        }
    }
    if (start >= pulsecount)
        return 1;

    for (uint16_t i = start;
         i + 1u < pulsecount && decoder.decode_count_bit < proto->timing.min_count_bit_for_found;
         i += 2)
    {
        uint16_t low = subghz_decenc_ctl.pulse_times[i];
        uint16_t high = subghz_decenc_ctl.pulse_times[i + 1u];
        if (DURATION_DIFF(low, te_short) < te_delta &&
            DURATION_DIFF(high, te_long) < te_delta * 3u)
            subghz_protocol_blocks_add_bit(&decoder, 1);
        else if (DURATION_DIFF(low, te_long) < te_delta * 3u &&
                 DURATION_DIFF(high, te_short) < te_delta)
            subghz_protocol_blocks_add_bit(&decoder, 0);
        else
            break;
    }
    if (decoder.decode_count_bit != proto->timing.min_count_bit_for_found)
        return 1;

    uint64_t reversed = subghz_protocol_blocks_reverse_key(decoder.decode_data, 56);
    SubGhzBlockGeneric generic = {0};
    generic.data = decoder.decode_data;
    generic.data_count_bit = decoder.decode_count_bit;
    generic.serial = (uint32_t)reversed;
    generic.cnt = phoenix_v2_decrypt_counter(reversed);
    generic.btn = (uint8_t)((reversed >> 32) & 0x0FU);
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
