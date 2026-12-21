/* See COPYING.txt for license details. */

/* Renault V2 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_renault_v2.h"

#define RENAULT_V2_SHORT 230u
#define RENAULT_V2_LONG 460u
#define RENAULT_V2_DELTA 60u
#define RENAULT_V2_SYNC 0x71EAu

static bool timing_match(uint32_t duration, uint32_t expected)
{
    return duration + RENAULT_V2_DELTA >= expected &&
           duration <= expected + RENAULT_V2_DELTA;
}

void subghz_renault_v2_init(SubGhzRenaultV2Decoder *decoder)
{
    decoder->count = 0;
    decoder->active = false;
    decoder->half_bit = false;
}

static bool process(const SubGhzRenaultV2Decoder *decoder,
                    SubGhzRenaultV2Signal *signal)
{
    const uint8_t count = decoder->count;
    if (count < 60u)
        return false;
    for (uint8_t start = 0; start <= count - 60u; start++) {
        bool match = true;
        for (uint8_t i = 0; i < 16u; i++) {
            if (decoder->bits[start + i] != ((RENAULT_V2_SYNC >> (15u - i)) & 1u)) {
                match = false;
                break;
            }
        }
        if (!match)
            continue;
        const uint8_t frame_bits = count - start;
        if (frame_bits < 82u || frame_bits > 86u)
            return false;
        uint64_t data = 0;
        uint32_t tail = 0;
        for (uint8_t i = 0; i < 64u; i++)
            data = (data << 1) | decoder->bits[start + i];
        for (uint8_t i = 64u; i < 82u; i++)
            tail = (tail << 1) | decoder->bits[start + i];
        signal->data = data;
        signal->tail = tail;
        return true;
    }
    return false;
}

static bool finish(SubGhzRenaultV2Decoder *decoder, SubGhzRenaultV2Signal *signal)
{
    const bool found = process(decoder, signal);
    subghz_renault_v2_init(decoder);
    return found;
}

bool subghz_renault_v2_feed(SubGhzRenaultV2Decoder *decoder, bool level,
                            uint32_t duration, SubGhzRenaultV2Signal *signal)
{
    if (!decoder->active) {
        if (timing_match(duration, RENAULT_V2_SHORT)) {
            decoder->active = true;
            decoder->half_bit = true;
        }
        return false;
    }
    if (decoder->count >= 190u)
        return finish(decoder, signal);
    if (timing_match(duration, RENAULT_V2_LONG)) {
        if (decoder->half_bit)
            return finish(decoder, signal);
        decoder->bits[decoder->count++] = level;
    } else if (timing_match(duration, RENAULT_V2_SHORT)) {
        if (decoder->half_bit) {
            decoder->bits[decoder->count++] = level;
            decoder->half_bit = false;
        } else {
            decoder->half_bit = true;
        }
    } else {
        return finish(decoder, signal);
    }
    return false;
}
