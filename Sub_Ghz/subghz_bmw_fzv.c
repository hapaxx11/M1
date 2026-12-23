/* See COPYING.txt for license details. */

/* BMW FZV codec adapted from KAT (BSD-3-Clause). */

#include "subghz_bmw_fzv.h"
#include "subghz_manchester_row.h"
#include <string.h>

void subghz_bmw_fzv_init(SubGhzBmwFzvDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static bool confirm(SubGhzBmwFzvDecoder *decoder, uint64_t data,
                    SubGhzBmwFzvSignal *signal)
{
    if (decoder->reported_valid && decoder->reported == data)
        return false;
    if (decoder->pending_valid && decoder->pending == data) {
        decoder->pending_valid = false;
        decoder->reported = data;
        decoder->reported_valid = true;
        signal->data = data;
        signal->serial = (data >> 8) & 0xFFu;
        return true;
    }
    decoder->pending = data;
    decoder->pending_valid = true;
    return false;
}

static bool process(SubGhzBmwFzvDecoder *decoder, SubGhzBmwFzvSignal *signal)
{
    const uint16_t count = decoder->half_bit_count;
    decoder->half_bit_count = 0;
    if (count < 120u)
        return false;
    uint8_t bits[300];
    uint16_t bit_count = 0;
    uint16_t pos = 0;
    while (pos + 1u < count && bit_count < sizeof(bits)) {
        const uint8_t first = decoder->half_bits[pos];
        const uint8_t second = decoder->half_bits[pos + 1u];
        if (first == second) {
            pos++;
            continue;
        }
        bits[bit_count++] = first == 0u && second != 0u;
        pos += 2u;
    }
    for (uint16_t start = 0; start + 64u <= bit_count; start++) {
        static const uint8_t sync[8] = {0, 0, 1, 1, 0, 0, 0, 0};
        if (memcmp(bits + start, sync, sizeof(sync)) != 0)
            continue;
        uint64_t data = 0;
        for (uint8_t i = 0; i < 64u; i++)
            data = (data << 1) | bits[start + i];
        return confirm(decoder, data, signal);
    }
    return false;
}

bool subghz_bmw_fzv_feed(SubGhzBmwFzvDecoder *decoder, bool level,
                         uint32_t duration, SubGhzBmwFzvSignal *signal)
{
    uint8_t count;
    if (duration >= 320u && duration <= 700u)
        count = 1;
    else if (duration >= 800u && duration <= 1230u)
        count = 2;
    else
        return process(decoder, signal);
    for (uint8_t i = 0; i < count; i++) {
        if (decoder->half_bit_count < sizeof(decoder->half_bits))
            decoder->half_bits[decoder->half_bit_count++] = level;
    }
    if (decoder->half_bit_count >= 300u)
        return process(decoder, signal);
    return false;
}

uint32_t subghz_bmw_fzv_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions)
{
    if (!params || params->bit_count != 64u ||
        (params->key_value >> 56) != 0x30u || repetitions < 2u)
        return 0u;
    return subghz_differential_row_required_pairs(params->key_value, 16u,
                                                  500u, 2470u, repetitions);
}

uint32_t subghz_bmw_fzv_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions)
{
    const uint32_t required = subghz_bmw_fzv_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return subghz_differential_row_encode(params->key_value, 16u, 500u, 2470u,
                                          out, max_pairs, repetitions);
}
