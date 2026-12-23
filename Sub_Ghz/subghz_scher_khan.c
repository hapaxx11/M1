/* See COPYING.txt for license details. */

/*
 * Scher-Khan Magic Code / Magicar PRO codec and waveform encoder.
 * Derived from Flipper-ARF scher_khan.c, with KAT's corrected 51-bit serial
 * mask and inverted-button handling. Hardware-independent and host-testable.
 */

#include "subghz_scher_khan.h"
#include <string.h>

static const uint8_t sk_pi_bytes[146] = {
    0x24,0x3F,0x6A,0x88,0x85,0xA3,0x08,0xD3,0x13,0x19,0x8A,0x2E,0x03,0x70,0x73,0x44,
    0xA4,0x09,0x38,0x22,0x29,0x9F,0x31,0xD0,0x08,0x2E,0xFA,0x98,0xEC,0x4E,0x6C,0x89,
    0x45,0x28,0x21,0xE6,0x38,0xD0,0x13,0x77,0xBE,0x54,0x66,0xCF,0x34,0xE9,0x0C,0x6C,
    0xC0,0xAC,0x29,0xB7,0xC9,0x7C,0x50,0xDD,0x3F,0x84,0xD5,0xB5,0xB5,0x47,0x09,0x17,
    0x92,0x16,0xD5,0xD9,0x89,0x79,0xFB,0x1B,0xD1,0x31,0x0B,0xA6,0x98,0xDF,0xB5,0xAC,
    0x2F,0xFD,0x72,0xDB,0xD0,0x1A,0xDF,0xB7,0xB8,0xE1,0xAF,0xED,0x6A,0x26,0x7E,0x96,
    0xBA,0x7C,0x90,0x45,0xF1,0x2C,0x7F,0x99,0x24,0xA1,0x99,0x47,0xB3,0x91,0x6C,0xF7,
    0x08,0x01,0xF2,0xE2,0x85,0x8E,0xFC,0x16,0x63,0x69,0x20,0xD8,0x71,0x57,0x4E,0x69,
    0xA4,0x58,0xFE,0xA3,0xF4,0x93,0x3D,0x7E,0x0D,0x95,0x74,0x8F,0x72,0x8E,0xB6,0x58,
    0x71,0x8B,
};

static const uint8_t sk_pro1_encoded[64] = {
    0x63,0x5A,0x58,0x98,0xD6,0xB3,0x7E,0x91,0x37,0x1E,0xBB,0x78,0x43,0x06,0x20,0x65,
    0xC7,0x4B,0x3F,0x73,0x0D,0xAE,0x36,0x86,0x1E,0x7A,0xDA,0xEB,0xBB,0x0F,0x5A,0xA9,
    0x26,0x3A,0x51,0xB2,0x7A,0xE0,0x44,0x61,0xAC,0x53,0x02,0xFA,0x42,0xBD,0x2D,0x6F,
    0x85,0xBB,0x4A,0xB5,0xF9,0x28,0x46,0xAF,0x2B,0xB4,0xB2,0x90,0xD0,0x05,0x19,0x64,
};

static const uint8_t sk_pro2_encoded[64] = {
    0x90,0x27,0xA3,0x9C,0xEA,0x6B,0x8B,0x4F,0x91,0x47,0x58,0x87,0x8A,0xD8,0xD1,0x99,
    0x3B,0xCD,0x15,0xFE,0xF4,0x1D,0xEE,0xE1,0xBF,0xA4,0x9E,0xCB,0x1C,0x72,0x5F,0x95,
    0xAC,0x28,0xB0,0x36,0x53,0x3D,0x36,0xAA,0x33,0x67,0x19,0x7F,
};

static const uint8_t sk_pro_crc_encoded[2] = {0x5B, 0x8C};

static void sk_pi_decode(uint8_t *out, const uint8_t *encoded, size_t offset, size_t len)
{
    for (size_t i = 0; i < len; i++)
        out[i] = encoded[i] ^ sk_pi_bytes[offset + i];
}

static uint8_t scher_khan_pro_checksum(const uint8_t *data, uint8_t poly)
{
    uint8_t cs = 0xFF;
    for (uint8_t a = 0; a < 6; a++)
    {
        uint8_t c = data[a];
        for (uint8_t b = 0; b < 8; b++)
        {
            const uint8_t old = cs;
            cs <<= 1;
            if ((old ^ c) & 0x80)
                cs ^= poly;
            c <<= 1;
        }
    }
    return cs;
}

static void scher_khan_pro_decrypt(const uint8_t *encrypted, uint8_t *decrypted,
                                   const uint8_t *key_table)
{
    memset(decrypted, 0, 7);
    decrypted[0] = encrypted[0];
    uint8_t pkt_cnt = encrypted[0] & 0x0F;

    for (int i = 1; i < 6; i++)
    {
        for (int j = 0; j < 4; j++)
        {
            const uint8_t cr = key_table[(pkt_cnt << 2) + j];
            const uint8_t s = encrypted[i];
            uint8_t bit = 0x80 >> (cr >> 4);
            if ((s & bit) == bit)
                decrypted[i] |= 0x80 >> (j << 1);
            bit = 0x80 >> (cr & 0x0F);
            if ((s & bit) == bit)
                decrypted[i] |= 0x80 >> ((j << 1) + 1);
        }
        pkt_cnt = (pkt_cnt + 1) & 0x0F;
        decrypted[i] ^= encrypted[i - 1];
    }
}

