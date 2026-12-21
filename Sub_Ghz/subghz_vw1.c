/* See COPYING.txt for license details. */

/* VW-1 codec adapted from KAT (BSD-3-Clause). */

#include "subghz_vw1.h"
#include <string.h>

static uint32_t tick(uint32_t state)
{
    state <<= 1;
    if (state & 0x1000000u)
        state ^= 0x1000087u;
    return state & 0xFFFFFFu;
}

static uint32_t step_state(uint32_t state)
{
    for (uint8_t i = 0; i < 23u; i++)
        state = tick(state);
    return state;
}

static bool parse(uint64_t frame, SubGhzVw1Signal *signal)
{
    const uint32_t state = (frame >> 32) & 0xFFFFFFu;
    const uint8_t button = (frame >> 56) & 0x0Fu;
    if (state == 0u || (button != 1u && button != 2u))
        return false;
    const uint8_t mask = ((frame >> 32) ^ (frame >> 40) ^ (frame >> 48)) & 0xFFu;
    memset(signal, 0, sizeof(*signal));
    signal->data = frame;
    signal->state = state;
    signal->button = button;
    signal->serial = ((uint32_t)((frame & 0xFFu) ^ mask) << 24) |
        ((uint32_t)(((frame >> 8) & 0xFFu) ^ mask) << 16) |
        ((uint32_t)(((frame >> 16) & 0xFFu) ^ mask) << 8) |
        (((frame >> 24) & 0xFFu) ^ mask);
    return true;
}

static uint64_t build(uint32_t uid, uint32_t state, uint8_t button)
{
    const uint8_t mask = (state ^ (state >> 8) ^ (state >> 16)) & 0xFFu;
    uint64_t frame = 0;
    const uint8_t bytes[7] = {
        (uid >> 24) ^ mask, (uid >> 16) ^ mask, (uid >> 8) ^ mask, uid ^ mask,
        state, state >> 8, state >> 16,
    };
    for (uint8_t i = 0; i < 7u; i++)
        frame |= (uint64_t)bytes[i] << (8u * i);
    return frame | ((uint64_t)(button & 0x0Fu) << 56);
}

uint64_t subghz_vw1_next_key(uint64_t data, uint8_t command, bool *valid)
{
    SubGhzVw1Signal signal;
    *valid = parse(data, &signal);
    if (!*valid)
        return 0;
    const uint8_t button = command == 1u ? 2u : command == 2u ? 1u : signal.button;
    return build(signal.serial, step_state(signal.state), button);
}

static bool short_pulse(uint32_t duration)
{
    return duration >= 250u && duration <= 750u;
}

static bool long_pulse(uint32_t duration)
{
    return duration >= 751u && duration <= 1250u;
}

static bool start_pulse(uint32_t duration)
{
    return duration >= 1251u && duration <= 2200u;
}

static void restart(SubGhzVw1Decoder *decoder, bool level, uint32_t duration)
{
    decoder->step = level && start_pulse(duration) ? 1u : 0u;
}

void subghz_vw1_init(SubGhzVw1Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

bool subghz_vw1_feed(SubGhzVw1Decoder *decoder, bool level,
                     uint32_t duration, SubGhzVw1Signal *signal)
{
    switch (decoder->step) {
    case 0:
        if (level && start_pulse(duration))
            decoder->step = 1;
        break;
    case 1:
        if (!level && start_pulse(duration)) {
            decoder->step = 2;
            decoder->frame = 0;
            decoder->count = 0;
        } else {
            restart(decoder, level, duration);
        }
        break;
    case 2:
        if (level && short_pulse(duration)) {
            decoder->high_long = false;
            decoder->step = 3;
        } else if (level && long_pulse(duration)) {
            decoder->high_long = true;
            decoder->step = 3;
        } else {
            restart(decoder, level, duration);
        }
        break;
    case 3:
        if (!level && !decoder->high_long && long_pulse(duration)) {
            decoder->step = 2;
        } else if (!level && decoder->high_long && short_pulse(duration)) {
            decoder->frame |= 1ULL << decoder->count;
            decoder->step = 2;
        } else {
            restart(decoder, level, duration);
            break;
        }
        decoder->count++;
        if (decoder->count == 60u)
            decoder->step = 4;
        break;
    case 4:
        if (level && (long_pulse(duration) || start_pulse(duration)))
            decoder->step = 5;
        else
            restart(decoder, level, duration);
        break;
    default:
        if (!level && duration >= 2500u) {
            decoder->step = 0;
            return parse(decoder->frame, signal);
        }
        restart(decoder, level, duration);
        break;
    }
    return false;
}

bool subghz_vw1_flush(SubGhzVw1Decoder *decoder, SubGhzVw1Signal *signal)
{
    const bool done = decoder->step == 5u;
    decoder->step = 0;
    return done && parse(decoder->frame, signal);
}

uint32_t subghz_vw1_required_pairs(const SubGhzKeyParams *params,
                                   uint8_t repetitions)
{
    bool valid = false;
    if (params && params->bit_count == 60u && repetitions == 1u)
        (void)subghz_vw1_next_key(params->key_value, params->btn, &valid);
    return valid ? 186u : 0u;
}

uint32_t subghz_vw1_encode(const SubGhzKeyParams *params,
                           SubGhzRawPair *out, uint32_t max_pairs,
                           uint8_t repetitions)
{
    if (!out || subghz_vw1_required_pairs(params, repetitions) == 0u || max_pairs < 186u)
        return 0;
    bool valid;
    const uint64_t frame = subghz_vw1_next_key(params->key_value, params->btn, &valid);
    uint32_t index = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        out[index].high_us = 1500;
        out[index++].low_us = 1500;
        for (uint8_t i = 0; i < 60u; i++) {
            const bool one = ((frame >> i) & 1u) != 0u;
            out[index].high_us = one ? 1000 : 500;
            out[index++].low_us = one ? 500 : 1000;
        }
        out[index].high_us = 1000;
        out[index++].low_us = copy == 2u ? 100000u : 10000u;
    }
    return index;
}
