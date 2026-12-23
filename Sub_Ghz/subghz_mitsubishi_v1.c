/* See COPYING.txt for license details. */

/* Mitsubishi V1 codec adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_mitsubishi_v1.h"
#include <string.h>

#define MITSUBISHI_V1_BITS 96u
#define MITSUBISHI_V1_PREAMBLE 7u
#define MITSUBISHI_V1_COPIES 4u
#define MITSUBISHI_V1_WAKE_PAIRS 248u
#define MITSUBISHI_V1_PREAMBLE_CELLS 13u

void subghz_mitsubishi_v1_init(SubGhzMitsubishiV1Decoder *decoder)
{
    decoder->count = 0;
    decoder->collecting = false;
    decoder->half = false;
}

static void append_bit(SubGhzMitsubishiV1Decoder *decoder, bool bit)
{
    if (decoder->count == sizeof(decoder->bits)) {
        memmove(decoder->bits, decoder->bits + 1, sizeof(decoder->bits) - 1u);
        decoder->count--;
    }
    decoder->bits[decoder->count++] = bit;
}

static bool frame_at_gap(const SubGhzMitsubishiV1Decoder *decoder,
                         SubGhzMitsubishiV1Signal *signal)
{
    if (decoder->count < MITSUBISHI_V1_BITS + MITSUBISHI_V1_PREAMBLE)
        return false;
    const uint8_t start = decoder->count - MITSUBISHI_V1_BITS;
    const uint8_t lead = decoder->bits[start - MITSUBISHI_V1_PREAMBLE];
    for (uint8_t i = 1; i < MITSUBISHI_V1_PREAMBLE; i++) {
        if (decoder->bits[start - MITSUBISHI_V1_PREAMBLE + i] != lead)
            return false;
    }
    if (decoder->bits[start] != 0u || decoder->bits[start + 1u] != 0u ||
        decoder->bits[start + 2u] != 0u || decoder->bits[start + 3u] != 1u ||
        decoder->bits[start + 95u] != 1u)
        return false;
    uint64_t data = 0;
    uint64_t hop = 0;
    for (uint8_t i = 0; i < 64u; i++)
        data = (data << 1) | decoder->bits[start + i];
    if (((data >> 24) & 0xFFu) != 0xE0u)
        return false;
    for (uint8_t i = 54u; i < 96u; i++)
        hop = (hop << 1) | decoder->bits[start + i];
    signal->data = data;
    signal->hop = hop;
    signal->serial = data >> 32;
    signal->button = (data >> 20) & 0x0Fu;
    signal->counter = (data >> 10) & 0x3FFu;
    return true;
}

bool subghz_mitsubishi_v1_feed(SubGhzMitsubishiV1Decoder *decoder, bool level,
                               uint32_t duration, SubGhzMitsubishiV1Signal *signal)
{
    if (!decoder->collecting) {
        if (duration < 100u || duration > 500u)
            return false;
        decoder->collecting = true;
        decoder->count = 0;
        decoder->half = false;
    }
    if (duration < 100u)
        return false;
    if (duration > 500u) {
        const bool found = frame_at_gap(decoder, signal);
        subghz_mitsubishi_v1_init(decoder);
        return found;
    }
    if (duration > 300u) {
        append_bit(decoder, level);
        decoder->half = false;
    } else if (decoder->half) {
        append_bit(decoder, level);
        decoder->half = false;
    } else {
        decoder->half = true;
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
} MitsubishiV1Writer;

static void flush_level(MitsubishiV1Writer *writer)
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

static void write_level(MitsubishiV1Writer *writer, bool level, uint32_t duration)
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

static bool frame_bit(const SubGhzKeyParams *params, uint8_t bit)
{
    return bit < 64u ? ((params->key_value >> (63u - bit)) & 1u) != 0u
                     : ((params->key2 >> (95u - bit)) & 1u) != 0u;
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs)
{
    if (!params || params->bit_count != MITSUBISHI_V1_BITS)
        return 0;
    MitsubishiV1Writer writer = {.out = out, .capacity = max_pairs};
    for (uint16_t i = 0; i < MITSUBISHI_V1_WAKE_PAIRS; i++) {
        write_level(&writer, true, 200);
        write_level(&writer, false, 200);
    }
    for (uint8_t copy = 0; copy < MITSUBISHI_V1_COPIES; copy++) {
        write_level(&writer, false, 21200);
        for (uint8_t i = 0; i < MITSUBISHI_V1_PREAMBLE_CELLS; i++) {
            write_level(&writer, true, 200);
            write_level(&writer, false, 200);
        }
        write_level(&writer, false, 200);
        write_level(&writer, true, 200);
        for (uint8_t i = 1; i < MITSUBISHI_V1_BITS; i++) {
            const bool bit = frame_bit(params, i);
            write_level(&writer, bit, 200);
            write_level(&writer, !bit, 200);
        }
        write_level(&writer, false, 400);
    }
    flush_level(&writer);
    if (writer.failed || writer.high || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_mitsubishi_v1_required_pairs(const SubGhzKeyParams *params,
                                             uint8_t repetitions)
{
    return repetitions == 1u ? encode_internal(params, NULL, 0) : 0u;
}

uint32_t subghz_mitsubishi_v1_encode(const SubGhzKeyParams *params,
                                     SubGhzRawPair *out, uint32_t max_pairs,
                                     uint8_t repetitions)
{
    if (!out || repetitions != 1u)
        return 0;
    return encode_internal(params, out, max_pairs);
}