static void scher_khan_pro_encrypt(const uint8_t *plain, uint8_t *encrypted,
                                   const uint8_t *key_table)
{
    uint8_t src[7];
    memcpy(src, plain, 7);
    memset(encrypted, 0, 7);
    encrypted[0] = src[0];
    uint8_t pkt_cnt = src[0] & 0x0F;

    for (int i = 1; i < 6; i++)
    {
        src[i] ^= encrypted[i - 1];
        for (int j = 0; j < 4; j++)
        {
            const uint8_t cr = key_table[(pkt_cnt << 2) + j];
            const uint8_t s = src[i];
            uint8_t bit = 0x80 >> (j << 1);
            if ((s & bit) == bit)
                encrypted[i] |= 0x80 >> (cr >> 4);
            bit = 0x80 >> ((j << 1) + 1);
            if ((s & bit) == bit)
                encrypted[i] |= 0x80 >> (cr & 0x0F);
        }
        pkt_cnt = (pkt_cnt + 1) & 0x0F;
    }
}

static void scher_khan_bytes_to_u64(const uint8_t bytes[7], uint64_t *data)
{
    *data = 0;
    for (uint8_t i = 0; i < 7; i++)
        *data = (*data << 8) | bytes[i];
}

static void scher_khan_u64_to_bytes(uint64_t data, uint8_t bytes[7])
{
    for (uint8_t i = 0; i < 7; i++)
        bytes[i] = (uint8_t)(data >> (48u - i * 8u));
}

uint8_t subghz_scher_khan_variant_from_bits(uint32_t bit_count)
{
    if (bit_count == 35u)
        return SCHER_KHAN_VARIANT_STATIC;
    if (bit_count == 51u)
        return SCHER_KHAN_VARIANT_DYNAMIC;
    if (bit_count == 57u)
        return SCHER_KHAN_VARIANT_PRO;
    if (bit_count == 63u || bit_count == 64u || bit_count == 81u || bit_count == 82u)
        return SCHER_KHAN_VARIANT_RESPONSE;
    return SCHER_KHAN_VARIANT_UNKNOWN;
}

bool subghz_scher_khan_pro_decode(uint64_t data, uint32_t *serial,
                                  uint8_t *button, uint16_t *counter,
                                  uint8_t *pro_kind)
{
    uint8_t encrypted[7], decrypted[7], key_table[64], crc_polys[2];
    scher_khan_u64_to_bytes(data, encrypted);
    sk_pi_decode(crc_polys, sk_pro_crc_encoded, 144, 2);

    uint8_t poly;
    if (scher_khan_pro_checksum(encrypted, crc_polys[0]) == encrypted[6])
    {
        sk_pi_decode(key_table, sk_pro1_encoded, 0, 64);
        poly = crc_polys[0];
        if (pro_kind) *pro_kind = 1;
    }
    else if (scher_khan_pro_checksum(encrypted, crc_polys[1]) == encrypted[6])
    {
        sk_pi_decode(key_table, sk_pro2_encoded, 64, 64);
        poly = crc_polys[1];
        if (pro_kind) *pro_kind = 2;
    }
    else
    {
        return false;
    }
    (void)poly;
    scher_khan_pro_decrypt(encrypted, decrypted, key_table);
    if (serial) *serial = ((uint32_t)decrypted[0] << 16) |
                          ((uint32_t)decrypted[1] << 8) | decrypted[2];
    if (button) *button = decrypted[3] & 0x0F;
    if (counter) *counter = ((uint16_t)decrypted[4] << 8) | decrypted[5];
    return true;
}

uint64_t subghz_scher_khan_pro_encode(uint64_t data, uint8_t button,
                                      uint16_t counter, uint8_t *pro_kind)
{
    uint8_t encrypted[7], decrypted[7], key_table[64], crc_polys[2];
    scher_khan_u64_to_bytes(data, encrypted);
    sk_pi_decode(crc_polys, sk_pro_crc_encoded, 144, 2);

    uint8_t poly;
    if (scher_khan_pro_checksum(encrypted, crc_polys[0]) == encrypted[6])
    {
        sk_pi_decode(key_table, sk_pro1_encoded, 0, 64);
        poly = crc_polys[0];
        if (pro_kind) *pro_kind = 1;
    }
    else
    {
        sk_pi_decode(key_table, sk_pro2_encoded, 64, 64);
        poly = crc_polys[1];
        if (pro_kind) *pro_kind = 2;
    }

    scher_khan_pro_decrypt(encrypted, decrypted, key_table);
    decrypted[3] = (decrypted[3] & 0xE0) | (button & 0x0F);
    decrypted[4] = (uint8_t)(counter >> 8);
    decrypted[5] = (uint8_t)counter;
    scher_khan_pro_encrypt(decrypted, encrypted, key_table);
    encrypted[6] = scher_khan_pro_checksum(encrypted, poly);

    uint64_t result;
    scher_khan_bytes_to_u64(encrypted, &result);
    return result & 0x01FFFFFFFFFFFFFFULL;
}

