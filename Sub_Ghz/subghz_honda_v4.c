/* See COPYING.txt for license details. */

/* Honda V4 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_honda_v4.h"

static bool near(uint32_t duration, uint32_t expected, uint32_t tolerance)
{
    const uint32_t diff = duration > expected ? duration - expected : expected - duration;
    return diff < tolerance;
}

void subghz_honda_v4_init(SubGhzHondaV4Decoder *decoder)
{
    decoder->data = 0;
    decoder->last_low = 0;
    decoder->count = 0;
    decoder->preamble = 0;
    decoder->step = 0;
}

static bool publish(const SubGhzHondaV4Decoder *decoder, SubGhzHondaV4Signal *signal)
{
    const uint8_t button = decoder->data >> 24;
    if (decoder->count < 48u || (uint8_t)(decoder->data >> 16) != (uint8_t)(0xFFu - button))
        return false;
    signal->data = decoder->data;
    signal->serial = (decoder->data >> 32) & 0x7FFFFu;
    signal->button = button;
    signal->counter = decoder->data;
    return true;
}

bool subghz_honda_v4_feed(SubGhzHondaV4Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV4Signal *signal)
{
    const bool preamble = near(duration, 1500u, 300u);
    const bool data_width = near(duration, 750u, 200u) || near(duration, 1100u, 200u);
    bool found = false;
    switch (decoder->step) {
    case 0:
        if (!level && preamble) {
            decoder->preamble = 0;
            decoder->data = 0;
            decoder->count = 0;
            decoder->step = 1;
        }
        break;
    case 1:
        if (level && preamble) {
            decoder->preamble++;
            decoder->step = 2;
        } else {
            decoder->step = 0;
        }
        break;
    case 2:
        if (!level && preamble) {
            decoder->step = 1;
        } else if (!level && decoder->preamble >= 3u && data_width) {
            decoder->last_low = duration;
            decoder->data = 0;
            decoder->count = 0;
            decoder->step = 3;
        } else {
            decoder->step = 0;
        }
        break;
    case 3:
        if (level) {
            decoder->data = (decoder->data << 1) |
                            (near(decoder->last_low, 1100u, 200u) ? 1u : 0u);
            decoder->count++;
            if (decoder->count >= 51u) {
                found = publish(decoder, signal);
                decoder->step = 0;
            } else {
                decoder->step = 4;
            }
        } else {
            decoder->step = 0;
        }
        break;
    case 4:
        if (!level && data_width) {
            decoder->last_low = duration;
            decoder->step = 3;
        } else if (!level && preamble) {
            found = publish(decoder, signal);
            decoder->preamble = 0;
            decoder->data = 0;
            decoder->count = 0;
            decoder->step = 1;
        } else {
            if (!level)
                found = publish(decoder, signal);
            decoder->step = 0;
        }
        break;
    default:
        decoder->step = 0;
        break;
    }
    return found;
}
