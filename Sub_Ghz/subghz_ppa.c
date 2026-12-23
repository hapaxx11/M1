/* See COPYING.txt for license details. */

/* PPA codec adapted from KAT's capture-validated implementation (BSD-3-Clause)
 * and Unleashed's PPA protocol (GPL-3.0). */

#include "subghz_ppa.h"
#include <string.h>

#define PPA_FRAME_BITS       28u
#define PPA_TE_SLOW          500u
#define PPA_TE_FAST          250u
#define PPA_GAP_SLOW         12260u
#define PPA_GAP_FAST         6280u
#define PPA_GAP_FRAME_MIN    4500u
#define PPA_GAP_SLOW_MIN     8500u
#define PPA_GAP_BURST_END    20000u
#define PPA_GAP_RESET        40000u
#define PPA_ANTI_SLOW        0x5u
#define PPA_ANTI_FAST        0x8u
#define PPA_SERIAL_MASK      0x3FFFFFu
#define PPA_PAYLOAD_MASK     0xFFFFFFu
#define PPA_WORD_MASK        0xFFFFFFFu
#define PPA_COUNTER_MASK     0x7FFu
#define PPA_SLOW_REPEATS     4u
#define PPA_FAST_REPEATS     3u
#define PPA_STATIC_REPEATS   8u
#define PPA_STATIC_MIN_REP   5u
#define PPA_STATIC_LIVE      7u
#define PPA_MAX_FRAME_PAIRS  (2u + 2u * PPA_FRAME_BITS)

static const uint32_t ppa_v_basis[11] = {
    0xCCA3E6u, 0xA7E18Cu, 0x8258B9u, 0xC1ACDCu, 0xB17E11u,
    0x0997F7u, 0x4D6305u, 0x7F81FCu, 0xFE7001u, 0x2E10FFu,
    0x9788FFu,
};

static const uint16_t ppa_v_inverse[11] = {
    0x025Cu, 0x012Eu, 0x01EEu, 0x018Eu, 0x03E2u, 0x02D4u,
    0x016Au, 0x01CCu, 0x0139u, 0x0B08u, 0x0B82u,
};

typedef struct {
    uint32_t serial;
    uint32_t origin;
    uint16_t counter;
    uint8_t button;
    bool rolling;
} PpaFields;

typedef enum {
    PpaStepReset = 0,
    PpaStepPilot,
    PpaStepSaveLow,
    PpaStepCheckHigh,
} PpaStep;

static uint32_t ppa_diff(uint32_t a, uint32_t b)
{
    return a > b ? a - b : b - a;
}

static uint8_t ppa_crc8(const uint8_t *data, uint8_t length)
{
    uint8_t crc = 0;
    for (uint8_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x31u)
                                : (uint8_t)(crc << 1);
    }
    return crc;
}

static uint32_t ppa_linear_mask(uint16_t counter)
{
    uint32_t mask = 0;
    for (uint8_t i = 0; i < 11u; i++) {
        if ((counter >> i) & 1u)
            mask ^= ppa_v_basis[i];
    }
    return mask;
}

static uint8_t ppa_parity16(uint16_t value)
{
    value ^= value >> 8;
    value ^= value >> 4;
    value ^= value >> 2;
    value ^= value >> 1;
    return value & 1u;
}

static uint16_t ppa_solve_counter(uint32_t difference)
{
    uint16_t counter = 0;
    const uint16_t low = (uint16_t)difference;
    for (uint8_t i = 0; i < 11u; i++) {
        if (ppa_parity16(low & ppa_v_inverse[i]))
            counter |= (uint16_t)(1u << i);
    }
    return counter;
}

static uint32_t ppa_base_mask(uint32_t serial)
{
    serial &= PPA_SERIAL_MASK;
    if (serial == 0x23F7A0u)
        return 0x173279u;
    if (serial == 0x1D21BCu)
        return 0x69C3EFu;

    const uint8_t bytes[3] = {
        (uint8_t)(serial >> 16), (uint8_t)(serial >> 8), (uint8_t)serial,
    };
    const uint8_t c0 = ppa_crc8(bytes, sizeof(bytes));
    const uint8_t input1[2] = { bytes[1], c0 };
    const uint8_t input2[2] = { bytes[2], c0 };
    const uint8_t b0 = bytes[2] ^ c0 ^ 0x20u;
    const uint8_t b1 = ppa_crc8(input1, sizeof(input1));
    const uint8_t b2 = ppa_crc8(input2, sizeof(input2)) ^ 0xE2u;
    return ((uint32_t)b2 << 16) | ((uint32_t)b1 << 8) | b0;
}

