/* See COPYING.txt for license details. */

/* PSA 2-Button codec adapted from KAT (BSD-3-Clause). */

#include "subghz_psa_two_button.h"
#include <string.h>

static const uint8_t psa_table[16] = {
    0x00, 0x00, 0x00, 0x00, 0x2D, 0x55, 0x3A, 0xCB,
    0x67, 0x84, 0xDC, 0x09, 0x81, 0x6B, 0x4B, 0xBB,
};

static void block_from_code(uint64_t code, uint8_t block[8])
{
    for (uint8_t i = 0; i < 8u; i++)
        block[i] = code >> (56u - 8u * i);
}

static uint64_t code_from_block(const uint8_t block[8])
{
    uint64_t code = 0;
    for (uint8_t i = 0; i < 8u; i++)
        code = (code << 8) | block[i];
    return code;
}

static uint8_t rotation(const uint8_t block[8])
{
    uint8_t bits = 0;
    for (uint8_t i = 0; i < 8u; i++) {
        uint8_t value = block[i];
        value = (value & 0x55u) + ((value >> 1) & 0x55u);
        value = (value & 0x33u) + ((value >> 2) & 0x33u);
        bits += (value & 0x0Fu) + (value >> 4);
    }
    return (bits & 7u) == 0u ? 1u : bits;
}

static void mix(const uint8_t block[8], uint8_t round, uint8_t out[8])
{
    const uint8_t base = 12u - 4u * round;
    out[0] = block[0] ^ block[2] ^ psa_table[base];
    out[1] = block[1] ^ block[3] ^ psa_table[base + 1u];
    out[2] = block[0];
    out[3] = block[1];
    out[4] = block[4] ^ block[6] ^ psa_table[base + 2u];
    out[5] = block[5] ^ block[7] ^ psa_table[base + 3u];
    out[6] = block[4];
    out[7] = block[5];
}

static void decrypt(uint64_t code, uint8_t block[8])
{
    block_from_code(code, block);
    for (uint8_t round = 0; round < 4u; round++) {
        uint8_t mixed[8];
        mix(block, round, mixed);
        if (round == 3u) {
            memcpy(block, mixed, 8);
        } else {
            const uint8_t amount = rotation(mixed);
            for (uint8_t i = 0; i < 8u; i++)
                block[i] = mixed[(i + amount) & 7u];
        }
    }
}

static uint64_t encrypt(uint8_t block[8])
{
    for (int8_t round = 3; round >= 0; round--) {
        uint8_t mixed[8];
        if (round < 3) {
            const uint8_t amount = rotation(block);
            for (uint8_t i = 0; i < 8u; i++)
                mixed[(i + amount) & 7u] = block[i];
        } else {
            memcpy(mixed, block, 8);
        }
        const uint8_t base = 12u - 4u * round;
        block[0] = mixed[2];
        block[1] = mixed[3];
        block[2] = mixed[0] ^ mixed[2] ^ psa_table[base];
        block[3] = mixed[1] ^ mixed[3] ^ psa_table[base + 1u];
        block[4] = mixed[6];
        block[5] = mixed[7];
        block[6] = mixed[4] ^ mixed[6] ^ psa_table[base + 2u];
        block[7] = mixed[5] ^ mixed[7] ^ psa_table[base + 3u];
    }
    return code_from_block(block);
}

static uint8_t check_byte(const uint8_t plain[8])
{
    uint8_t sum = 0;
    for (uint8_t i = 0; i < 6u; i++)
        sum += plain[i];
    const uint8_t value = (plain[3] << 3) ^ ((0u - (sum >> 2)) & 0x3Fu);
    return value == 0u ? 0xFFu : value;
}

static bool cipher_decode(uint64_t code, uint16_t *counter)
{
    uint8_t plain[8];
    decrypt(code, plain);
    if (plain[6] != plain[7] || plain[6] != check_byte(plain))
        return false;
    *counter = ((uint16_t)plain[2] << 8) | plain[3];
    return true;
}

static uint64_t next_code(uint64_t code, bool *verified)
{
    uint8_t plain[8];
    decrypt(code, plain);
    *verified = plain[6] == plain[7] && plain[6] == check_byte(plain);
    if (!*verified)
        return code;
    const uint16_t next = ((uint16_t)plain[2] << 8) + plain[3] + 1u;
    plain[2] = next >> 8;
    plain[3] = next;
    plain[6] = check_byte(plain);
    plain[7] = plain[6];
    return encrypt(plain);
}

