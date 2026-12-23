/* See COPYING.txt for license details. */

#include "subghz_x10_encoder.h"
#include <string.h>

static bool x10_name_is(const char *name, const char *expected)
{
    if (!name)
        return false;
    while (*name && *expected) {
        char a = *name++;
        char b = *expected++;
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b)
            return false;
    }
    return *name == '\0' && *expected == '\0';
}

static uint32_t x10_encode_internal(const SubGhzKeyParams *params,
                                    SubGhzRawPair *out, uint32_t max_pairs,
                                    uint8_t repetitions)
{
    if (!params || repetitions != 1u)
        return 0u;
    const bool cm17a = x10_name_is(params->protocol, "FireCracker");
    if (!cm17a && !x10_name_is(params->protocol, "X10"))
        return 0u;
    const uint32_t bits = cm17a ? 40u : 32u;
    if (params->bit_count != bits)
        return 0u;
    if (cm17a) {
        if (((params->key_value >> 24) & 0xFFFFu) != 0xD5AAu ||
            (params->key_value & 0xFFu) != 0xADu)
            return 0u;
    } else {
        const uint64_t data = params->key_value;
        if ((((data >> 24) ^ (data >> 16)) & 0xFFu) != 0xFFu ||
            (((data >> 8) ^ data) & 0xFFu) != 0xFFu)
            return 0u;
    }

    const uint32_t te = cm17a ? 562u : 600u;
    const uint32_t te_long = cm17a ? 1688u : 1800u;
    const uint32_t per_frame = bits + 2u;
    const uint32_t count = per_frame * 3u;
    if (!out)
        return count;
    if (count > max_pairs)
        return 0u;
    uint32_t pos = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        out[pos].high_us = te * 16u;
        out[pos++].low_us = te * 8u;
        for (int8_t bit = (int8_t)bits - 1; bit >= 0; bit--) {
            out[pos].high_us = te;
            out[pos++].low_us = ((params->key_value >> bit) & 1u)
                ? te_long : te;
        }
        out[pos].high_us = te;
        out[pos++].low_us = te * 72u;
    }
    return count;
}

uint32_t subghz_x10_required_pairs(const SubGhzKeyParams *params,
                                   uint8_t repetitions)
{
    return x10_encode_internal(params, NULL, 0u, repetitions);
}

uint32_t subghz_x10_encode(const SubGhzKeyParams *params,
                           SubGhzRawPair *out, uint32_t max_pairs,
                           uint8_t repetitions)
{
    if (!out)
        return 0u;
    return x10_encode_internal(params, out, max_pairs, repetitions);
}
