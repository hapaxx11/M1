/* See COPYING.txt for license details. */

/* BMW 128-bit codec adapted from KAT (BSD-3-Clause). */

#include "subghz_bmw.h"
#include <string.h>

#define BMW_SYNC 0x599Eu
#define BMW_SYNC_INV 0xA661u
#define BMW_FIXED 0x89u

void subghz_bmw_init(SubGhzBmwDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->pair_chip = -1;
}

static uint8_t chips(uint32_t duration)
{
    if (duration >= 40u && duration <= 90u)
        return 1;
    if (duration >= 100u && duration <= 160u)
        return 2;
    return 0;
}

static void add_bit(SubGhzBmwDecoder *decoder, bool bit)
{
    decoder->bit_count++;
    if (decoder->bit_count > 64u)
        decoder->high = (decoder->high << 1) | (decoder->low >> 63);
    decoder->low = (decoder->low << 1) | bit;
}

static bool valid_high(uint64_t high)
{
    const uint8_t button = high >> 8;
    return (high >> 48) == BMW_SYNC && (button & 0xE7u) == 1u &&
           ((button >> 3) & 3u) != 0u && (high & 0xFFu) == BMW_FIXED;
}

static bool publish(uint64_t high, uint64_t low, SubGhzBmwSignal *signal)
{
    if (!valid_high(high))
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = high;
    signal->key2 = low;
    signal->serial = high >> 16;
    signal->button = ((high >> 8) >> 3) & 3u;
    signal->counter = ((((low >> 48) & 0xFFFFu) << 1) | ((low >> 47) & 1u)) &
                      0x1FFFFu;
    return true;
}

static bool try_frame(SubGhzBmwDecoder *decoder, SubGhzBmwSignal *signal)
{
    if (decoder->bit_count != 128u)
        return false;
    const bool found = publish(decoder->high, decoder->low, signal);
    subghz_bmw_init(decoder);
    return found;
}

static void seed_sync(SubGhzBmwDecoder *decoder)
{
    decoder->low = 0;
    decoder->high = 0;
    decoder->bit_count = 0;
    for (uint8_t i = 0; i < 16u; i++)
        add_bit(decoder, ((BMW_SYNC >> (15u - i)) & 1u) != 0u);
}

static bool logical_bit(SubGhzBmwDecoder *decoder, bool bit,
                        SubGhzBmwSignal *signal)
{
    if (decoder->step == 5u) {
        decoder->sync = (decoder->sync << 1) | bit;
        decoder->header_bits++;
        if (decoder->sync == BMW_SYNC || decoder->sync == BMW_SYNC_INV) {
            decoder->invert = decoder->sync == BMW_SYNC_INV;
            seed_sync(decoder);
            decoder->step = 6;
        } else if (decoder->header_bits >= 40u) {
            subghz_bmw_init(decoder);
        }
        return false;
    }
    if (decoder->step == 6u) {
        add_bit(decoder, decoder->invert ? !bit : bit);
        return try_frame(decoder, signal);
    }
    subghz_bmw_init(decoder);
    return false;
}

static bool add_chip(SubGhzBmwDecoder *decoder, bool chip,
                     SubGhzBmwSignal *signal)
{
    if (decoder->pair_chip < 0) {
        decoder->pair_chip = chip;
        return false;
    }
    const bool first = decoder->pair_chip != 0;
    decoder->pair_chip = -1;
    if (first == chip) {
        subghz_bmw_init(decoder);
        return false;
    }
    return logical_bit(decoder, !first, signal);
}

static bool finish_gap(SubGhzBmwDecoder *decoder, bool level,
                       SubGhzBmwSignal *signal)
{
    bool found = false;
    if (decoder->step == 5u || decoder->step == 6u) {
        if (decoder->pair_chip >= 0 && decoder->pair_chip != level) {
            const bool first = decoder->pair_chip != 0;
            decoder->pair_chip = -1;
            found = logical_bit(decoder, !first, signal);
        }
        if (!found)
            found = try_frame(decoder, signal);
    }
    subghz_bmw_init(decoder);
    return found;
}

