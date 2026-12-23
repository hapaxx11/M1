/* See COPYING.txt for license details. */

/* Compustar 1WG3R codec adapted from KAT/rtl_433/FoxFW (BSD-3-Clause). */

#include "subghz_compustar_1wg3r.h"
#include <string.h>

bool subghz_compustar_validate(uint64_t data, SubGhzCompustarSignal *signal)
{
    if ((data >> 35) != 0u)
        return false;
    const uint64_t aligned = data << 5;
    const uint16_t id = (aligned >> 24) & 0xFFFFu;
    const uint8_t inverse = (aligned >> 13) & 0xFFu;
    const uint8_t button = (aligned >> 5) & 0xFFu;
    if (((aligned >> 21) & 7u) != 7u || id == 0u || id == 0xFFFFu ||
        inverse != (uint8_t)~button)
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->serial = id;
    signal->button = button;
    return true;
}

bool subghz_compustar_validate_key(uint64_t key, SubGhzCompustarSignal *signal)
{
    if ((key >> 36) != 0u || !subghz_compustar_validate(key >> 1, signal))
        return false;
    signal->extra = (key & 1u) != 0u;
    return true;
}

bool subghz_compustar_is_valid_frame(uint64_t frame)
{
    SubGhzCompustarSignal signal;
    return subghz_compustar_validate(frame, &signal);
}

static bool close_row(SubGhzCompustarDecoder *decoder,
                      SubGhzCompustarSignal *signal)
{
    bool found = false;
    const uint16_t stored = decoder->count < 40u ? decoder->count : 40u;
    const uint64_t aligned = decoder->data << (40u - stored);
    if (decoder->count == 5u && ((aligned >> 35) & 0x1Fu) == 0x1Fu) {
        decoder->previous_valid = false;
    } else if (decoder->count >= 35u && (aligned & 1u) == 0u) {
        const uint64_t data = aligned >> 5;
        SubGhzCompustarSignal candidate;
        if (subghz_compustar_validate(data, &candidate)) {
            candidate.extra = decoder->count >= 36u && ((aligned >> 4) & 1u) != 0u;
            if (!decoder->previous_valid || decoder->previous != data) {
                *signal = candidate;
                found = true;
            }
            decoder->previous = data;
            decoder->previous_valid = true;
        }
    }
    decoder->data = 0;
    decoder->count = 0;
    return found;
}

void subghz_compustar_init(SubGhzCompustarDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

bool subghz_compustar_feed(SubGhzCompustarDecoder *decoder, bool level,
                           uint32_t duration, SubGhzCompustarSignal *signal)
{
    if (!level) {
        if (duration <= 1532u)
            return false;
        const bool found = close_row(decoder, signal);
        decoder->previous_valid = false;
        return found;
    }
    if (duration <= 1262u) {
        if (decoder->count < 40u) {
            decoder->data = (decoder->data << 1) | (duration <= 892u);
            decoder->count++;
        } else {
            decoder->count++;
        }
        return false;
    }
    return close_row(decoder, signal);
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || repetitions != 1u || params->bit_count != 36u)
        return 0;
    SubGhzCompustarSignal signal;
    if (!subghz_compustar_validate_key(params->key_value, &signal))
        return 0;
    const uint32_t count = 3u * 36u;
    if (out && count > max_pairs)
        return 0;
    if (!out)
        return count;
    uint32_t pos = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        for (int8_t i = 35; i >= 0; i--) {
            out[pos].high_us = ((params->key_value >> i) & 1u) ? 708u : 1076u;
            out[pos++].low_us = i == 0 ? 2000u : 708u;
        }
    }
    return count;
}

uint32_t subghz_compustar_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions)
{
    return encode_internal(params, NULL, 0, repetitions);
}

uint32_t subghz_compustar_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions)
{
    if (!out)
        return 0;
    return encode_internal(params, out, max_pairs, repetitions);
}
