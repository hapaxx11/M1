/* See COPYING.txt for license details. */

/* Mazda Siemens codec adapted from KAT (BSD-3-Clause). */

#include "subghz_mazda_siemens.h"
#include <string.h>

static bool duration_near(uint32_t value, uint32_t expected)
{
    const uint32_t diff = value > expected ? value - expected : expected - value;
    return diff < 100u;
}

static bool short_duration(uint32_t duration)
{
    return duration_near(duration, 250);
}

static bool long_duration(uint32_t duration)
{
    return duration_near(duration, 500);
}

void subghz_mazda_siemens_init(SubGhzMazdaSiemensDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static void collect_bit(SubGhzMazdaSiemensDecoder *decoder, uint8_t state)
{
    const uint8_t index = decoder->bit_count >> 3;
    if (index < 14u) {
        decoder->buffer[index] <<= 1;
        if (state == 0u)
            decoder->buffer[index] |= 1u;
    }
    decoder->bit_count++;
}

static bool process_pair(SubGhzMazdaSiemensDecoder *decoder,
                         uint32_t first, uint32_t second)
{
    const bool first_short = short_duration(first);
    const bool first_long = long_duration(first);
    const bool second_short = short_duration(second);
    const bool second_long = long_duration(second);
    if (first_long && second_short) {
        collect_bit(decoder, 0);
        collect_bit(decoder, 1);
        decoder->previous_state = 1;
        return true;
    }
    if (first_short && second_long) {
        collect_bit(decoder, 1);
        decoder->previous_state = 0;
        return true;
    }
    if (first_short && second_short) {
        collect_bit(decoder, decoder->previous_state);
        return true;
    }
    if (first_long && second_long) {
        collect_bit(decoder, 0);
        collect_bit(decoder, 1);
        decoder->previous_state = 0;
        return true;
    }
    return false;
}

static uint8_t parity(uint8_t value)
{
    value ^= value >> 4;
    value ^= value >> 2;
    value ^= value >> 1;
    return value & 1u;
}

static void deobfuscate(uint8_t data[8])
{
    if (parity(data[7])) {
        const uint8_t mask = data[6];
        for (uint8_t i = 0; i < 6u; i++)
            data[i] ^= mask;
    } else {
        const uint8_t mask = data[5];
        for (uint8_t i = 0; i < 5u; i++)
            data[i] ^= mask;
        data[6] ^= mask;
    }
    const uint8_t old5 = data[5];
    const uint8_t old6 = data[6];
    data[5] = (old5 & 0xAAu) | (old6 & 0x55u);
    data[6] = (old5 & 0x55u) | (old6 & 0xAAu);
}

static void obfuscate(uint8_t data[8])
{
    const uint8_t old5 = data[5];
    const uint8_t old6 = data[6];
    data[5] = (old5 & 0xAAu) | (old6 & 0x55u);
    data[6] = (old5 & 0x55u) | (old6 & 0xAAu);
    if (parity(data[7])) {
        const uint8_t mask = data[6];
        for (uint8_t i = 0; i < 6u; i++)
            data[i] ^= mask;
    } else {
        const uint8_t mask = data[5];
        for (uint8_t i = 0; i < 5u; i++)
            data[i] ^= mask;
        data[6] ^= mask;
    }
}

static bool completion(SubGhzMazdaSiemensDecoder *decoder,
                       SubGhzMazdaSiemensSignal *signal)
{
    if (decoder->bit_count < 79u || decoder->bit_count > 105u)
        return false;
    uint8_t data[8];
    memcpy(data, decoder->buffer + 1, 8);
    deobfuscate(data);
    uint8_t checksum = 0;
    for (uint8_t i = 0; i < 7u; i++)
        checksum += data[i];
    if (checksum != data[7])
        return false;
    memset(signal, 0, sizeof(*signal));
    for (uint8_t i = 0; i < 8u; i++)
        signal->data = (signal->data << 8) | data[i];
    signal->serial = signal->data >> 32;
    signal->button = signal->data >> 24;
    signal->counter = signal->data >> 8;
    return true;
}

bool subghz_mazda_siemens_feed(SubGhzMazdaSiemensDecoder *decoder, bool level,
                               uint32_t duration, SubGhzMazdaSiemensSignal *signal)
{
    (void)level;
    switch (decoder->step) {
    case 0:
        if (short_duration(duration)) {
            decoder->previous = duration;
            decoder->preamble_count = 0;
            decoder->step = 2;
        }
        break;
    case 1:
        decoder->previous = duration;
        decoder->step = 2;
        break;
    case 2:
        if (short_duration(decoder->previous) && short_duration(duration)) {
            decoder->preamble_count++;
            decoder->step = 1;
        } else if (short_duration(decoder->previous) && long_duration(duration) &&
                   decoder->preamble_count >= 13u) {
            decoder->bit_count = 1;
            memset(decoder->buffer, 0, sizeof(decoder->buffer));
            collect_bit(decoder, 1);
            decoder->previous_state = 0;
            decoder->step = 3;
        } else {
            decoder->step = 0;
        }
        break;
    case 3:
        decoder->previous = duration;
        decoder->step = 4;
        break;
    case 4:
        if (process_pair(decoder, decoder->previous, duration)) {
            decoder->step = 3;
        } else {
            const bool found = completion(decoder, signal);
            decoder->step = 0;
            return found;
        }
        break;
    default:
        subghz_mazda_siemens_init(decoder);
        break;
    }
    return false;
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
} MazdaWriter;

static void flush_reference(MazdaWriter *writer)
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

static void write_level(MazdaWriter *writer, bool level, uint32_t duration)
{
    if (writer->last_valid && writer->last_level == level) {
        writer->last_duration += duration;
        return;
    }
    flush_reference(writer);
    writer->last_valid = true;
    writer->last_level = level;
    writer->last_duration = duration;
}

static void write_byte(MazdaWriter *writer, uint8_t byte)
{
    for (uint8_t i = 0; i < 8u; i++) {
        const bool bit = ((byte >> (7u - i)) & 1u) != 0u;
        write_level(writer, bit, 250);
        write_level(writer, !bit, 250);
    }
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || params->bit_count != 64u || repetitions == 0u)
        return 0;
    uint32_t serial = params->key_value >> 32;
    uint8_t captured = params->key_value >> 24;
    uint16_t counter = params->key_value >> 8;
    if (params->serial_present)
        serial = params->serial;
    if (params->cnt_present)
        counter = params->cnt;
    counter++;
    const uint8_t button = params->btn == 1u ? 0x10u
        : params->btn == 2u ? 0x20u : params->btn == 4u ? 0x40u : captured;
    uint8_t data[8] = {
        serial >> 24, serial >> 16, serial >> 8, serial,
        button, counter >> 8, counter, 0,
    };
    for (uint8_t i = 0; i < 7u; i++)
        data[7] += data[i];
    obfuscate(data);
    MazdaWriter writer = {.out = out, .capacity = max_pairs};
    for (uint8_t copy = 0; copy < repetitions; copy++) {
        for (uint8_t i = 0; i < 12u; i++)
            write_byte(&writer, 0xFF);
        write_level(&writer, false, 50000);
        write_byte(&writer, 0xFF);
        write_byte(&writer, 0xFF);
        write_byte(&writer, 0xD7);
        for (uint8_t i = 0; i < 8u; i++)
            write_byte(&writer, 0xFFu - data[i]);
        write_byte(&writer, 0x5A);
        write_level(&writer, false, 50000);
    }
    flush_reference(&writer);
    if (writer.failed || writer.high || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_mazda_siemens_required_pairs(const SubGhzKeyParams *params,
                                             uint8_t repetitions)
{
    return encode_internal(params, NULL, 0, repetitions);
}

uint32_t subghz_mazda_siemens_encode(const SubGhzKeyParams *params,
                                     SubGhzRawPair *out, uint32_t max_pairs,
                                     uint8_t repetitions)
{
    if (!out)
        return 0;
    return encode_internal(params, out, max_pairs, repetitions);
}
