/* See COPYING.txt for license details. */

/* Datsun Lada codec adapted from KAT/doctor-firmware (BSD-3-Clause/GPL-3.0). */

#include "subghz_datsun_lada.h"
#include <string.h>

typedef uint8_t DatsunFrame[11];

static uint8_t bit(uint8_t value, uint8_t index)
{
    return (value >> index) & 1u;
}

static uint8_t mask(uint8_t value)
{
    return 1u << (value & 7u);
}

static uint8_t predicate(const DatsunFrame r)
{
    uint8_t acc = bit(r[10], 5) | (bit(r[10], 4) << 1) | (bit(r[10], 2) << 2);
    uint8_t flag = mask(acc) & (bit(r[10], 1) ? 0x2Cu : 0x79u) ? 1u : 0u;
    acc = bit(r[9], 7) | (bit(r[9], 3) << 1) | (bit(r[9], 1) << 2);
    if (mask(acc) & (bit(r[9], 0) ? 0x66u : 0x71u))
        flag |= 2u;
    acc = bit(r[8], 6) | (bit(r[8], 2) << 1) | (bit(r[8], 0) << 2);
    if (mask(acc) & (bit(r[7], 5) ? 0x66u : 0x71u))
        flag |= 4u;
    acc = bit(r[7], 3) | (bit(r[7], 2) << 1) | (bit(r[7], 0) << 2);
    if (mask(acc) & (bit(r[6], 6) ? 0x66u : 0x71u))
        flag |= 8u;
    acc = bit(r[6], 5) | (bit(r[5], 4) << 1) | (bit(r[5], 3) << 2);
    const uint8_t slot = mask(acc) & (bit(r[5], 1) ? 0x2Cu : 0x79u)
        ? (bit(flag, 3) ? 0x79u : 0x07u) : (bit(flag, 3) ? 0x28u : 0x7Bu);
    return mask(flag) & slot ? 1u : 0u;
}

static uint8_t loop_carry(const DatsunFrame r)
{
    uint8_t mixed = (r[10] & 0xB3u) ^ (r[9] & 0x80u) ^ (r[8] & 0x83u) ^
                    (r[7] & 0x22u) ^ (r[5] & 0x73u);
    uint8_t carry = mask(mixed) & (bit(mixed, 3) ? 0x69u : 0x96u) ? 1u : 0u;
    mixed >>= 4;
    if (mask(mixed) & (bit(mixed, 3) ? 0x69u : 0x96u))
        carry ^= 1u;
    return carry;
}

static uint32_t read32(const DatsunFrame r, uint8_t offset)
{
    return (uint32_t)r[offset] | ((uint32_t)r[offset + 1u] << 8) |
           ((uint32_t)r[offset + 2u] << 16) | ((uint32_t)r[offset + 3u] << 24);
}

static void write32(DatsunFrame r, uint8_t offset, uint32_t word)
{
    for (uint8_t i = 0; i < 4u; i++)
        r[offset + i] = word >> (8u * i);
}

static void shift_left(DatsunFrame r, uint8_t first, uint8_t last, uint8_t carry)
{
    for (uint8_t i = first; i <= last; i++) {
        const uint8_t next = r[i] >> 7;
        r[i] = (r[i] << 1) | (carry & 1u);
        carry = next;
    }
}

static void shift_right(DatsunFrame r)
{
    for (uint8_t n = 0; n < 2u; n++) {
        uint8_t carry = 0;
        for (int8_t i = 6; i >= 1; i--) {
            const uint8_t next = r[i] & 1u;
            r[i] = (r[i] >> 1) | (carry << 7);
            carry = next;
        }
    }
}

static void rounds(DatsunFrame r, uint32_t *stack, uint32_t *state)
{
    for (uint8_t i = 0; i < 32u; i++) {
        const uint8_t hit = predicate(r) ^ (*stack >> 31) ^ (*state >> 31);
        shift_left(r, 5, 10, hit);
        *stack <<= 1;
        *state = (*state << 1) | (*state >> 31);
    }
    for (uint8_t i = 0; i < 32u; i++) {
        *stack = (*stack << 1) | predicate(r);
        shift_left(r, 5, 10, loop_carry(r));
    }
}

static void restore(DatsunFrame r, uint32_t stack, uint32_t state, uint8_t saved)
{
    write32(r, 1, stack);
    r[5] = state;
    r[6] = saved;
    shift_left(r, 1, 6, 0);
    shift_left(r, 1, 6, 0);
}

static bool checksum(const DatsunFrame frame)
{
    uint8_t value = 0;
    for (uint8_t i = 0; i < 10u; i++)
        value ^= frame[i];
    return value == frame[10];
}