void subghz_psa_two_button_init(SubGhzPsaTwoButtonDecoder *decoder)
{
    subghz_burst_init_skewed(&decoder->reader, 207, 2, decoder->storage,
                             sizeof(decoder->storage), decoder->pulses,
                             sizeof(decoder->pulses) / sizeof(decoder->pulses[0]));
}

static bool read_burst(SubGhzBurstReader *reader, SubGhzPsaTwoButtonSignal *signal)
{
    if ((reader->count != 154u && reader->count != 155u) || reader->halves[0] ||
        !reader->halves[1])
        return false;
    uint64_t extra = 0;
    uint64_t code = 0;
    for (uint8_t i = 0; i < 76u; i++) {
        bool bit;
        if (!subghz_burst_bit(reader, 2, i, &bit))
            return false;
        if (i < 12u)
            extra = (extra << 1) | bit;
        else
            code = (code << 1) | bit;
    }
    memset(signal, 0, sizeof(*signal));
    signal->data = code;
    signal->extra = extra;
    signal->verified = cipher_decode(code, &signal->counter);
    signal->button = extra & 0x0Fu;
    if (!signal->verified)
        signal->counter = 0;
    return true;
}

bool subghz_psa_two_button_feed(SubGhzPsaTwoButtonDecoder *decoder, bool level,
                                uint32_t duration, SubGhzPsaTwoButtonSignal *signal)
{
    return subghz_burst_feed(&decoder->reader, level, duration) && level &&
           duration >= 2000u && duration <= 3300u &&
           read_burst(&decoder->reader, signal);
}

typedef struct {
    SubGhzRawPair *out;
    uint32_t count;
    uint32_t capacity;
    uint32_t high;
    uint32_t last_duration;
    bool last_level;
    bool last_valid;
    bool failed;
} PsaTwoWriter;

static void flush_level(PsaTwoWriter *writer)
{
    if (!writer->last_valid)
        return;
    if (writer->last_level) {
        if (writer->high)
            writer->failed = true;
        writer->high = writer->last_duration;
    } else if (writer->high) {
        if (writer->out && writer->count < writer->capacity) {
            writer->out[writer->count].high_us = writer->high;
            writer->out[writer->count].low_us = writer->last_duration;
        }
        writer->count++;
        writer->high = 0;
    }
    writer->last_valid = false;
}

static void write_level(PsaTwoWriter *writer, bool level, uint32_t duration)
{
    if (writer->last_valid && writer->last_level == level) {
        writer->last_duration += duration;
        return;
    }
    flush_level(writer);
    writer->last_valid = true;
    writer->last_level = level;
    writer->last_duration = duration;
}

static void write_frame(PsaTwoWriter *writer, uint32_t extra, uint64_t code)
{
    write_level(writer, false, 6900);
    write_level(writer, true, 207);
    for (uint8_t i = 0; i < 76u; i++) {
        const bool bit = i < 12u ? ((extra >> (11u - i)) & 1u) != 0u
                                 : ((code >> (75u - i)) & 1u) != 0u;
        write_level(writer, bit, 207);
        write_level(writer, !bit, 207);
    }
    write_level(writer, true, 2500);
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || params->bit_count != 76u || !params->key2_present || repetitions != 1u)
        return 0;
    bool verified;
    const uint64_t code = next_code(params->key_value, &verified);
    PsaTwoWriter writer = {.out = out, .capacity = max_pairs};
    for (uint8_t copy = 0; copy < 3u; copy++) {
        write_level(&writer, true, 78000);
        write_frame(&writer, params->key2 & 0xFFFu, code);
        write_level(&writer, false, 120929);
    }
    flush_level(&writer);
    if (writer.failed || writer.high || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_psa_two_button_required_pairs(const SubGhzKeyParams *params,
                                              uint8_t repetitions)
{
    return encode_internal(params, NULL, 0, repetitions);
}

uint32_t subghz_psa_two_button_encode(const SubGhzKeyParams *params,
                                      SubGhzRawPair *out, uint32_t max_pairs,
                                      uint8_t repetitions)
{
    if (!out)
        return 0;
    return encode_internal(params, out, max_pairs, repetitions);
}