uint64_t subghz_scher_khan_dynamic_encode(uint64_t data, uint8_t button,
                                          uint16_t counter)
{
    const uint8_t original_button = (data >> 24) & 0x0F;
    const bool has_inverted_button =
        ((data >> 16) & 0x0F) == ((~original_button) & 0x0F);

    uint64_t result = data & 0x7FFFFFFFF0000ULL;
    result = (result & ~(0x0FULL << 24)) | ((uint64_t)(button & 0x0F) << 24);
    if (has_inverted_button)
        result = (result & ~(0x0FULL << 16)) | ((uint64_t)((~button) & 0x0F) << 16);
    return result | counter;
}

static bool scher_khan_name_equals(const char *name, const char *expected)
{
    size_t i = 0;
    if (!name)
        return false;
    for (; expected[i] && name[i]; i++)
    {
        char a = name[i], b = expected[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b)
            return false;
    }
    return expected[i] == '\0' && name[i] == '\0';
}

static bool scher_khan_name_is(const char *name)
{
    return scher_khan_name_equals(name, "Scher-Khan");
}

bool subghz_key_use_custom_encoder(const SubGhzKeyParams *params)
{
    if (!params)
        return false;
    if (scher_khan_name_is(params->protocol))
    {
        if (params->bit_count == 64u && params->extra[15] == SCHER_KHAN_VARIANT_UNKNOWN)
            return false;
        return params->bit_count <= 64u &&
               subghz_scher_khan_variant_from_bits(params->bit_count) !=
                   SCHER_KHAN_VARIANT_UNKNOWN;
    }
    if (scher_khan_name_equals(params->protocol, "Cham_Code"))
        return params->bit_count >= 7u && params->bit_count <= 9u;
    if (scher_khan_name_equals(params->protocol, "Cham_Tristate"))
        return params->bit_count == 10u;
    if (scher_khan_name_equals(params->protocol, "Toyota"))
        return params->bit_count >= 66u && params->bit_count <= 69u;
    return subghz_key_has_custom_encoder(params->protocol);
}

uint32_t subghz_scher_khan_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions)
{
    if (!params || repetitions == 0 || params->bit_count > 64u ||
        subghz_scher_khan_variant_from_bits(params->bit_count) == SCHER_KHAN_VARIANT_UNKNOWN)
        return 0;
    return (6u + 3u + 1u + (params->bit_count - 1u) + 1u) * repetitions;
}

static void scher_khan_pair(SubGhzRawPair *out, uint32_t *index,
                            uint32_t high, uint32_t low)
{
    out[*index].high_us = high;
    out[*index].low_us = low;
    (*index)++;
}

uint32_t subghz_scher_khan_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions)
{
    const uint32_t required = subghz_scher_khan_required_pairs(params, repetitions);
    if (!out || required == 0 || required > max_pairs)
        return 0;

    uint64_t data = params->key_value;
    const uint8_t variant = subghz_scher_khan_variant_from_bits(params->bit_count);
    uint16_t counter = 0;
    uint8_t button = params->btn ? (uint8_t)params->btn : 0;
    if (params->cnt_present)
    {
        counter = (uint16_t)(params->cnt + 1u);
    }
    else if (variant == SCHER_KHAN_VARIANT_PRO)
    {
        (void)subghz_scher_khan_pro_decode(data, NULL, NULL, &counter, NULL);
        counter++;
    }
    else
    {
        counter = (uint16_t)(data + 1u);
    }
    if (button == 0 && variant == SCHER_KHAN_VARIANT_PRO)
        (void)subghz_scher_khan_pro_decode(data, NULL, &button, NULL, NULL);
    else if (button == 0)
        button = (uint8_t)((data >> 24) & 0x0F);
    if (variant == SCHER_KHAN_VARIANT_DYNAMIC)
        data = subghz_scher_khan_dynamic_encode(data, button, counter);
    else if (variant == SCHER_KHAN_VARIANT_PRO)
        data = subghz_scher_khan_pro_encode(data, button, counter, NULL);

    uint32_t index = 0;
    for (uint8_t rep = 0; rep < repetitions; rep++)
    {
        for (uint8_t i = 0; i < 6u; i++)
            scher_khan_pair(out, &index, 750, 750);
        for (uint8_t i = 0; i < 3u; i++)
            scher_khan_pair(out, &index, 1500, 1500);
        scher_khan_pair(out, &index, 750, 750);
        for (int bit = (int)params->bit_count - 2; bit >= 0; bit--)
        {
            const uint32_t duration = ((data >> bit) & 1ULL) ? 1100u : 750u;
            scher_khan_pair(out, &index, duration, duration);
        }
        scher_khan_pair(out, &index, 1500, 0);
    }
    return index;
}