static uint32_t ppa_pack_slow(uint32_t serial, uint8_t button)
{
    return ((serial & PPA_SERIAL_MASK) << 6) |
           ((uint32_t)(button & 3u) << 4) | PPA_ANTI_SLOW;
}

static bool ppa_parse(uint64_t data, uint8_t bit_count, PpaFields *fields)
{
    if (!fields || (bit_count != SUBGHZ_PPA_STATIC_BITS &&
                    bit_count != SUBGHZ_PPA_ROLLING_BITS))
        return false;

    const bool rolling = bit_count == SUBGHZ_PPA_ROLLING_BITS;
    const uint32_t slow = rolling ? (uint32_t)(data >> PPA_FRAME_BITS)
                                  : (uint32_t)data;
    const uint32_t fast = (uint32_t)data & PPA_WORD_MASK;
    if ((slow & 0xFu) != PPA_ANTI_SLOW ||
        (rolling && (fast & 0xFu) != PPA_ANTI_FAST))
        return false;

    fields->serial = (slow >> 6) & PPA_SERIAL_MASK;
    fields->button = (slow >> 4) & 3u;
    fields->rolling = rolling;
    fields->counter = 0;
    fields->origin = 0;
    if (rolling) {
        const uint32_t payload = (fast >> 4) & PPA_PAYLOAD_MASK;
        fields->counter = ppa_solve_counter(payload ^ ppa_base_mask(fields->serial));
        fields->origin = (payload ^ ppa_linear_mask(fields->counter)) &
                         PPA_PAYLOAD_MASK;
    }
    return true;
}

static bool ppa_signal(uint64_t data, uint8_t bit_count, SubGhzPpaSignal *signal)
{
    PpaFields fields;
    if (!signal || !ppa_parse(data, bit_count, &fields))
        return false;
    signal->data = data;
    signal->bit_count = bit_count;
    signal->serial = fields.serial;
    signal->button = fields.button;
    signal->counter = fields.counter;
    signal->counter_present = fields.rolling;
    return true;
}

bool subghz_ppa_decode_key(uint64_t data, uint8_t bit_count,
                           SubGhzPpaSignal *signal)
{
    return ppa_signal(data, bit_count, signal);
}

void subghz_ppa_decoder_reset(SubGhzPpaDecoder *decoder)
{
    if (decoder)
        memset(decoder, 0, sizeof(*decoder));
}

static void ppa_clear_press(SubGhzPpaDecoder *decoder)
{
    decoder->step = PpaStepReset;
    decoder->last_slow = 0;
    decoder->last_gap = 0;
    decoder->slow_repeats = 0;
    decoder->is_fast = false;
    decoder->rolling_seen = false;
    decoder->fast_emitted = false;
    decoder->static_emitted = false;
}

static bool ppa_frame_done(SubGhzPpaDecoder *decoder, SubGhzPpaSignal *signal)
{
    if (decoder->step != PpaStepSaveLow ||
        decoder->decode_count_bit != PPA_FRAME_BITS)
        return false;

    const uint32_t word = (uint32_t)decoder->decode_data & PPA_WORD_MASK;
    if (!decoder->is_fast) {
        if ((word & 0xFu) != PPA_ANTI_SLOW)
            return false;
        if (decoder->slow_repeats > 0u && word == decoder->last_slow) {
            if (decoder->slow_repeats < 0xFFu)
                decoder->slow_repeats++;
        } else {
            decoder->last_slow = word;
            decoder->slow_repeats = 1;
            decoder->rolling_seen = false;
            decoder->static_emitted = false;
        }
        decoder->fast_emitted = false;
        if (!decoder->rolling_seen && decoder->slow_repeats >= PPA_STATIC_LIVE) {
            decoder->static_emitted = true;
            return ppa_signal(decoder->last_slow, SUBGHZ_PPA_STATIC_BITS, signal);
        }
    } else if ((word & 0xFu) == PPA_ANTI_FAST && decoder->slow_repeats > 0u) {
        decoder->rolling_seen = true;
        if (!decoder->fast_emitted) {
            decoder->fast_emitted = true;
            const uint64_t data = ((uint64_t)decoder->last_slow << PPA_FRAME_BITS) |
                                  word;
            return ppa_signal(data, SUBGHZ_PPA_ROLLING_BITS, signal);
        }
    }
    return false;
}

