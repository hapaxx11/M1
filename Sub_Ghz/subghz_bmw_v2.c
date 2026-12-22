/* See COPYING.txt for license details. */

/* BMW V2 codec adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_bmw_v2.h"
#include <string.h>

void subghz_bmw_v2_init(SubGhzBmwV2Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static bool try_emit(const SubGhzBmwV2Decoder *decoder, SubGhzBmwV2Signal *signal)
{
    if (decoder->decode_count_bit < 56u)
        return false;
    uint64_t data = decoder->decode_data;
    if (decoder->decode_count_bit > 56u)
        data >>= decoder->decode_count_bit - 56u;
    if (((data >> 48) & 0xFFu) != 0xCFu || (data & 0xFFu) != 0x3Au)
        return false;
    const uint32_t serial = (data >> 24) & 0xFFFFFFu;
    if (serial == 0u || serial == 0xFFFFFFu ||
        serial == 0x555555u || serial == 0xAAAAAAu)
        return false;
    signal->data = data & 0x00FFFFFFFFFFFFFFULL;
    signal->serial = serial;
    signal->counter = (data >> 8) & 0xFFFFu;
    return true;
}

static void start_gap(SubGhzBmwV2Decoder *decoder)
{
    decoder->step = BmwV2WaitGap;
    decoder->decode_data = 0;
    decoder->decode_count_bit = 0;
    decoder->te_last = 0;
}

static void add_bit(SubGhzBmwV2Decoder *decoder, bool level)
{
    decoder->decode_data = (decoder->decode_data << 1) | !level;
    decoder->decode_count_bit++;
}

bool subghz_bmw_v2_feed(SubGhzBmwV2Decoder *decoder, bool level,
                        uint32_t duration, SubGhzBmwV2Signal *signal)
{
    const uint32_t short_diff = duration > 500u ? duration - 500u : 500u - duration;
    const uint32_t long_diff = duration > 1000u ? duration - 1000u : 1000u - duration;
    const bool is_short = short_diff <= 150u;
    const bool is_long = long_diff <= 150u;
    switch (decoder->step) {
    case BmwV2Reset:
        if (!level && duration > 1700u)
            start_gap(decoder);
        return false;
    case BmwV2WaitGap:
        if (level) {
            if (is_short || is_long) {
                decoder->te_last = duration;
                decoder->step = BmwV2Manchester;
            } else {
                decoder->step = BmwV2Reset;
            }
        } else if (duration <= 1700u) {
            decoder->step = BmwV2Reset;
        }
        return false;
    case BmwV2Manchester:
        if (!is_short && !is_long) {
            const bool found = try_emit(decoder, signal);
            decoder->step = BmwV2Reset;
            if (!level && duration > 1700u)
                start_gap(decoder);
            return found;
        }
        if (is_short) {
            if (decoder->te_last == 0u) {
                decoder->te_last = duration;
            } else {
                add_bit(decoder, level);
                decoder->te_last = 0;
            }
        } else {
            add_bit(decoder, level);
            decoder->te_last = decoder->te_last != 0u ? 500u : 0u;
        }
        if (decoder->decode_count_bit > 64u) {
            const bool found = try_emit(decoder, signal);
            decoder->step = BmwV2Reset;
            return found;
        }
        return false;
    default:
        subghz_bmw_v2_init(decoder);
        return false;
    }
}
