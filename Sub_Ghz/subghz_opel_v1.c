/* See COPYING.txt for license details. */

/* Opel V1 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_opel_v1.h"
#include "subghz_manchester_row.h"
#include <string.h>

static uint32_t xtea_word(const char *key, uint8_t index)
{
    const uint8_t *p = (const uint8_t *)key + index * 4u;
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static uint64_t xtea_decrypt(uint64_t block)
{
    static const char key[] = "RobertBOSCH48331";
    uint32_t words[4];
    for (uint8_t i = 0; i < 4u; i++)
        words[i] = xtea_word(key, i);
    uint32_t v0 = block >> 32;
    uint32_t v1 = block;
    uint32_t sum = 0xC6EF3720u;
    for (uint8_t i = 0; i < 32u; i++) {
        v1 -= (sum + words[(sum >> 11) & 3u]) ^ (v0 + ((v0 >> 5) ^ (v0 << 4)));
        sum -= 0x9E3779B9u;
        v0 -= (sum + words[sum & 3u]) ^ (v1 + ((v1 >> 5) ^ (v1 << 4)));
    }
    return ((uint64_t)v0 << 32) | v1;
}

void subghz_opel_v1_init(SubGhzOpelV1Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->manchester = 1;
}

static bool manchester(SubGhzOpelV1Decoder *decoder, uint8_t event, bool *bit)
{
    static const uint8_t transitions[4] = {0x01, 0x91, 0x9B, 0xFB};
    const uint8_t next = (transitions[decoder->manchester] >> event) & 3u;
    if (next == decoder->manchester) {
        decoder->manchester = 1;
        return false;
    }
    decoder->manchester = next;
    if (next == 2u) {
        *bit = false;
        return true;
    }
    if (next == 1u) {
        *bit = true;
        return true;
    }
    return false;
}

static void add_bit(SubGhzOpelV1Decoder *decoder, bool bit)
{
    decoder->high = (decoder->high << 1) | (decoder->low >> 63);
    decoder->low = (decoder->low << 1) | bit;
    if (decoder->bit_count < 93u)
        decoder->bit_count++;
}

static bool finish(SubGhzOpelV1Decoder *decoder, SubGhzOpelV1Signal *signal,
                   bool *reset)
{
    if (decoder->bit_count < 93u)
        return false;
    if (((decoder->high >> 24) & 0x1Fu) != 2u)
        return false;
    *reset = true;
    const uint32_t serial = decoder->high & 0xFFFFFFu;
    const uint64_t cipher = decoder->low;
    const uint64_t plain = xtea_decrypt(cipher);
    if ((plain & 0xFFu) != 5u)
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->serial = serial;
    signal->button = plain >> 48;
    signal->counter = (plain >> 8) & 0xFFFFu;
    const uint64_t frame_high = (2ULL << 24) | serial;
    signal->data = (frame_high << 35) | (cipher >> 29);
    signal->key2 = cipher & 0x1FFFFFFFULL;
    return true;
}

bool subghz_opel_v1_feed(SubGhzOpelV1Decoder *decoder, bool level,
                         uint32_t duration, SubGhzOpelV1Signal *signal)
{
    const uint32_t short_diff = duration > 120u ? duration - 120u : 120u - duration;
    const uint32_t long_diff = duration > 240u ? duration - 240u : 240u - duration;
    uint8_t event;
    if (short_diff < 70u)
        event = level ? 0u : 2u;
    else if (long_diff < 70u)
        event = level ? 4u : 6u;
    else {
        subghz_opel_v1_init(decoder);
        return false;
    }
    bool bit;
    if (!manchester(decoder, event, &bit))
        return false;
    add_bit(decoder, bit);
    bool reset = false;
    const bool found = finish(decoder, signal, &reset);
    if (reset)
        subghz_opel_v1_init(decoder);
    return found;
}

static uint32_t opel_v1_write(const SubGhzKeyParams *params, SubGhzRawPair *out,
                              uint8_t repetitions)
{
    const uint64_t cipher = ((params->key_value & 0x7FFFFFFFFULL) << 29) |
                            (params->key2 & 0x1FFFFFFFULL);
    const uint64_t plain = xtea_decrypt(cipher);
    if (((params->key_value >> 59) & 0x1Fu) != 2u || (plain & 0xFFu) != 5u)
        return 0u;
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 16u; i++) {
            subghz_manchester_row_add(out, &pos, &low, true, 120u);
            subghz_manchester_row_add(out, &pos, &low, false, 120u);
        }
        for (uint8_t i = 0; i < 93u; i++) {
            bool bit;
            if (i < 64u)
                bit = ((params->key_value >> (63u - i)) & 1u) != 0u;
            else
                bit = ((params->key2 >> (92u - i)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, bit, 120u);
            subghz_manchester_row_add(out, &pos, &low, !bit, 120u);
        }
        subghz_manchester_row_add(out, &pos, &low, false, 1000u);
    }
    return pos + 1u;
}

uint32_t subghz_opel_v1_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions)
{
    if (!params || params->bit_count != 93u || !params->key2_present ||
        repetitions == 0u)
        return 0u;
    return opel_v1_write(params, NULL, repetitions);
}

uint32_t subghz_opel_v1_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions)
{
    const uint32_t required = subghz_opel_v1_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return opel_v1_write(params, out, repetitions);
}
