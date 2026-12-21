/* See COPYING.txt for license details. */

/* Mercedes V1 codec adapted from KAT (BSD-3-Clause). */

#include "subghz_mercedes_v1.h"
#include <string.h>

void subghz_mercedes_v1_init(SubGhzMercedesV1Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->pair_chip = -1;
}

static bool frame_bit(uint64_t high, uint64_t low, uint8_t index)
{
    return index < 64u ? ((high >> (63u - index)) & 1u) != 0u
                       : ((low >> (127u - index)) & 1u) != 0u;
}

static void set_frame_bit(uint64_t *high, uint64_t *low, uint8_t index, bool bit)
{
    uint64_t *word = index < 64u ? high : low;
    const uint8_t shift = index < 64u ? 63u - index : 127u - index;
    if (bit)
        *word |= 1ULL << shift;
    else
        *word &= ~(1ULL << shift);
}

static uint8_t chips(uint32_t duration)
{
    if (duration >= 25u && duration <= 79u)
        return 1;
    if (duration >= 80u && duration <= 140u)
        return 2;
    return 0;
}

static bool fields_valid(uint64_t high, uint64_t low)
{
    const bool button = frame_bit(high, low, 1);
    const bool state = frame_bit(high, low, 2);
    return frame_bit(high, low, 0) &&
           frame_bit(high, low, 3) == (button == state) &&
           frame_bit(high, low, 121);
}

static uint16_t constant_run(uint64_t high, uint64_t low, bool leading)
{
    const bool first = frame_bit(high, low, leading ? 0u : 121u);
    uint16_t run = 0;
    while (run < 122u) {
        const uint8_t index = leading ? run : 121u - run;
        if (frame_bit(high, low, index) != first)
            break;
        run++;
    }
    return run;
}

static uint32_t serial_of(uint64_t high, uint64_t low)
{
    uint32_t serial = 0;
    for (uint8_t i = 16; i < 48u; i++)
        serial = (serial << 1) | frame_bit(high, low, i);
    return serial;
}

static uint16_t counter_of(uint64_t high, uint64_t low)
{
    uint16_t counter = frame_bit(high, low, 48) ? 0x200u : 0u;
    if (frame_bit(high, low, 49))
        counter |= 0x100u;
    for (uint8_t i = 0; i < 8u; i++) {
        if (frame_bit(high, low, 57u + i))
            counter |= 1u << i;
    }
    return counter;
}

static bool publish(uint64_t high, uint64_t low, SubGhzMercedesV1Signal *signal)
{
    if (!frame_bit(high, low, 0)) {
        high = ~high;
        low ^= 0xFFFFFFFFFFFFFFC0ULL;
    }
    if (!fields_valid(high, low))
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = high;
    signal->key2 = low >> 6;
    signal->serial = serial_of(high, low);
    signal->counter = counter_of(high, low);
    signal->button = frame_bit(high, low, 1);
    return true;
}

static bool try_frame(SubGhzMercedesV1Decoder *decoder,
                      SubGhzMercedesV1Signal *signal)
{
    uint64_t high = decoder->high;
    uint64_t low = decoder->low;
    if (!publish(high, low, signal) ||
        constant_run(decoder->high, decoder->low, true) >= 32u ||
        constant_run(decoder->high, decoder->low, false) >= 32u)
        return false;
    return true;
}

static bool add_logical(SubGhzMercedesV1Decoder *decoder, bool bit,
                        SubGhzMercedesV1Signal *signal)
{
    set_frame_bit(&decoder->high, &decoder->low, decoder->bit_count, bit);
    decoder->bit_count++;
    return decoder->bit_count == 122u && try_frame(decoder, signal);
}

static bool add_chip(SubGhzMercedesV1Decoder *decoder, bool chip,
                     SubGhzMercedesV1Signal *signal)
{
    if (decoder->pair_chip < 0) {
        decoder->pair_chip = chip;
        return false;
    }
    const bool first = decoder->pair_chip != 0;
    decoder->pair_chip = -1;
    if (first == chip) {
        subghz_mercedes_v1_init(decoder);
        return false;
    }
    return add_logical(decoder, first, signal);
}

