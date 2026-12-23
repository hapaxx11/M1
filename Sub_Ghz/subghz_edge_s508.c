/* See COPYING.txt for license details. */

/* Telcoma/Cardin EDGE and Cardin S508 codecs adapted from KAT
 * (BSD-3-Clause); their firmware references are GPL-3.0. */

#include "subghz_edge_s508.h"
#include "subghz_manchester_row.h"
#include <string.h>

#define EDGE_TE_SHORT       1270u
#define EDGE_TE_LONG        2540u
#define EDGE_DELTA          520u
#define EDGE_BITS           32u

#define S508_BITS           128u
#define S508_SYNC           0xCF4u
#define S508_SYNC_INVERTED  0x30Bu

static uint32_t edge_s508_diff(uint32_t a, uint32_t b)
{
    return a > b ? a - b : b - a;
}

void edge_decoder_reset(EdgeDecoder *decoder)
{
    if (decoder)
        memset(decoder, 0, sizeof(*decoder));
}

static void edge_add_bit(EdgeDecoder *decoder, bool bit)
{
    decoder->decode_data = (decoder->decode_data << 1) | bit;
    decoder->decode_count++;
}

static void edge_add_half(EdgeDecoder *decoder, bool level)
{
    if (!decoder->half_pending) {
        decoder->half_pending = true;
        decoder->half_level = level;
        return;
    }
    decoder->half_pending = false;
    if (decoder->half_level != level)
        edge_add_bit(decoder, decoder->half_level);
}

static void edge_signal(EdgeS508Signal *signal, uint32_t key)
{
    memset(signal, 0, sizeof(*signal));
    signal->data = key;
    signal->serial = (key >> 3) & 0x1FFFFFu;
    signal->button = key & 7u;
    signal->bit_count = EDGE_BITS;
}

bool edge_feed(EdgeDecoder *decoder, bool level, uint32_t duration,
               EdgeS508Signal *signal)
{
    if (!decoder || !signal)
        return false;
    if (edge_s508_diff(duration, EDGE_TE_SHORT) < EDGE_DELTA) {
        edge_add_half(decoder, level);
        return false;
    }
    if (edge_s508_diff(duration, EDGE_TE_LONG) < EDGE_DELTA) {
        edge_add_half(decoder, level);
        edge_add_half(decoder, level);
        return false;
    }

    bool decoded = false;
    if (decoder->decode_count == 32u || decoder->decode_count == 33u) {
        const uint32_t key = decoder->decode_count == 33u
                                 ? (uint32_t)(decoder->decode_data >> 1)
                                 : (uint32_t)decoder->decode_data;
        if ((key >> 24) == 0xFFu) {
            edge_signal(signal, key);
            decoded = true;
        }
    }
    edge_decoder_reset(decoder);
    return decoded;
}

static bool edge_pair(SubGhzRawPair *out, uint32_t *index, uint32_t capacity,
                      bool level, uint32_t duration)
{
    if (*index >= capacity)
        return false;
    if (*index > 0u) {
        SubGhzRawPair *previous = &out[*index - 1u];
        if (level && previous->low_us == 0u) {
            previous->high_us += duration;
            return true;
        }
        if (!level && previous->high_us == 0u) {
            previous->low_us += duration;
            return true;
        }
    }
    out[*index].high_us = level ? duration : 0;
    out[*index].low_us = level ? 0 : duration;
    (*index)++;
    return true;
}

uint32_t edge_required_pairs(const SubGhzKeyParams *params, uint8_t repetitions)
{
    return params && repetitions != 0u && params->bit_count == EDGE_BITS
               ? 67u * repetitions : 0;
}

uint32_t edge_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                     uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = edge_required_pairs(params, repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0;
    const bool gate = (params->key_value & 7u) == 0u;
    const uint64_t value = gate ? params->key_value : params->key_value << 1;
    const uint8_t bits = gate ? 32u : 33u;

    uint32_t index = 0;
    for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
        for (int8_t bit = bits - 1; bit >= 0; bit--) {
            const bool level = ((value >> bit) & 1u) != 0;
            edge_pair(out, &index, max_pairs, level, EDGE_TE_SHORT);
            edge_pair(out, &index, max_pairs, !level, EDGE_TE_SHORT);
        }
        if (gate)
            edge_pair(out, &index, max_pairs, true, EDGE_TE_SHORT);
        edge_pair(out, &index, max_pairs, false, EDGE_TE_SHORT * 4u);
    }
    return index;
}

