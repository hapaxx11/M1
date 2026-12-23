/* See COPYING.txt for license details. */

/* Opel Rolling codec adapted from KAT (BSD-3-Clause). */

#include "subghz_opel_rolling.h"
#include <string.h>

static const uint8_t flags[16] = {
    0x15, 0x16, 0x19, 0x1A, 0x25, 0x26, 0x29, 0x2A,
    0x23, 0x2D, 0x27, 0x24, 0x3C, 0x1D, 0x1E, 0x35,
};

static uint8_t check(uint64_t value, uint8_t nibbles)
{
    uint8_t result = 0;
    for (int8_t i = nibbles - 1; i >= 0; i--)
        result = (((result << 1) | (result >> 3)) & 0xFu) ^ ((value >> (4 * i)) & 0xFu);
    return result;
}

typedef struct {
    uint8_t button;
    uint32_t serial;
    uint32_t plain;
    uint8_t r;
} OpelFields;

static bool parse(uint64_t frame, OpelFields *fields)
{
    if ((check(frame >> 4, 14) ^ 0xFu) != (frame & 0xFu))
        return false;
    const uint8_t r = (~(frame >> 4)) & 0xFu;
    uint32_t plain = 0;
    for (uint8_t i = 0; i < 6u; i++) {
        const uint8_t nibble = (frame >> (28u - 4u * i)) & 0xFu;
        const uint8_t value = ((flags[r] >> (5u - i)) & 1u) ? nibble ^ 0xFu : nibble;
        plain = (plain << 4) | ((value - r) & 0xFu);
    }
    fields->button = (frame >> 56) & 0xFu;
    fields->serial = (frame >> 32) & 0xFFFFFFu;
    fields->plain = plain;
    fields->r = r;
    return true;
}

static uint64_t build(const OpelFields *fields)
{
    uint64_t frame = ((uint64_t)(fields->button & 0xFu) << 24) |
                     (fields->serial & 0xFFFFFFu);
    for (uint8_t i = 0; i < 6u; i++) {
        const uint8_t value = (((fields->plain >> (20u - 4u * i)) & 0xFu) + fields->r) & 0xFu;
        const uint8_t nibble = ((flags[fields->r] >> (5u - i)) & 1u) ? value ^ 0xFu : value;
        frame = (frame << 4) | nibble;
    }
    frame = (frame << 4) | (~fields->r & 0xFu);
    return (frame << 4) | (check(frame, 14) ^ 0xFu);
}

static void publish(const OpelFields *fields, SubGhzOpelRollingSignal *signal)
{
    memset(signal, 0, sizeof(*signal));
    signal->data = build(fields);
    signal->serial = fields->serial;
    signal->plain = fields->plain;
    signal->counter = fields->plain & 0xFFFu;
    signal->button = fields->button;
    signal->bit_count = 60;
}

uint64_t subghz_opel_rolling_next_key(uint64_t data, uint8_t command, bool *valid)
{
    OpelFields fields;
    *valid = parse(data, &fields);
    if (!*valid)
        return 0;
    if (command == 1u)
        fields.button = 0x0Bu;
    else if (command == 2u)
        fields.button = 0x0Au;
    fields.plain = (fields.plain & 0xFFF000u) | ((fields.plain + 1u) & 0xFFFu);
    fields.r = (fields.r + 1u) & 0xFu;
    return build(&fields);
}

static bool is_units(uint32_t duration, uint8_t units)
{
    const uint32_t expected = (uint32_t)units * 150u;
    const uint32_t diff = duration > expected ? duration - expected : expected - duration;
    return diff <= 60u;
}