bool subghz_mercedes_v1_feed(SubGhzMercedesV1Decoder *decoder, bool level,
                             uint32_t duration, SubGhzMercedesV1Signal *signal)
{
    if (decoder->step == 4u) {
        if (duration >= 280u || chips(duration) == 0u) {
            if (decoder->pending_valid)
                *signal = decoder->pending;
            const bool found = decoder->pending_valid;
            subghz_mercedes_v1_init(decoder);
            return found;
        }
        subghz_mercedes_v1_init(decoder);
    }
    if (duration >= 280u) {
        subghz_mercedes_v1_init(decoder);
        return false;
    }
    const uint8_t count = chips(duration);
    if (count == 0u) {
        subghz_mercedes_v1_init(decoder);
        return false;
    }
    switch (decoder->step) {
    case 0:
        if (count == 1u)
            decoder->step = level ? 1u : 2u;
        break;
    case 1:
        if (!level && count == 1u) {
            decoder->preamble_count++;
            decoder->step = 2;
        } else if (!level && count == 2u && decoder->preamble_count >= 32u) {
            decoder->step = 3;
            decoder->high = 0;
            decoder->low = 0;
            decoder->bit_count = 0;
            decoder->pair_chip = false;
        } else {
            subghz_mercedes_v1_init(decoder);
        }
        break;
    case 2:
        if (level && count == 1u)
            decoder->step = 1;
        else if (level && count == 2u && decoder->preamble_count >= 32u) {
            decoder->step = 3;
            decoder->high = 0;
            decoder->low = 0;
            decoder->bit_count = 0;
            decoder->pair_chip = true;
        } else {
            subghz_mercedes_v1_init(decoder);
        }
        break;
    case 3:
        for (uint8_t i = 0; i < count; i++) {
            if (decoder->step != 3u)
                break;
            if (add_chip(decoder, level, signal)) {
                if (i + 1u < count) {
                    subghz_mercedes_v1_init(decoder);
                } else {
                    decoder->pending = *signal;
                    decoder->pending_valid = true;
                    decoder->step = 4;
                }
                break;
            }
        }
        break;
    default:
        subghz_mercedes_v1_init(decoder);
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
} MercedesV1Writer;

static void flush_reference(MercedesV1Writer *writer)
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

static void write_level(MercedesV1Writer *writer, bool level, uint32_t duration)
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

static void write_bit(MercedesV1Writer *writer, bool bit)
{
    write_level(writer, bit, 50);
    write_level(writer, !bit, 50);
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs)
{
    if (!params || params->bit_count != 122u)
        return 0;
    uint64_t high = params->key_value;
    uint64_t low = params->key2 << 6;
    if (!fields_valid(high, low))
        return 0;
    const bool old_button = frame_bit(high, low, 1);
    const bool button = params->btn == 1u ? false
        : params->btn == 2u ? true : old_button;
    if (button != old_button) {
        const bool state = frame_bit(high, low, 2);
        set_frame_bit(&high, &low, 1, button);
        set_frame_bit(&high, &low, 3, !(button ^ state));
    }
    MercedesV1Writer writer = {.out = out, .capacity = max_pairs};
    for (uint8_t copy = 0; copy < 4u; copy++) {
        for (uint16_t i = 0; i < 561u; i++)
            write_bit(&writer, true);
        for (uint8_t i = 0; i < 122u; i++)
            write_bit(&writer, !frame_bit(high, low, i));
        write_level(&writer, false, 50000);
    }
    flush_reference(&writer);
    if (writer.failed || writer.high || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_mercedes_v1_required_pairs(const SubGhzKeyParams *params,
                                           uint8_t repetitions)
{
    return repetitions == 1u ? encode_internal(params, NULL, 0) : 0u;
}

uint32_t subghz_mercedes_v1_encode(const SubGhzKeyParams *params,
                                   SubGhzRawPair *out, uint32_t max_pairs,
                                   uint8_t repetitions)
{
    if (!out || repetitions != 1u)
        return 0;
    return encode_internal(params, out, max_pairs);
}