bool subghz_ppa_decoder_feed(SubGhzPpaDecoder *decoder, bool level,
                             uint32_t duration, SubGhzPpaSignal *signal)
{
    if (!decoder || !signal)
        return false;

    if (!level && duration >= PPA_GAP_FRAME_MIN) {
        bool decoded = ppa_frame_done(decoder, signal);
        if (!decoded && duration > PPA_GAP_BURST_END) {
            if (!decoder->rolling_seen && !decoder->static_emitted &&
                decoder->slow_repeats >= PPA_STATIC_MIN_REP) {
                decoder->static_emitted = true;
                decoded = ppa_signal(decoder->last_slow,
                                     SUBGHZ_PPA_STATIC_BITS, signal);
            }
            if (!decoded && duration > PPA_GAP_RESET) {
                decoder->slow_repeats = 0;
                decoder->rolling_seen = false;
                decoder->fast_emitted = false;
                decoder->static_emitted = false;
            }
        }
        if (decoded)
            ppa_clear_press(decoder);
        decoder->last_gap = duration;
        decoder->step = PpaStepPilot;
        return decoded;
    }

    switch (decoder->step) {
    case PpaStepReset:
        break;
    case PpaStepPilot:
        if (level && decoder->last_gap >= PPA_GAP_SLOW_MIN &&
            duration >= 350u && duration <= 700u) {
            decoder->is_fast = false;
            decoder->decode_data = 0;
            decoder->decode_count_bit = 0;
            decoder->step = PpaStepSaveLow;
        } else if (level && decoder->last_gap < PPA_GAP_SLOW_MIN &&
                   decoder->slow_repeats > 0u &&
                   duration >= 150u && duration <= 350u) {
            decoder->is_fast = true;
            decoder->decode_data = 0;
            decoder->decode_count_bit = 0;
            decoder->step = PpaStepSaveLow;
        } else {
            decoder->step = PpaStepReset;
        }
        break;
    case PpaStepSaveLow:
        if (!level && decoder->decode_count_bit < PPA_FRAME_BITS) {
            decoder->te_last = (uint16_t)duration;
            decoder->step = PpaStepCheckHigh;
        } else {
            decoder->step = PpaStepReset;
        }
        break;
    case PpaStepCheckHigh: {
        if (!level) {
            decoder->step = PpaStepReset;
            break;
        }
        const uint32_t te = decoder->is_fast ? PPA_TE_FAST : PPA_TE_SLOW;
        const uint32_t period_delta = decoder->is_fast ? 130u : 220u;
        const uint32_t short_delta = decoder->is_fast ? 120u : 200u;
        const uint32_t long_delta = decoder->is_fast ? 130u : 220u;
        const uint32_t low = decoder->te_last;
        int bit = -1;
        if (ppa_diff(low + duration, te * 3u) < period_delta) {
            if (ppa_diff(low, te) < short_delta &&
                ppa_diff(duration, te * 2u) < long_delta)
                bit = 0;
            else if (ppa_diff(low, te * 2u) < long_delta &&
                     ppa_diff(duration, te) < short_delta)
                bit = 1;
        }
        if (bit < 0) {
            decoder->step = PpaStepReset;
        } else {
            decoder->decode_data = (decoder->decode_data << 1) | (uint8_t)bit;
            decoder->decode_count_bit++;
            decoder->step = PpaStepSaveLow;
        }
        break;
    }
    default:
        decoder->step = PpaStepReset;
        break;
    }
    return false;
}

