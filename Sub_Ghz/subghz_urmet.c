/* See COPYING.txt for license details. */

/* Urmet PPM/USART codec adapted from KAT's doctor-firmware port
 * (KAT BSD-3-Clause; reference GPL-3.0). */

#include "subghz_urmet.h"
#include <string.h>

#define URMET_TE             500u
#define URMET_DELTA          150u
#define URMET_MAN_MIN        40u
#define URMET_MAN_MAX        280u
#define URMET_MAN_EDGES      16u
#define URMET_MAN_GAP_MAX    60000u
#define URMET_END_GAP        20000u

enum {
    UrmetReset = 0,
    UrmetManchester,
    UrmetArmed,
    UrmetPreambleLow1,
    UrmetPreambleHigh2,
    UrmetPreambleSync,
    UrmetData,
};

static uint32_t urmet_diff(uint32_t a, uint32_t b)
{
    return a > b ? a - b : b - a;
}

static bool urmet_te1(uint32_t duration)
{
    return urmet_diff(duration, URMET_TE) < URMET_DELTA;
}

void urmet_decoder_reset(UrmetDecoder *decoder)
{
    if (!decoder)
        return;
    decoder->bit_count = 0;
    decoder->gap_count = 0;
    decoder->man_edges = 0;
    decoder->step = UrmetReset;
    decoder->pending_high = false;
}

static void urmet_append_bits(UrmetDecoder *decoder, bool level, uint32_t count)
{
    while (count-- > 0u && decoder->bit_count < sizeof(decoder->bit_buf))
        decoder->bit_buf[decoder->bit_count++] = level;
}

static bool urmet_append_gap(UrmetDecoder *decoder, uint8_t gap)
{
    if (decoder->gap_count >= URMET_MAX_GAPS)
        return false;
    decoder->gaps[decoder->gap_count++] = gap;
    return true;
}

static bool urmet_nibble_ok(uint8_t value)
{
    return value == 5u || value == 7u || value == 0xDu || value == 0xFu;
}

static bool urmet_payload_valid(const uint8_t *bytes, uint8_t count)
{
    if (count < 16u || count > URMET_MAX_BYTES)
        return false;
    for (uint8_t i = 0; i < count; i++) {
        if (!urmet_nibble_ok(bytes[i] >> 4) || !urmet_nibble_ok(bytes[i] & 0xFu))
            return false;
    }
    return true;
}

static uint8_t urmet_decode_usart(const UrmetDecoder *decoder, uint8_t *out)
{
    uint8_t count = 0;
    uint16_t i = 0;
    while (i < decoder->bit_count && count < URMET_MAX_BYTES) {
        if (decoder->bit_buf[i] != 1u) {
            i++;
            continue;
        }
        if (i > 0u && decoder->bit_buf[i - 1u] != 0u) {
            i++;
            continue;
        }
        if (i + 9u >= decoder->bit_count)
            break;
        uint8_t value = 0;
        for (uint8_t bit = 0; bit < 8u; bit++) {
            if (decoder->bit_buf[i + 1u + bit] == 0u)
                value |= 1u << bit;
        }
        if (decoder->bit_buf[i + 9u] != 0u) {
            i++;
            continue;
        }
        out[count++] = value;
        i += 10u;
        while (i < decoder->bit_count && decoder->bit_buf[i] == 0u)
            i++;
    }
    return count;
}

static bool urmet_finish(UrmetDecoder *decoder, UrmetSignal *signal)
{
    uint8_t bytes[URMET_MAX_BYTES];
    const uint8_t count = urmet_decode_usart(decoder, bytes);
    const bool decoded = urmet_payload_valid(bytes, count) &&
                         decoder->gap_count >= 2u;
    if (decoded) {
        uint64_t key = 0;
        for (uint8_t i = 0; i < count && i < 8u; i++)
            key = (key << 8) | bytes[i];
        signal->key = key;
        signal->byte_count = count;
        signal->bit_count = count * 8u;
    }
    urmet_decoder_reset(decoder);
    return decoded;
}

