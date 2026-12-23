/* See COPYING.txt for license details. */

/* Nissan V0 codec adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_nissan_v0.h"
#include "subghz_manchester_row.h"
#include <string.h>

void subghz_nissan_v0_init(SubGhzNissanV0Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static bool process(SubGhzNissanV0Decoder *decoder, SubGhzNissanV0Signal *signal)
{
    const uint16_t count = decoder->half_bit_count;
    decoder->half_bit_count = 0;
    if (count < 140u)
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
    static const uint8_t sync[6] = {1, 1, 0, 0, 0, 1};
    static const uint8_t mark[6] = {0, 0, 0, 0, 1, 0};
    for (uint16_t start = 0; start + 64u <= bit_count; start++) {
        if (memcmp(bits + start, sync, sizeof(sync)) != 0 ||
            memcmp(bits + start + 48u, mark, sizeof(mark)) != 0)
            continue;
        uint64_t data = 0;
        for (uint8_t i = 0; i < 64u; i++)
            data = (data << 1) | bits[start + i];
        if (decoder->has_last && decoder->last_data == data)
            return false;
        decoder->last_data = data;
        decoder->has_last = true;
        signal->data = data;
        return true;
    }
    return false;
}

bool subghz_nissan_v0_feed(SubGhzNissanV0Decoder *decoder, bool level,
                           uint32_t duration, SubGhzNissanV0Signal *signal)
{
    uint8_t count;
    if (duration >= 320u && duration <= 700u)
        count = 1;
    else if (duration >= 800u && duration <= 1230u)
        count = 2;
    else if (duration >= 1300u && duration <= 1730u)
        count = 3;
    else if (duration >= 1800u && duration <= 2350u)
        count = 4;
    else
        return process(decoder, signal);
    for (uint8_t i = 0; i < count; i++) {
        if (decoder->half_bit_count < sizeof(decoder->half_bits))
            decoder->half_bits[decoder->half_bit_count++] = level;
    }
    if (decoder->half_bit_count >= 380u)
        return process(decoder, signal);
    return false;
}

uint32_t subghz_nissan_v0_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions)
{
    if (!params || params->bit_count != 64u || repetitions == 0u ||
        (params->key_value & 0xFC00000000000000ULL) != 0xC400000000000000ULL ||
        (params->key_value & 0xFC00ULL) != 0x0800ULL)
        return 0u;
    return subghz_differential_row_required_pairs(params->key_value, 24u,
                                                  500u, 6000u, repetitions);
}

uint32_t subghz_nissan_v0_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions)
{
    const uint32_t required = subghz_nissan_v0_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return subghz_differential_row_encode(params->key_value, 24u, 500u, 6000u,
                                          out, max_pairs, repetitions);
}
