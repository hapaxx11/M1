/* See COPYING.txt for license details. */

/* Lexus V0 decoder adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_lexus_v0.h"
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
