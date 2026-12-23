/* See COPYING.txt for license details. */

/* Astrostart 2000 codec adapted from KAT/rtl_433/FoxFW (BSD-3-Clause). */

#include "subghz_astrostart_2000.h"
#include <string.h>

bool subghz_astrostart_validate(uint64_t data, SubGhzAstrostartSignal *signal)
{
    if ((data >> 52) != 0u)
        return false;
    uint8_t raw[7];
    const uint64_t aligned = data << 4;
    for (uint8_t i = 0; i < sizeof(raw); i++)
        raw[i] = aligned >> (48u - 8u * i);
    if (raw[0] != (uint8_t)~raw[1])
        return false;
    uint8_t checksum = 0;
    for (uint8_t i = 2; i < 6u; i++)
        checksum = (checksum + (raw[i] >> 4) + (raw[i] & 0x0Fu)) & 0x0Fu;
    if (raw[6] >> 4 != checksum)
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->serial = ((uint32_t)raw[2] << 24) | ((uint32_t)raw[3] << 16) |
                     ((uint32_t)raw[4] << 8) | raw[5];
    signal->button = raw[0];
    return true;
}

static void add_bit(SubGhzAstrostartDecoder *decoder, bool bit)
{
    if (decoder->count < sizeof(decoder->bits))
        decoder->bits[decoder->count] = bit;
    else
        decoder->overflow = true;
    decoder->count++;
}

static bool process(const SubGhzAstrostartDecoder *decoder,
                    SubGhzAstrostartSignal *signal)
{
    if (decoder->multiple_rows || decoder->overflow || decoder->count != 52u)
        return false;
    uint64_t data = 0;
    for (uint8_t i = 0; i < 52u; i++)
        data = (data << 1) | decoder->bits[i];
    return subghz_astrostart_validate(data, signal);
}

void subghz_astrostart_init(SubGhzAstrostartDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

bool subghz_astrostart_feed(SubGhzAstrostartDecoder *decoder, bool level,
                            uint32_t duration, SubGhzAstrostartSignal *signal)
{
    if (level)
        return false;
    if (duration > 246u && duration < 406u)
        add_bit(decoder, false);
    else if (duration > 446u && duration < 606u)
        add_bit(decoder, true);
    else if (duration < 541u) {
        decoder->multiple_rows = true;
        decoder->count = 0;
    }
    if (duration < 541u)
        return false;
    const bool found = process(decoder, signal);
    subghz_astrostart_init(decoder);
    return found;
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || repetitions != 1u || params->bit_count != 52u)
        return 0;
    SubGhzAstrostartSignal signal;
    if (!subghz_astrostart_validate(params->key_value, &signal))
        return 0;
    const uint32_t count = 3u * 53u;
    if (out && count > max_pairs)
        return 0;
    if (!out)
        return count;
    uint32_t pos = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        for (int8_t i = 51; i >= 0; i--) {
            out[pos].high_us = 326;
            out[pos++].low_us = ((signal.data >> i) & 1u) ? 526u : 326u;
        }
        out[pos].high_us = 326;
        out[pos++].low_us = 2000;
    }
    return count;
}

uint32_t subghz_astrostart_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions)
{
    return encode_internal(params, NULL, 0, repetitions);
}

uint32_t subghz_astrostart_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions)
{
    if (!out)
        return 0;
    return encode_internal(params, out, max_pairs, repetitions);
}