bool urmet_feed(UrmetDecoder *decoder, bool level, uint32_t duration,
                UrmetSignal *signal)
{
    if (!decoder || !signal)
        return false;
    if (!level && duration >= URMET_END_GAP) {
        if (decoder->step == UrmetData) {
            if (decoder->bit_count < sizeof(decoder->bit_buf))
                decoder->bit_buf[decoder->bit_count++] = 0;
            return urmet_finish(decoder, signal);
        }
        if (decoder->step == UrmetManchester &&
            decoder->man_edges >= URMET_MAN_EDGES &&
            duration <= URMET_MAN_GAP_MAX) {
            decoder->step = UrmetArmed;
            decoder->man_edges = 0;
            decoder->pending_high = false;
        } else {
            urmet_decoder_reset(decoder);
        }
        return false;
    }

    switch (decoder->step) {
    case UrmetReset:
        if (duration >= URMET_MAN_MIN && duration <= URMET_MAN_MAX) {
            decoder->step = UrmetManchester;
            decoder->man_edges = 1;
        }
        break;
    case UrmetManchester:
        if (duration >= URMET_MAN_MIN && duration <= URMET_MAN_MAX) {
            if (decoder->man_edges < 0xFFF0u)
                decoder->man_edges++;
        } else if (urmet_te1(duration) ||
                   (duration > URMET_MAN_MAX * 2u && duration < URMET_END_GAP)) {
            urmet_decoder_reset(decoder);
        }
        break;
    case UrmetArmed:
        if (level && urmet_te1(duration)) {
            decoder->step = UrmetPreambleLow1;
        } else if (duration >= URMET_MAN_MIN && duration <= URMET_MAN_MAX) {
            decoder->step = UrmetManchester;
            decoder->man_edges = 1;
        }
        break;
    case UrmetPreambleLow1:
        if (!level && urmet_te1(duration))
            decoder->step = UrmetPreambleHigh2;
        else if (level && urmet_te1(duration))
            decoder->step = UrmetPreambleLow1;
        else
            urmet_decoder_reset(decoder);
        break;
    case UrmetPreambleHigh2:
        if (level && urmet_te1(duration))
            decoder->step = UrmetPreambleSync;
        else
            urmet_decoder_reset(decoder);
        break;
    case UrmetPreambleSync:
        if (!level && urmet_diff(duration, URMET_TE * 11u) < URMET_TE * 3u) {
            decoder->bit_count = 0;
            decoder->gap_count = 0;
            decoder->pending_high = false;
            urmet_append_bits(decoder, true, 1);
            urmet_append_bits(decoder, false, 1);
            urmet_append_bits(decoder, true, 1);
            urmet_append_bits(decoder, false, 11);
            urmet_append_gap(decoder, 1);
            urmet_append_gap(decoder, 11);
            decoder->step = UrmetData;
        } else if (level && urmet_te1(duration)) {
            decoder->step = UrmetPreambleLow1;
        } else {
            urmet_decoder_reset(decoder);
        }
        break;
    case UrmetData:
        if (level) {
            if (decoder->pending_high) {
                urmet_decoder_reset(decoder);
                return false;
            }
            uint32_t high_count = (duration + URMET_TE / 2u) / URMET_TE;
            if (high_count == 0u)
                high_count = 1u;
            if (high_count > 16u ||
                urmet_diff(duration, high_count * URMET_TE) >=
                    high_count * URMET_DELTA) {
                urmet_decoder_reset(decoder);
                return false;
            }
            while (high_count-- > 1u)
                urmet_append_bits(decoder, true, 1);
            decoder->pending_high = true;
            return false;
        }
        if (!decoder->pending_high) {
            if (duration > URMET_TE * 2u)
                urmet_decoder_reset(decoder);
            return false;
        }
        decoder->pending_high = false;
        uint32_t gap = (duration + URMET_TE / 2u) / URMET_TE;
        if (gap < 1u) gap = 1u;
        if (gap > 20u) gap = 20u;
        if (gap > 15u) {
            urmet_decoder_reset(decoder);
            return false;
        }
        if (!urmet_append_gap(decoder, gap))
            return urmet_finish(decoder, signal);
        urmet_append_bits(decoder, true, 1);
        urmet_append_bits(decoder, false, gap);
        if (decoder->bit_count >= sizeof(decoder->bit_buf) ||
            decoder->gap_count >= URMET_MAX_GAPS)
            return urmet_finish(decoder, signal);
        break;
    default:
        urmet_decoder_reset(decoder);
        break;
    }
    return false;
}