void subghz_opel_rolling_init(SubGhzOpelRollingDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static void restart(SubGhzOpelRollingDecoder *decoder, bool level, uint32_t duration)
{
    decoder->step = 0;
    decoder->lead = level && is_units(duration, 2) ? 1u : 0u;
}

static bool held(SubGhzOpelRollingDecoder *decoder, SubGhzOpelRollingSignal *signal)
{
    if (decoder->step != 2u || decoder->count != 32u || (decoder->frame >> 28) != 9u ||
        check(decoder->frame >> 4, 7) != (decoder->frame & 0xFu))
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = decoder->frame;
    signal->serial = (decoder->frame >> 4) & 0xFFFFFFu;
    signal->button = 9;
    signal->bit_count = 32;
    return true;
}

bool subghz_opel_rolling_flush(SubGhzOpelRollingDecoder *decoder,
                               SubGhzOpelRollingSignal *signal)
{
    const bool found = held(decoder, signal);
    decoder->step = 0;
    decoder->lead = 0;
    return found;
}

bool subghz_opel_rolling_feed(SubGhzOpelRollingDecoder *decoder, bool level,
                              uint32_t duration, SubGhzOpelRollingSignal *signal)
{
    switch (decoder->step) {
    case 0:
        if (level && is_units(duration, 2)) {
            if (decoder->lead != UINT8_MAX)
                decoder->lead++;
        } else if (!level && is_units(duration, 2) && decoder->lead > 0u) {
        } else if (!level && decoder->lead >= 2u && is_units(duration, 4)) {
            decoder->step = 1;
        } else {
            restart(decoder, level, duration);
        }
        break;
    case 1:
        if (level && is_units(duration, 4)) {
            decoder->step = 2;
            decoder->frame = 0;
            decoder->count = 0;
        } else {
            restart(decoder, level, duration);
        }
        break;
    case 2:
        if (!level && (is_units(duration, 2) || is_units(duration, 3))) {
            decoder->long_half = is_units(duration, 3);
            decoder->step = 3;
        } else {
            const bool found = held(decoder, signal);
            restart(decoder, level, duration);
            return found;
        }
        break;
    default:
        if (!level || !is_units(duration, decoder->long_half ? 3u : 2u)) {
            restart(decoder, level, duration);
            return false;
        }
        decoder->frame = (decoder->frame << 1) | decoder->long_half;
        decoder->count++;
        decoder->step = 2;
        if (decoder->count == 60u) {
            OpelFields fields;
            decoder->step = 0;
            decoder->lead = 0;
            if (parse(decoder->frame, &fields)) {
                publish(&fields, signal);
                return true;
            }
        }
        break;
    }
    return false;
}

uint32_t subghz_opel_rolling_required_pairs(const SubGhzKeyParams *params,
                                            uint8_t repetitions)
{
    bool valid = false;
    if (params && params->bit_count == 60u && repetitions == 1u)
        (void)subghz_opel_rolling_next_key(params->key_value, params->btn, &valid);
    return valid ? 251u : 0u;
}

uint32_t subghz_opel_rolling_encode(const SubGhzKeyParams *params,
                                    SubGhzRawPair *out, uint32_t max_pairs,
                                    uint8_t repetitions)
{
    if (!out || subghz_opel_rolling_required_pairs(params, repetitions) == 0u ||
        max_pairs < 251u)
        return 0;
    bool valid;
    const uint64_t frame = subghz_opel_rolling_next_key(params->key_value, params->btn, &valid);
    uint32_t index = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        const uint8_t lead = copy == 0u ? 57u : 4u;
        for (uint8_t i = 0; i < lead; i++) {
            out[index].high_us = 300;
            out[index++].low_us = 300;
        }
        out[index].high_us = 300;
        out[index++].low_us = 600;
        uint32_t pending_high = 600;
        for (int8_t i = 59; i >= 0; i--) {
            const uint32_t half = ((frame >> i) & 1u) ? 450u : 300u;
            out[index].high_us = pending_high;
            out[index++].low_us = half;
            pending_high = half;
        }
        out[index].high_us = pending_high;
        out[index++].low_us = copy == 2u ? 10000u : 1200u;
    }
    return index;
}