static bool learn(const DatsunFrame frame, uint32_t *state_out)
{
    DatsunFrame r;
    memcpy(r, frame, sizeof(r));
    shift_right(r);
    uint32_t state = (uint32_t)r[5] | ((uint32_t)(r[6] & 3u) << 8) |
                     ((uint32_t)((r[6] << 2) & 0xF0u) << 24);
    uint32_t stack = read32(r, 7);
    r[6] = 0x46;
    r[5] = 6;
    rounds(r, &stack, &state);
    *state_out = state;
    return stack == read32(r, 1);
}

static uint16_t counter_of(uint32_t state)
{
    return (state & 0xFFu) | ((state >> 2) & 0x3F00u);
}

static void frame_from_words(uint64_t data, uint32_t tail, DatsunFrame raw)
{
    for (uint8_t i = 0; i < 8u; i++)
        raw[10u - i] = data >> (56u - 8u * i);
    raw[2] = tail >> 16;
    raw[1] = tail >> 8;
    raw[0] = tail;
}

bool subghz_datsun_lada_read_frame(uint64_t data, uint32_t tail,
                                   SubGhzDatsunLadaSignal *signal)
{
    DatsunFrame raw;
    frame_from_words(data, tail, raw);
    if (!checksum(raw))
        return false;
    uint32_t state;
    const bool verified = learn(raw, &state);
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->key2 = tail & 0xFFFFFFu;
    signal->serial = ((uint32_t)raw[10] << 24) | ((uint32_t)raw[9] << 16) |
                     ((uint32_t)raw[8] << 8) | raw[7];
    signal->button = raw[6] & 0xF0u;
    signal->counter = verified ? counter_of(state) : 0u;
    signal->verified = verified;
    return true;
}

uint16_t subghz_datsun_lada_saved_counter(uint64_t data, uint32_t tail)
{
    DatsunFrame raw;
    uint32_t state;
    frame_from_words(data, tail, raw);
    (void)learn(raw, &state);
    return counter_of(state);
}

static uint8_t build(const DatsunFrame learned, uint32_t learned_state,
                     uint16_t counter, uint8_t selector, DatsunFrame air)
{
    static const uint8_t codes[8] = {0x40, 0x80, 0x20, 0x20, 0x72, 0x6A, 0x5A, 0x32};
    memset(air, 0, 11);
    memcpy(air + 7, learned + 7, 4);
    const uint8_t code = codes[selector & 7u];
    const uint8_t button = (learned[6] & 0x0Fu) | code;
    air[6] = button;
    uint32_t state = (learned_state & 0x00FF0000u) | (counter & 0xFFu) |
        ((uint32_t)(((counter >> 6) & 0xFCu) | ((learned[6] >> 2) & 3u)) << 8) |
        ((uint32_t)(((learned_state >> 24) & 0x0Fu) | code) << 24);
    shift_right(air);
    const uint8_t saved = air[6];
    uint32_t stack = read32(air, 7);
    air[6] = 0x46;
    air[5] = 6;
    rounds(air, &stack, &state);
    restore(air, stack, state, saved);
    if (stack == read32(air, 1))
        restore(air, stack, state, saved);
    memcpy(air + 7, learned + 7, 4);
    air[6] = button;
    air[1] = (air[1] & 0xFEu) | 2u;
    air[0] = 0;
    for (uint8_t i = 1; i < 11u; i++)
        air[0] ^= air[i];
    return state;
}

static bool short_width(uint32_t duration)
{
    return duration > 140u && duration < 340u;
}

static bool long_width(uint32_t duration)
{
    return duration > 360u && duration < 750u;
}

