/* See COPYING.txt for license details. */

/* BMW CAS3 PPM codec adapted from KAT/FoxFW (BSD-3-Clause/GPL-3.0). */

#include "subghz_bmw_cas3.h"
#include <string.h>

void subghz_bmw_cas3_init(SubGhzBmwCas3Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

void subghz_bmw_cas3_reset(SubGhzBmwCas3Decoder *decoder)
{
    if (decoder->just_emitted) {
        decoder->just_emitted = false;
        return;
    }
    decoder->step = BmwCas3Sync;
    decoder->sync_count = 0;
    decoder->bit_count = 0;
}

static bool finish(SubGhzBmwCas3Decoder *decoder, SubGhzBmwCas3Signal *signal)
{
    if (decoder->bit_count < 64u) {
        decoder->bit_count = 0;
        return false;
    }
    memset(signal, 0, sizeof(*signal));
    for (uint8_t i = 0; i < decoder->bit_count; i++) {
        const uint8_t bit = (decoder->bits[i >> 3] >> (7u - (i & 7u))) & 1u;
        if (i < 64u)
            signal->data = (signal->data << 1) | bit;
        else
            signal->key2 = (signal->key2 << 1) | bit;
    }
    signal->serial = signal->data >> 32;
    signal->bit_count = decoder->bit_count;
    decoder->bit_count = 0;
    return true;
}

static void resync(SubGhzBmwCas3Decoder *decoder, uint32_t duration)
{
    decoder->step = BmwCas3Sync;
    decoder->sync_count = duration >= 10000u;
}

bool subghz_bmw_cas3_feed(SubGhzBmwCas3Decoder *decoder, bool level,
                          uint32_t duration, SubGhzBmwCas3Signal *signal)
{
    decoder->just_emitted = false;
    bool found = false;
    switch (decoder->step) {
    case BmwCas3Sync:
        if (duration >= 10000u) {
            decoder->sync_count++;
            if (decoder->sync_count >= 2u) {
                decoder->step = BmwCas3Mark;
                decoder->bit_count = 0;
                memset(decoder->bits, 0, sizeof(decoder->bits));
            }
        } else {
            decoder->sync_count = 0;
        }
        break;
    case BmwCas3Mark:
        if (level && duration >= 100u && duration <= 400u) {
            decoder->step = BmwCas3Space;
        } else {
            found = finish(decoder, signal);
            resync(decoder, duration);
        }
        break;
    case BmwCas3Space: {
        bool bit;
        if (!level && duration >= 300u && duration <= 700u)
            bit = false;
        else if (!level && duration >= 1050u && duration <= 1950u)
            bit = true;
        else {
            found = finish(decoder, signal);
            resync(decoder, duration);
            break;
        }
        if (bit)
            decoder->bits[decoder->bit_count >> 3] |= 0x80u >> (decoder->bit_count & 7u);
        decoder->bit_count++;
        if (decoder->bit_count >= 128u) {
            found = finish(decoder, signal);
            decoder->step = BmwCas3Sync;
            decoder->sync_count = 0;
        } else {
            decoder->step = BmwCas3Mark;
        }
        break;
    }
    default:
        subghz_bmw_cas3_init(decoder);
        break;
    }
    decoder->just_emitted = found;
    return found;
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || repetitions != 1u || params->bit_count < 64u ||
        params->bit_count > 128u ||
        (params->bit_count > 64u && !params->key2_present))
        return 0;
    const uint32_t count = 3u * (params->bit_count + 2u);
    if (out && count > max_pairs)
        return 0;
    if (!out)
        return count;
    uint32_t pos = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        out[pos].high_us = 25000;
        out[pos++].low_us = 20000;
        for (uint8_t i = 0; i < params->bit_count; i++) {
            const bool bit = i < 64u
                ? ((params->key_value >> (63u - i)) & 1u) != 0u
                : ((params->key2 >> (params->bit_count - 1u - i)) & 1u) != 0u;
            out[pos].high_us = 250;
            out[pos++].low_us = bit ? 1500 : 500;
        }
        out[pos].high_us = 75000;
        out[pos++].low_us = 30000;
    }
    return count;
}

uint32_t subghz_bmw_cas3_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    return encode_internal(params, NULL, 0, repetitions);
}

uint32_t subghz_bmw_cas3_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!out)
        return 0;
    return encode_internal(params, out, max_pairs, repetitions);
}