typedef struct {
    SubGhzRawPair *out;
    uint32_t capacity;
    uint32_t high;
    uint32_t low;
    bool open;
    bool level;
    bool failed;
} PpaPairBuilder;

static void ppa_pair_close(PpaPairBuilder *builder, uint32_t *index)
{
    if (!builder->open)
        return;
    if (*index >= builder->capacity) {
        builder->failed = true;
    } else {
        builder->out[*index].high_us = builder->high;
        builder->out[*index].low_us = builder->low;
        (*index)++;
    }
    builder->open = false;
}

static void ppa_emit(PpaPairBuilder *builder, uint32_t *index,
                     bool level, uint32_t duration)
{
    if (!builder->open) {
        builder->open = true;
        builder->level = level;
        builder->high = level ? duration : 0;
        builder->low = level ? 0 : duration;
    } else if (builder->level == level) {
        if (level)
            builder->high += duration;
        else
            builder->low += duration;
    } else if (level) {
        ppa_pair_close(builder, index);
        builder->open = true;
        builder->level = true;
        builder->high = duration;
        builder->low = 0;
    } else {
        builder->level = false;
        builder->low = duration;
    }
}

static void ppa_emit_frame(PpaPairBuilder *builder, uint32_t *index,
                           uint32_t word, uint32_t te, uint32_t gap)
{
    ppa_emit(builder, index, false, gap);
    ppa_emit(builder, index, true, te);
    for (int8_t bit = PPA_FRAME_BITS - 1; bit >= 0; bit--) {
        const bool value = ((word >> bit) & 1u) != 0;
        ppa_emit(builder, index, false, value ? te * 2u : te);
        ppa_emit(builder, index, true, value ? te : te * 2u);
    }
}

uint32_t subghz_ppa_required_pairs(const SubGhzKeyParams *params,
                                   uint8_t repetitions)
{
    if (!params || repetitions == 0u)
        return 0;
    uint32_t frames;
    if (params->bit_count == SUBGHZ_PPA_STATIC_BITS)
        frames = PPA_STATIC_REPEATS;
    else if (params->bit_count == SUBGHZ_PPA_ROLLING_BITS)
        frames = PPA_SLOW_REPEATS + PPA_FAST_REPEATS;
    else
        return 0;
    return frames * PPA_MAX_FRAME_PAIRS * repetitions;
}

uint32_t subghz_ppa_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                           uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = subghz_ppa_required_pairs(params, repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0;

    PpaFields fields;
    if (!ppa_parse(params->key_value, params->bit_count, &fields))
        return 0;
    const uint8_t button = params->btn > 0u && params->btn <= 3u
                               ? (uint8_t)params->btn
                               : fields.button;
    const uint32_t slow = ppa_pack_slow(fields.serial, button);
    uint32_t fast = 0;
    if (fields.rolling) {
        const uint16_t current = params->cnt_present ? (uint16_t)params->cnt
                                                     : fields.counter;
        const uint16_t next = (current + 1u) & PPA_COUNTER_MASK;
        const uint32_t payload = (fields.origin ^ ppa_linear_mask(next)) &
                                 PPA_PAYLOAD_MASK;
        fast = (payload << 4) | PPA_ANTI_FAST;
    }

    PpaPairBuilder builder = { .out = out, .capacity = max_pairs };
    uint32_t index = 0;
    for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
        if (!fields.rolling) {
            for (uint8_t frame = 0; frame < PPA_STATIC_REPEATS; frame++)
                ppa_emit_frame(&builder, &index, slow, PPA_TE_SLOW, PPA_GAP_SLOW);
        } else {
            for (uint8_t frame = 0; frame < PPA_SLOW_REPEATS; frame++)
                ppa_emit_frame(&builder, &index, slow, PPA_TE_SLOW, PPA_GAP_SLOW);
            for (uint8_t frame = 0; frame < PPA_FAST_REPEATS; frame++)
                ppa_emit_frame(&builder, &index, fast, PPA_TE_FAST, PPA_GAP_FAST);
        }
    }
    ppa_pair_close(&builder, &index);
    return builder.failed ? 0 : index;
}