static uint32_t urmet_gaps_from_bytes(const uint8_t *bytes, uint8_t count,
                                      uint8_t *gaps)
{
    uint8_t bits[512];
    uint16_t bit_count = 0;
    for (uint8_t i = 0; i < count && bit_count + 10u < sizeof(bits); i++) {
        bits[bit_count++] = 1;
        for (uint8_t bit = 0; bit < 8u; bit++)
            bits[bit_count++] = ((bytes[i] >> bit) & 1u) ? 0 : 1;
        bits[bit_count++] = 0;
    }
    uint16_t gap_count = 0;
    uint16_t i = 0;
    while (i < bit_count && gap_count < URMET_MAX_GAPS) {
        if (bits[i] != 1u) {
            i++;
            continue;
        }
        i++;
        uint8_t low = 0;
        while (i < bit_count && bits[i] == 0u && low < 20u) {
            low++;
            i++;
        }
        gaps[gap_count++] = low == 0u ? 1u : low;
    }
    return gap_count;
}

uint32_t urmet_required_pairs(const SubGhzKeyParams *params,
                              uint8_t repetitions)
{
    if (!params || repetitions == 0u)
        return 0;
    const SubGhzKeyExtension *extension = params->extension;
    if (extension && extension->gaps && extension->gap_count >= 2u)
        return (extension->gap_count * 2u + 2u) * repetitions;
    if (extension && extension->raw)
        return URMET_MAX_GAPS * 2u * repetitions;
    if (params->bit_count < 16u * 8u || params->bit_count > 40u * 8u ||
        (params->bit_count & 7u) != 0u)
        return 0;
    return URMET_MAX_GAPS * 2u * repetitions;
}

static bool urmet_pair(SubGhzRawPair *out, uint32_t *index, uint32_t capacity,
                       bool level, uint32_t duration)
{
    if (*index >= capacity)
        return false;
    out[*index].high_us = level ? duration : 0;
    out[*index].low_us = level ? 0 : duration;
    (*index)++;
    return true;
}

uint32_t urmet_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                      uint32_t max_pairs, uint8_t repetitions)
{
    if (!params || !out || repetitions == 0u)
        return 0;
    uint8_t raw[URMET_MAX_BYTES];
    uint8_t rebuilt[URMET_MAX_GAPS];
    const SubGhzKeyExtension *extension = params->extension;
    const uint8_t *bytes = NULL;
    uint8_t byte_count = 0;
    if (extension && extension->raw) {
        bytes = extension->raw;
        byte_count = extension->raw_len;
    } else {
        if (params->bit_count < 16u * 8u || params->bit_count > 40u * 8u ||
            (params->bit_count & 7u) != 0u)
            return 0;
        byte_count = params->bit_count / 8u;
        for (uint8_t i = 0; i < byte_count; i++)
            raw[i] = i < 8u ? params->key_value >> (56u - i * 8u) : 0;
        bytes = raw;
    }
    if (byte_count < 16u || byte_count > URMET_MAX_BYTES)
        return 0;

    const uint8_t *gaps = extension ? extension->gaps : NULL;
    uint32_t gap_count = extension ? extension->gap_count : 0;
    if (!gaps) {
        gap_count = urmet_gaps_from_bytes(bytes, byte_count, rebuilt);
        gaps = rebuilt;
    }
    if (gap_count < 2u || gap_count > URMET_MAX_GAPS)
        return 0;
    const uint32_t required = (gap_count * 2u + 2u) * repetitions;
    if (required > max_pairs)
        return 0;

    uint32_t index = 0;
    for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
        for (uint32_t i = 0; i < gap_count; i++) {
            const uint8_t gap = gaps[i] < 1u ? 1u : (gaps[i] > 20u ? 20u : gaps[i]);
            urmet_pair(out, &index, max_pairs, true, URMET_TE);
            urmet_pair(out, &index, max_pairs, false, gap * URMET_TE);
        }
        urmet_pair(out, &index, max_pairs, true, URMET_TE);
        urmet_pair(out, &index, max_pairs, false, 68u * URMET_TE);
    }
    return index;
}