void s508_decoder_reset(S508Decoder *decoder)
{
    if (!decoder)
        return;
    memset(decoder, 0, sizeof(*decoder));
    manchester_advance(ManchesterStateStart1, ManchesterEventReset,
                       &decoder->manchester, NULL);
}

static bool s508_classify(bool level, uint32_t duration, bool *short_pulse)
{
    if (duration < 40u)
        return false;
    const uint32_t short_max = level ? 165u : 135u;
    const uint32_t long_max = level ? 340u : 300u;
    if (duration < short_max) {
        *short_pulse = true;
        return true;
    }
    if (duration < long_max) {
        *short_pulse = false;
        return true;
    }
    return false;
}

static void s508_signal(EdgeS508Signal *signal, uint64_t hi, uint64_t lo)
{
    memset(signal, 0, sizeof(*signal));
    signal->data = hi;
    signal->key2 = lo;
    signal->bit_count = S508_BITS;
}

static bool s508_add_bit(S508Decoder *decoder, bool bit,
                         EdgeS508Signal *signal)
{
    if (!decoder->sync_locked) {
        decoder->sync_shift = ((decoder->sync_shift << 1) | bit) & 0xFFFu;
        if (decoder->sync_shift == S508_SYNC)
            decoder->inverted = false;
        else if (decoder->sync_shift == S508_SYNC_INVERTED)
            decoder->inverted = true;
        else
            return false;
        decoder->sync_locked = true;
        decoder->payload_hi = 0;
        decoder->payload_lo = 0;
        decoder->payload_count = 0;
        return false;
    }

    decoder->payload_hi = (decoder->payload_hi << 1) | (decoder->payload_lo >> 63);
    decoder->payload_lo = (decoder->payload_lo << 1) | bit;
    decoder->payload_count++;
    if (decoder->payload_count < S508_BITS)
        return false;
    const uint64_t hi = decoder->inverted ? ~decoder->payload_hi
                                          : decoder->payload_hi;
    const uint64_t lo = decoder->inverted ? ~decoder->payload_lo
                                          : decoder->payload_lo;
    s508_signal(signal, hi, lo);
    decoder->sync_locked = false;
    decoder->sync_shift = 0;
    return true;
}

bool s508_feed(S508Decoder *decoder, bool level, uint32_t duration,
               EdgeS508Signal *signal)
{
    if (!decoder || !signal)
        return false;
    bool short_pulse;
    if (!s508_classify(level, duration, &short_pulse)) {
        s508_decoder_reset(decoder);
        return false;
    }
    const ManchesterEvent event = level
                                      ? (short_pulse ? ManchesterEventShortHigh
                                                     : ManchesterEventLongHigh)
                                      : (short_pulse ? ManchesterEventShortLow
                                                     : ManchesterEventLongLow);
    bool bit = false;
    const bool valid = manchester_advance(decoder->manchester, event,
                                          &decoder->manchester, &bit);
    return valid && s508_add_bit(decoder, bit, signal);
}

static bool s508_unpack(const SubGhzKeyParams *params, uint8_t row[21])
{
    if (!params || params->bit_count != 128u || !params->key2_present)
        return false;
    memset(row, 0, 21u);
    for (uint16_t i = 0; i < 140u; i++) {
        bool bit;
        if (i < 12u)
            bit = ((S508_SYNC >> (11u - i)) & 1u) != 0u;
        else if (i < 76u)
            bit = ((params->key2 >> (63u - (i - 12u))) & 1u) != 0u;
        else
            bit = ((params->key_value >> (63u - (i - 76u))) & 1u) != 0u;
        if (bit) {
            const uint16_t pos = 24u + i;
            row[pos / 8u] |= 0x80u >> (pos % 8u);
        }
    }
    return true;
}

uint32_t s508_required_pairs(const SubGhzKeyParams *params, uint8_t repetitions)
{
    uint8_t row[21];
    if (!s508_unpack(params, row))
        return 0u;
    return subghz_manchester_row_required_pairs(row, 164u, 100u, 100u, 5000u,
                                                repetitions);
}

uint32_t s508_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                     uint32_t max_pairs, uint8_t repetitions)
{
    uint8_t row[21];
    if (!s508_unpack(params, row))
        return 0u;
    return subghz_manchester_row_encode(row, 164u, 100u, 100u, 5000u,
                                        out, max_pairs, repetitions);
}
