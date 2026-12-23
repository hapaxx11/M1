/* See COPYING.txt for license details. */

/* Tesla Charge codec adapted from KAT (BSD-3-Clause). */

#include "subghz_tesla_charge.h"
#include <string.h>

#define TESLA_CODE 0x00036B5564C725E6ULL

void subghz_tesla_init(SubGhzTeslaDecoder *decoder)
{
    decoder->data = 0;
    decoder->count = 0;
    decoder->state = 1;
}

static bool manchester(SubGhzTeslaDecoder *decoder, uint8_t event, bool *bit)
{
    static const uint8_t table[4] = {0x01, 0x91, 0x9B, 0xFB};
    const uint8_t next = (table[decoder->state] >> event) & 3u;
    if (next == decoder->state) {
        decoder->state = 1;
        return false;
    }
    decoder->state = next;
    if (next == 1u || next == 2u) {
        *bit = next == 1u;
        return true;
    }
    return false;
}

bool subghz_tesla_feed(SubGhzTeslaDecoder *decoder, bool level,
                       uint32_t duration)
{
    uint8_t event = 0xFF;
    const uint32_t short_diff = duration > 400u ? duration - 400u : 400u - duration;
    const uint32_t long_diff = duration > 800u ? duration - 800u : 800u - duration;
    if (duration < 1000u && short_diff < 140u)
        event = level ? 2u : 0u;
    else if (duration < 1000u && long_diff < 140u)
        event = level ? 6u : 4u;
    if (event == 0xFFu) {
        const bool found = decoder->count == 50u && decoder->data == TESLA_CODE;
        subghz_tesla_init(decoder);
        return found;
    }
    bool bit;
    if (manchester(decoder, event, &bit)) {
        decoder->data = (decoder->data << 1) | bit;
        decoder->count++;
        if (decoder->count > 64u) {
            decoder->data = 0;
            decoder->count = 0;
        }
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
} TeslaWriter;

static void flush_reference(TeslaWriter *writer)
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

static void write_level(TeslaWriter *writer, bool level, uint32_t duration)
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

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs)
{
    if (!params || params->bit_count != 50u)
        return 0;
    const uint32_t te = params->te ? params->te : 400u;
    TeslaWriter writer = {.out = out, .capacity = max_pairs};
    for (uint8_t copy = 0; copy < 5u; copy++) {
        for (uint8_t i = 0; i < 12u; i++) {
            write_level(&writer, true, te);
            write_level(&writer, false, te);
        }
        write_level(&writer, true, te);
        write_level(&writer, false, 3u * te);
        bool previous_second = false;
        for (uint8_t i = 0; i < 50u; i++) {
            const bool second = ((params->key_value >> (49u - i)) & 1u) == 0u;
            write_level(&writer, !previous_second, te);
            write_level(&writer, second, te);
            previous_second = second;
        }
        write_level(&writer, false, 3u * te);
    }
    flush_reference(&writer);
    if (writer.failed || writer.high || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_tesla_required_pairs(const SubGhzKeyParams *params,
                                     uint8_t repetitions)
{
    return repetitions == 1u ? encode_internal(params, NULL, 0) : 0u;
}

uint32_t subghz_tesla_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                             uint32_t max_pairs, uint8_t repetitions)
{
    if (!out || repetitions != 1u)
        return 0;
    return encode_internal(params, out, max_pairs);
}
