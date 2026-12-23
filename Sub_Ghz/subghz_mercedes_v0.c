/* See COPYING.txt for license details. */

/* Mercedes V0 codec adapted from KAT (BSD-3-Clause). */

#include "subghz_mercedes_v0.h"
#include <string.h>

static void reset_state(SubGhzMercedesDecoder *decoder)
{
    decoder->high = 0;
    decoder->low = 0;
    decoder->preamble_edges = 0;
    decoder->bit_count = 0;
    decoder->pair_chip = -1;
    decoder->active = false;
    decoder->sync_pending = false;
    decoder->invert = false;
    decoder->have_level = false;
}

void subghz_mercedes_init(SubGhzMercedesDecoder *decoder)
{
    reset_state(decoder);
    decoder->last_level = false;
}

static uint8_t chips(uint32_t duration)
{
    if (duration > 350u && duration < 650u)
        return 1;
    if (duration > 850u && duration < 1150u)
        return 2;
    return 0;
}

static bool command_valid(uint64_t high)
{
    const uint8_t command = high >> 60;
    return command == 0xCu || command == 8u || command == 0u ||
           command == 0xAu || command == 4u;
}

static bool publish(uint64_t high, uint64_t low, SubGhzMercedesSignal *signal)
{
    const uint64_t tail = high & 0x0FFFFFFFFFFFFFFFULL;
    const uint64_t last = low & 0xFFFFFFFFFFFF0000ULL;
    if (!command_valid(high) ||
        ((tail == 0u && last == 0u) ||
         (tail == 0x0FFFFFFFFFFFFFFFULL && last == 0xFFFFFFFFFFFF0000ULL)))
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = high;
    signal->key2 = low >> 16;
    signal->button = high >> 60;
    return true;
}

static bool store_bit(SubGhzMercedesDecoder *decoder, bool bit)
{
    if (bit) {
        if (decoder->bit_count < 64u)
            decoder->high |= 1ULL << (63u - decoder->bit_count);
        else
            decoder->low |= 1ULL << (127u - decoder->bit_count);
    }
    return ++decoder->bit_count == 112u;
}

static bool final_bit_at_gap(SubGhzMercedesDecoder *decoder, bool level,
                             uint32_t duration, SubGhzMercedesSignal *signal)
{
    if (!decoder->active || decoder->sync_pending || decoder->bit_count != 111u ||
        duration < 1150u || decoder->pair_chip < 0)
        return false;
    const bool first = decoder->pair_chip != 0;
    if (first == level)
        return false;
    const bool bit = !first && level;
    return store_bit(decoder, bit ^ decoder->invert) &&
           publish(decoder->high, decoder->low, signal);
}

bool subghz_mercedes_feed(SubGhzMercedesDecoder *decoder, bool level,
                          uint32_t duration, SubGhzMercedesSignal *signal)
{
    const uint8_t count = chips(duration);
    if (count == 0u) {
        const bool found = final_bit_at_gap(decoder, level, duration, signal);
        reset_state(decoder);
        return found;
    }
    if (decoder->have_level && decoder->last_level == level)
        reset_state(decoder);
    decoder->last_level = level;
    decoder->have_level = true;
    if (!decoder->active) {
        if (count == 1u) {
            if (decoder->preamble_edges <= 113u)
                decoder->preamble_edges++;
        } else if (decoder->preamble_edges >= 108u &&
                   decoder->preamble_edges <= 113u) {
            decoder->active = true;
            decoder->sync_pending = true;
            decoder->pair_chip = level;
        } else {
            reset_state(decoder);
        }
        return false;
    }
    for (uint8_t i = 0; i < count; i++) {
        if (decoder->pair_chip < 0) {
            decoder->pair_chip = level;
            continue;
        }
        const bool first = decoder->pair_chip != 0;
        decoder->pair_chip = -1;
        if (first == level) {
            reset_state(decoder);
            return false;
        }
        const bool bit = !first && level;
        if (decoder->sync_pending) {
            decoder->invert = !bit;
            decoder->sync_pending = false;
            continue;
        }
        if (store_bit(decoder, bit ^ decoder->invert)) {
            const bool found = publish(decoder->high, decoder->low, signal);
            reset_state(decoder);
            return found;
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
} MercedesWriter;

static void flush_reference(MercedesWriter *writer)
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

static void write_level(MercedesWriter *writer, bool level, uint32_t duration)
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

static void write_burst(MercedesWriter *writer, uint64_t high, uint64_t low)
{
    write_level(writer, false, 3700);
    for (uint8_t i = 0; i < 55u; i++) {
        write_level(writer, true, 500);
        write_level(writer, false, 500);
    }
    write_level(writer, false, 500);
    write_level(writer, true, 500);
    for (uint8_t i = 0; i < 112u; i++) {
        const bool bit = i < 64u ? ((high >> (63u - i)) & 1u) != 0u
                                 : ((low >> (127u - i)) & 1u) != 0u;
        write_level(writer, !bit, 500);
        write_level(writer, bit, 500);
    }
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs)
{
    if (!params || params->bit_count != 112u || !command_valid(params->key_value))
        return 0;
    const uint8_t captured = params->key_value >> 60;
    uint8_t command = captured;
    bool selected = true;
    switch (params->btn) {
    case 1: command = 0x0C; break;
    case 2: command = 0x08; break;
    case 4: command = 0x0A; break;
    default: selected = false; break;
    }
    const uint64_t tail = params->key_value & 0x0FFFFFFFFFFFFFFFULL;
    const uint64_t low = params->key2 << 16;
    MercedesWriter writer = {.out = out, .capacity = max_pairs};
    write_burst(&writer, tail | ((uint64_t)command << 60), low);
    if (selected && command == 0x08u) {
        write_level(&writer, false, 300000);
        write_burst(&writer, tail, low);
    }
    write_level(&writer, false, 2000);
    flush_reference(&writer);
    if (writer.failed || writer.high || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_mercedes_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    return repetitions == 1u ? encode_internal(params, NULL, 0) : 0u;
}

uint32_t subghz_mercedes_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!out || repetitions != 1u)
        return 0;
    return encode_internal(params, out, max_pairs);
}
