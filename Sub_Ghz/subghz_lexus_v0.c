/* See COPYING.txt for license details. */

/* Lexus V0 decoder adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_lexus_v0.h"
#include "subghz_manchester_row.h"
#include <string.h>

void subghz_lexus_v0_init(SubGhzLexusV0Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

void subghz_lexus_v0_reset(SubGhzLexusV0Decoder *decoder)
{
    decoder->preamble_count = 0;
    decoder->bit_count = 0;
    decoder->step = 0;
    decoder->half = false;
}

static bool process(SubGhzLexusV0Decoder *decoder, SubGhzLexusV0Signal *signal)
{
    if (decoder->bit_count < 224u)
        return false;
    uint32_t serial = 0;
    uint64_t data = 0;
    for (uint8_t i = 0; i < 32u; i++)
        serial = (serial << 1) | decoder->bits[192u + i];
    if (serial == 0u || serial == UINT32_MAX)
        return false;
    for (uint8_t i = 0; i < 64u; i++)
        data = (data << 1) | decoder->bits[32u + i];
    const bool complement = decoder->have_previous && serial == ~decoder->previous_serial;
    decoder->previous_serial = serial;
    decoder->have_previous = true;
    signal->data = data;
    signal->serial = serial;
    signal->complement = complement;
    memset(signal->raw, 0, sizeof(signal->raw));
    for (uint8_t i = 0; i < 224u; i++) {
        if (decoder->bits[i])
            signal->raw[i / 8u] |= 0x80u >> (i % 8u);
    }
    return true;
}

bool subghz_lexus_v0_feed(SubGhzLexusV0Decoder *decoder, bool level,
                          uint32_t duration, SubGhzLexusV0Signal *signal)
{
    const bool preamble = duration >= 250u && duration <= 470u;
    const bool long_pulse = duration >= 500u && duration <= 980u;
    const bool short_pulse = duration < 500u;
    if (decoder->step == 0u) {
        if (preamble) {
            decoder->preamble_count = 1;
            decoder->step = 1;
        }
        return false;
    }
    if (decoder->step == 1u) {
        if (preamble) {
            decoder->preamble_count++;
        } else if (long_pulse && decoder->preamble_count >= 16u) {
            decoder->step = 2;
            decoder->bit_count = 0;
            decoder->half = false;
            decoder->bits[decoder->bit_count++] = level;
        } else {
            subghz_lexus_v0_reset(decoder);
        }
        return false;
    }
    if (duration >= 980u) {
        const bool found = process(decoder, signal);
        subghz_lexus_v0_reset(decoder);
        return found;
    }
    if (long_pulse) {
        if (decoder->half) {
            const bool found = process(decoder, signal);
            subghz_lexus_v0_reset(decoder);
            return found;
        }
        decoder->bits[decoder->bit_count++] = level;
    } else if (short_pulse) {
        if (decoder->half) {
            decoder->bits[decoder->bit_count++] = level;
            decoder->half = false;
        } else {
            decoder->half = true;
        }
    }
    if (decoder->bit_count >= 224u) {
        const bool found = process(decoder, signal);
        subghz_lexus_v0_reset(decoder);
        return found;
    }
    return false;
}

static bool lexus_v0_raw(const SubGhzKeyParams *params, const uint8_t **raw)
{
    if (!params || params->bit_count != 224u || !params->extension ||
        params->extension->raw_len != 28u || !params->extension->raw)
        return false;
    const uint8_t *frame = params->extension->raw;
    uint32_t serial = 0;
    uint64_t data = 0;
    for (uint8_t i = 24u; i < 28u; i++)
        serial = (serial << 8) | frame[i];
    if (serial == 0u || serial == UINT32_MAX)
        return false;
    for (uint8_t i = 4u; i < 12u; i++)
        data = (data << 8) | frame[i];
    if (data != params->key_value)
        return false;
    *raw = frame;
    return true;
}

static uint32_t lexus_v0_write(const SubGhzKeyParams *params, SubGhzRawPair *out,
                               uint8_t repetitions)
{
    const uint8_t *raw;
    if (!lexus_v0_raw(params, &raw))
        return 0u;
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 40u; i++)
            subghz_manchester_row_add(out, &pos, &low, (i & 1u) == 0u, 350u);
        bool level = false;
        const bool first = (raw[0] & 0x80u) != 0u;
        if (level == first) {
            subghz_manchester_row_add(out, &pos, &low, !level, 350u);
            level = !level;
        }
        for (uint16_t i = 0; i < 224u; i++) {
            const bool bit = ((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            if (bit != level) {
                subghz_manchester_row_add(out, &pos, &low, bit, 700u);
                level = bit;
            } else {
                subghz_manchester_row_add(out, &pos, &low, !bit, 350u);
                subghz_manchester_row_add(out, &pos, &low, bit, 350u);
            }
        }
        subghz_manchester_row_add(out, &pos, &low, !level, 2000u);
    }
    return pos + 1u;
}

uint32_t subghz_lexus_v0_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    if (repetitions == 0u)
        return 0u;
    return lexus_v0_write(params, NULL, repetitions);
}

uint32_t subghz_lexus_v0_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    const uint32_t required = subghz_lexus_v0_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return lexus_v0_write(params, out, repetitions);
}
