/* See COPYING.txt for license details. */

/* Audiovox PRO-OE3B codec adapted from KAT/rtl_433/FoxFW (BSD-3-Clause). */

#include "subghz_audiovox_pro_oe3b.h"
#include <string.h>

bool subghz_audiovox_validate(uint64_t data, SubGhzAudiovoxSignal *signal)
{
    if ((data >> 25) != 0u)
        return false;
    const uint32_t aligned = (uint32_t)data << 7;
    uint8_t raw[4];
    for (uint8_t i = 0; i < 4u; i++)
        raw[i] = aligned >> (24u - 8u * i);
    if ((raw[2] & 0xAAu) != 0u || raw[2] == 0x55u)
        return false;
    const uint16_t id = (uint16_t)~((uint16_t)raw[0] << 8 | raw[1]);
    const uint8_t buttons = ~raw[2];
    uint8_t flags = 0;
    for (uint8_t i = 0; i < 4u; i++)
        flags |= ((buttons >> (2u * i)) & 1u) << i;
    if (id == 0u || id == 0xFFFFu || flags == 0u)
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->serial = id;
    signal->button = flags;
    return true;
}

static bool process(const SubGhzAudiovoxDecoder *decoder,
                    SubGhzAudiovoxSignal *signal)
{
    if (decoder->multiple_rows || decoder->overflow || decoder->count != 25u)
        return false;
    return subghz_audiovox_validate(decoder->data, signal);
}

void subghz_audiovox_init(SubGhzAudiovoxDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

bool subghz_audiovox_feed(SubGhzAudiovoxDecoder *decoder, bool level,
                          uint32_t duration, SubGhzAudiovoxSignal *signal)
{
    if (!level) {
        if (duration <= 1790u)
            return false;
        const bool found = process(decoder, signal);
        subghz_audiovox_init(decoder);
        return found;
    }
    if (duration <= 1131u) {
        if (decoder->count < 26u) {
            decoder->data = (decoder->data << 1) | (duration <= 670u);
            decoder->count++;
        } else {
            decoder->overflow = true;
        }
        return false;
    }
    if (decoder->count != 0u) {
        decoder->multiple_rows = true;
        decoder->data = 0;
        decoder->count = 0;
    }
    return false;
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || repetitions != 1u || params->bit_count != 25u)
        return 0;
    SubGhzAudiovoxSignal signal;
    if (!subghz_audiovox_validate(params->key_value, &signal))
        return 0;
    const uint32_t count = 3u * 26u;
    if (out && count > max_pairs)
        return 0;
    if (!out)
        return count;
    uint32_t pos = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        out[pos].high_us = 1368;
        out[pos++].low_us = 445;
        for (int8_t i = 24; i >= 0; i--) {
            out[pos].high_us = ((signal.data >> i) & 1u) ? 445u : 895u;
            out[pos++].low_us = i == 0 ? 2000u : 445u;
        }
    }
    return count;
}

uint32_t subghz_audiovox_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    return encode_internal(params, NULL, 0, repetitions);
}

uint32_t subghz_audiovox_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!out)
        return 0;
    return encode_internal(params, out, max_pairs, repetitions);
}