bool subghz_bmw_feed(SubGhzBmwDecoder *decoder, bool level, uint32_t duration,
                     SubGhzBmwSignal *signal)
{
    if (duration >= 400u)
        return finish_gap(decoder, level, signal);
    const uint8_t count = chips(duration);
    if (count == 0u) {
        subghz_bmw_init(decoder);
        return false;
    }
    switch (decoder->step) {
    case 0:
        if (level && count == 2u)
            decoder->step = 1;
        else if (level && count == 1u)
            decoder->step = 3;
        else if (!level && count == 1u)
            decoder->step = 4;
        break;
    case 1:
        if (!level)
            decoder->step = 2;
        else if (count == 1u)
            decoder->step = 3;
        else
            subghz_bmw_init(decoder);
        break;
    case 2:
        if (level && count == 1u)
            decoder->step = 3;
        else if (level && count == 2u)
            decoder->step = 1;
        break;
    case 3:
        if (!level && count == 1u) {
            decoder->preamble_count++;
            if (decoder->preamble_count > 280u)
                subghz_bmw_init(decoder);
            else
                decoder->step = 4;
        } else if (!level && count == 2u && decoder->preamble_count >= 32u) {
            decoder->step = 5;
            decoder->header_bits = 0;
            decoder->sync = 0;
            decoder->invert = false;
            decoder->bit_count = 0;
            decoder->pair_chip = false;
        } else {
            subghz_bmw_init(decoder);
        }
        break;
    case 4:
        if (level && count == 1u)
            decoder->step = 3;
        else if (level && count == 2u && decoder->preamble_count >= 32u) {
            decoder->step = 5;
            decoder->header_bits = 0;
            decoder->sync = 0;
            decoder->invert = false;
            decoder->bit_count = 0;
            decoder->pair_chip = true;
        } else {
            subghz_bmw_init(decoder);
        }
        break;
    case 5:
    case 6:
        for (uint8_t i = 0; i < count; i++) {
            if (decoder->step != 5u && decoder->step != 6u)
                break;
            if (add_chip(decoder, level, signal))
                return true;
        }
        break;
    default:
        subghz_bmw_init(decoder);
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
} BmwWriter;

static void writer_reference(BmwWriter *writer)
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

static void writer_level(BmwWriter *writer, bool level, uint32_t duration)
{
    if (writer->last_valid && writer->last_level == level) {
        writer->last_duration += duration;
        return;
    }
    writer_reference(writer);
    writer->last_valid = true;
    writer->last_level = level;
    writer->last_duration = duration;
}

static void writer_bit(BmwWriter *writer, bool bit)
{
    writer_level(writer, !bit, 62);
    writer_level(writer, bit, 62);
}

static void rebuild_payload(SubGhzBmwSignal *signal, uint8_t button,
                            uint64_t *high, uint64_t *low)
{
    const uint8_t button_byte = 1u | ((button & 3u) << 3);
    *high = ((uint64_t)BMW_SYNC << 48) | ((uint64_t)signal->serial << 16) |
            ((uint64_t)button_byte << 8) | BMW_FIXED;
    *low = ((uint64_t)(signal->counter >> 1) << 48) |
           ((uint64_t)(signal->counter & 1u) << 47) |
           (signal->key2 & 0x7FFFFFFFFFFFULL);
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs)
{
    if (!params || params->bit_count != 128u)
        return 0;
    SubGhzBmwSignal signal = {.data = params->key_value, .key2 = params->key2};
    if ((signal.data >> 48) == BMW_SYNC_INV) {
        signal.data = ~signal.data;
        signal.key2 = ~signal.key2;
    }
    if (!publish(signal.data, signal.key2, &signal))
        return 0;
    const uint8_t button = params->btn == 1u ? 2u
        : params->btn == 2u ? 1u : params->btn == 4u ? 3u : signal.button;
    uint64_t high;
    uint64_t low;
    rebuild_payload(&signal, button, &high, &low);
    BmwWriter writer = {.out = out, .capacity = max_pairs};
    for (uint8_t copy = 0; copy < 3u; copy++) {
        for (uint8_t i = 0; i < 212u; i++)
            writer_bit(&writer, true);
        for (uint8_t i = 0; i < 64u; i++)
            writer_bit(&writer, ((high >> (63u - i)) & 1u) != 0u);
        for (uint8_t i = 0; i < 64u; i++)
            writer_bit(&writer, ((low >> (63u - i)) & 1u) != 0u);
        writer_level(&writer, false, 200000);
    }
    writer_reference(&writer);
    if (writer.failed || writer.high || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_bmw_required_pairs(const SubGhzKeyParams *params,
                                   uint8_t repetitions)
{
    return repetitions == 1u ? encode_internal(params, NULL, 0) : 0u;
}

uint32_t subghz_bmw_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                           uint32_t max_pairs, uint8_t repetitions)
{
    if (!out || repetitions != 1u)
        return 0;
    return encode_internal(params, out, max_pairs);
}
