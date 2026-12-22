/* See COPYING.txt for license details. */

/* Audi V3 codec adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_audi_v3.h"
#include <string.h>

void subghz_audi_v3_init(SubGhzAudiV3Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static void clear(SubGhzAudiV3Decoder *decoder)
{
    decoder->preamble_count = 0;
    decoder->half = false;
    decoder->bit_count = 0;
}

static void append(SubGhzAudiV3Decoder *decoder, bool level)
{
    if (decoder->bit_count < sizeof(decoder->bits))
        decoder->bits[decoder->bit_count++] = !level;
}

static bool bcm2_valid(const uint8_t bytes[12])
{
    if ((bytes[0] & 0x80u) != 0u)
        return false;
    bool zero = true;
    bool ones = true;
    uint8_t sum = 0;
    for (uint8_t i = 1; i <= 6u; i++) {
        zero &= bytes[i] == 0u;
        ones &= bytes[i] == 0xFFu;
    }
    for (uint8_t i = 0; i < 11u; i++)
        sum += bytes[i];
    return !zero && !ones && sum == bytes[11];
}

static void pack_bytes(uint8_t bytes[12], uint64_t data, uint32_t counter,
                       uint8_t check)
{
    for (uint8_t i = 0; i < 8u; i++)
        bytes[i] = data >> (56u - i * 8u);
    bytes[8] = counter >> 16;
    bytes[9] = counter >> 8;
    bytes[10] = counter;
    bytes[11] = check;
}

bool subghz_audi_v3_bcm2_key_file(uint64_t data, uint32_t counter, uint8_t check)
{
    uint8_t bytes[12];
    pack_bytes(bytes, data, counter, check);
    return bytes[0] != 0x0Cu && bytes[0] != 0x0Du && bcm2_valid(bytes);
}

static bool bcm2_decode(const SubGhzAudiV3Decoder *decoder, bool has_gap,
                        bool gap_level, SubGhzAudiV3Signal *signal)
{
    uint8_t bits[97];
    memcpy(bits, decoder->bits, decoder->bit_count);
    uint8_t count = decoder->bit_count;
    if (count == 96u && has_gap)
        bits[count++] = !gap_level;
    if (count != 97u)
        return false;
    const uint8_t invert = bits[0] & 1u;
    uint8_t bytes[12] = {0};
    for (uint8_t i = 1; i < 97u; i++)
        bytes[(i - 1u) >> 3] = (bytes[(i - 1u) >> 3] << 1) |
                               ((bits[i] ^ invert) & 1u);
    if (!bcm2_valid(bytes))
        return false;
    memset(signal, 0, sizeof(*signal));
    for (uint8_t i = 0; i < 8u; i++)
        signal->data = (signal->data << 8) | bytes[i];
    const uint32_t counter = ((uint32_t)bytes[8] << 16) |
                             ((uint32_t)bytes[9] << 8) | bytes[10];
    signal->key2 = SUBGHZ_AUDI_V3_BCM2_FLAG | ((uint64_t)counter << 8) | bytes[11];
    signal->button = bytes[0];
    signal->counter = counter & 0xFFFFu;
    signal->crc_valid = true;
    return true;
}

static uint64_t field(const SubGhzAudiV3Decoder *decoder, uint8_t offset,
                      uint8_t length)
{
    uint64_t value = 0;
    for (uint8_t i = 0; i < length; i++)
        value = (value << 1) | (decoder->bits[offset + i] & 1u);
    return value;
}

static bool process(const SubGhzAudiV3Decoder *decoder, bool has_gap,
                    bool gap_level, SubGhzAudiV3Signal *signal)
{
    if (bcm2_decode(decoder, has_gap, gap_level, signal))
        return true;
    if (decoder->bit_count < 96u)
        return false;
    const uint8_t button = field(decoder, 0, 8);
    const uint64_t hop = field(decoder, 8, 56);
    if ((button != 0x0Cu && button != 0x0Du) ||
        hop == 0u || hop == 0x00FFFFFFFFFFFFFFULL)
        return false;
    const uint32_t counter = field(decoder, 64, 24);
    const uint8_t check = field(decoder, 88, 8);
    memset(signal, 0, sizeof(*signal));
    signal->data = ((uint64_t)button << 56) | hop;
    signal->key2 = ((uint64_t)counter << 8) | check;
    signal->button = button;
    signal->counter = counter & 0xFFFFu;
    return true;
}

bool subghz_audi_v3_feed(SubGhzAudiV3Decoder *decoder, bool level,
                         uint32_t duration, SubGhzAudiV3Signal *signal)
{
    const bool in_preamble = duration >= 220u && duration <= 470u;
    const bool is_long = duration >= 580u && duration <= 980u;
    const bool is_short = duration < 580u;
    switch (decoder->step) {
    case AudiV3Reset:
        if (in_preamble) {
            decoder->preamble_count = 1;
            decoder->step = AudiV3Preamble;
        }
        return false;
    case AudiV3Preamble:
        if (in_preamble) {
            decoder->preamble_count++;
            return false;
        }
        if (is_long && decoder->preamble_count >= 20u) {
            decoder->step = AudiV3Data;
            decoder->bit_count = 0;
            append(decoder, level);
            decoder->half = false;
        } else {
            clear(decoder);
            decoder->step = AudiV3Reset;
        }
        return false;
    case AudiV3Data:
        if (duration >= 980u) {
            const bool found = process(decoder, true, level, signal);
            clear(decoder);
            decoder->step = AudiV3Reset;
            return found;
        }
        if (is_long) {
            if (decoder->half) {
                const bool found = process(decoder, false, false, signal);
                clear(decoder);
                decoder->step = AudiV3Reset;
                return found;
            }
            append(decoder, level);
        } else if (is_short) {
            if (decoder->half) {
                append(decoder, level);
                decoder->half = false;
            } else {
                decoder->half = true;
            }
        }
        if (decoder->bit_count >= 97u) {
            const bool found = process(decoder, false, false, signal);
            clear(decoder);
            decoder->step = AudiV3Reset;
            return found;
        }
        return false;
    default:
        subghz_audi_v3_init(decoder);
        return false;
    }
}