void subghz_datsun_lada_init(SubGhzDatsunLadaDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

bool subghz_datsun_lada_feed(SubGhzDatsunLadaDecoder *decoder, bool level,
                             uint32_t duration, SubGhzDatsunLadaSignal *signal)
{
    if (duration < 50u) {
        decoder->glue = true;
        return false;
    }
    const uint32_t previous = decoder->te_last;
    if (decoder->glue) {
        if (UINT32_MAX - duration < previous)
            duration = UINT32_MAX;
        else
            duration += previous;
        decoder->glue = false;
    }
    decoder->te_last = duration;
    level = !level;
    const uint16_t run_before = decoder->short_run;
    decoder->short_run = short_width(duration) ?
        (decoder->short_run == UINT16_MAX ? UINT16_MAX : decoder->short_run + 1u) : 0u;
    if (!decoder->step) {
        decoder->bit_count = 0;
        if (level && short_width(previous) && long_width(duration)) {
            decoder->step = true;
            decoder->marker = false;
            memset(decoder->raw, 0, sizeof(decoder->raw));
            decoder->sync_run = run_before;
        }
        return false;
    }
    if (decoder->bit_count == 0u && long_width(previous) && short_width(duration)) {
        decoder->marker = false;
        return false;
    }
    if (short_width(duration) || long_width(duration)) {
        if (short_width(duration) && decoder->marker) {
            decoder->marker = false;
            return false;
        }
        if (decoder->bit_count >= 88u) {
            decoder->step = false;
            decoder->bit_count = 0;
            return false;
        }
        const uint8_t byte = 10u - (decoder->bit_count >> 3);
        if (level)
            decoder->raw[byte] |= 0x80u >> (decoder->bit_count & 7u);
        decoder->bit_count++;
        decoder->marker = true;
        return false;
    }
    bool found = decoder->bit_count == 88u && checksum(decoder->raw);
    decoder->step = false;
    decoder->bit_count = 0;
    if (!found)
        return false;
    uint64_t data = 0;
    uint32_t tail = 0;
    for (uint8_t i = 0; i < 8u; i++)
        data = (data << 8) | decoder->raw[10u - i];
    for (uint8_t i = 0; i < 3u; i++)
        tail = (tail << 8) | decoder->raw[2u - i];
    found = subghz_datsun_lada_read_frame(data, tail, signal);
    return found && (decoder->sync_run >= 64u || signal->verified);
}

typedef struct {
    SubGhzRawPair *out;
    uint32_t count;
    uint32_t capacity;
    uint32_t high;
    uint32_t last_duration;
    uint16_t levels;
    bool last_level;
    bool last_valid;
    bool failed;
} DatsunWriter;

static void flush_level(DatsunWriter *writer)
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

static void write_level(DatsunWriter *writer, bool level, uint32_t duration)
{
    if (writer->last_valid && writer->last_level == level) {
        writer->last_duration += duration;
        return;
    }
    flush_level(writer);
    writer->levels++;
    writer->last_valid = true;
    writer->last_level = level;
    writer->last_duration = duration;
}

static void tx_preamble(DatsunWriter *writer, uint16_t toggles)
{
    write_level(writer, false, 2000);
    for (uint16_t i = 0; i < toggles; i++)
        write_level(writer, (i & 1u) == 0u, 250);
    write_level(writer, false, 500);
    write_level(writer, true, 250);
}

static void tx_window(DatsunWriter *writer, const uint8_t *frame, uint8_t bytes)
{
    for (uint16_t i = 0; i < (uint16_t)bytes * 8u; i++) {
        const bool value = bit(frame[bytes - 1u - (i >> 3)], 7u - (i & 7u)) != 0u;
        write_level(writer, !value, 250);
        write_level(writer, value, 250);
    }
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || params->bit_count != 88u || repetitions != 1u)
        return 0;
    SubGhzDatsunLadaSignal captured;
    if (!subghz_datsun_lada_read_frame(params->key_value, params->key2, &captured) ||
        !captured.verified)
        return 0;
    const uint8_t original = captured.button;
    uint8_t button = params->btn == 1u ? 0x40u : params->btn == 2u ? 0x80u :
        params->btn == 4u ? 0x20u : params->btn == 8u ? 0x60u :
        (params->btn == 0x20u || params->btn == 0x40u || params->btn == 0x60u ||
         params->btn == 0x80u) ? params->btn : original;
    const uint8_t selector = button == 0x40u ? 0u : button == 0x80u ? 1u :
        button == 0x20u ? 3u : button == 0x60u ? 5u : 0xFFu;
    if (selector == 0xFFu)
        return 0;
    DatsunFrame learned;
    frame_from_words(params->key_value, params->key2, learned);
    uint32_t state;
    (void)learn(learned, &state);
    const uint16_t counter = (counter_of(state) + 1u) & 0x3FFFu;
    DatsunFrame air;
    const uint8_t tail_seed = build(learned, state, counter, selector, air);
    DatsunWriter writer = {.out = out, .capacity = max_pairs};
    write_level(&writer, true, 200);
    for (uint8_t copy = 0; copy < 2u; copy++) {
        tx_preamble(&writer, 125);
        tx_window(&writer, air, 11);
        write_level(&writer, true, 4000);
    }
    const uint8_t limit = selector == 3u ? 128u : 16u;
    for (uint8_t step = 0; step < limit; step += 4u) {
        const uint8_t tail[3] = {tail_seed ^ (((air[6] >> 2) & 3u) + step), tail_seed,
                                 ((air[6] >> 2) & 3u) + step};
        tx_preamble(&writer, 29);
        tx_window(&writer, tail, 3);
        write_level(&writer, true, 36000);
    }
    flush_level(&writer);
    if (writer.high) {
        if (out && writer.count < max_pairs) {
            out[writer.count].high_us = writer.high;
            out[writer.count].low_us = 0;
        }
        writer.count++;
        writer.high = 0;
    }
    if (writer.failed || writer.levels > 3200u || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_datsun_lada_required_pairs(const SubGhzKeyParams *params,
                                           uint8_t repetitions)
{
    return encode_internal(params, NULL, 0, repetitions);
}

uint32_t subghz_datsun_lada_encode(const SubGhzKeyParams *params,
                                   SubGhzRawPair *out, uint32_t max_pairs,
                                   uint8_t repetitions)
{
    if (!out)
        return 0;
    return encode_internal(params, out, max_pairs, repetitions);
}
