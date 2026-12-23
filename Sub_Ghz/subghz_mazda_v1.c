/* See COPYING.txt for license details. */

/* Mazda V1 codec adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_mazda_v1.h"
#include "subghz_mazda_v2.h"
#include <string.h>

void subghz_mazda_v1_init(SubGhzMazdaV1Decoder *decoder)
{
    decoder->last_pos = -32767;
    decoder->count = 0;
    decoder->collecting = false;
    decoder->half = false;
}

static bool frame_bit(const SubGhzMazdaV1Decoder *decoder, uint16_t start,
                      uint8_t index, bool polarity)
{
    return (decoder->bits[start + index] ^ polarity) != 0u;
}

static bool try_at(SubGhzMazdaV1Decoder *decoder, uint16_t start, bool polarity,
                   SubGhzMazdaV1Signal *signal)
{
    if (start + 71u > decoder->count)
        return false;
    static const uint8_t sync[8] = {1, 1, 1, 0, 1, 1, 0, 0};
    for (uint8_t i = 0; i < 8u; i++) {
        if (frame_bit(decoder, start, i, polarity) != sync[i])
            return false;
    }
    uint8_t button = 0;
    for (uint8_t i = 8u; i < 16u; i++)
        button = (button << 1) | frame_bit(decoder, start, i, polarity);
    const uint8_t button7 = button & 0x7Fu;
    if (button7 != 0x06u && button7 != 0x0Au && button7 != 0x0Eu && button7 != 0x26u)
        return false;
    if (!frame_bit(decoder, start, 70, polarity))
        return false;
    const bool marker = frame_bit(decoder, start, 18, polarity) &&
        !frame_bit(decoder, start, 19, polarity) &&
        !frame_bit(decoder, start, 20, polarity) &&
        !frame_bit(decoder, start, 21, polarity);
    if (marker && frame_bit(decoder, start, 37, polarity))
        return false;
    if (polarity) {
        for (uint8_t i = 0; i < 71u; i++)
            decoder->bits[start + i] ^= 1u;
    }
    uint64_t data = 0;
    uint8_t tail = 0;
    uint64_t payload = 0;
    for (uint8_t i = 0; i < 71u; i++) {
        const bool bit = decoder->bits[start + i] != 0u;
        if (i < 64u)
            data = (data << 1) | bit;
        else
            tail = (tail << 1) | bit;
        if (i >= 8u)
            payload = (payload << 1) | bit;
    }
    memset(signal, 0, sizeof(*signal));
    signal->button = button;
    if (button7 == 0x06u || button7 == 0x0Au || button7 == 0x0Eu) {
        signal->mazda_v2 = true;
        signal->data = payload << 1;
        signal->bit_count = 63;
        signal->counter = (signal->data >> 19) & 0xFFu;
        return true;
    }
    signal->data = data;
    signal->tail = tail;
    signal->bit_count = 71;
    signal->serial = (data >> 42) & 0x3Fu;
    const bool b53 = (data >> 10) & 1u;
    const bool b52 = (data >> 11) & 1u;
    const bool b51 = (data >> 12) & 1u;
    const bool b50 = (data >> 13) & 1u;
    const bool b49 = (data >> 14) & 1u;
    signal->counter = ((b53 ^ b49) << 4) | (b50 << 3) | (b51 << 2) |
                      (b52 << 1) | b53;
    return true;
}

static bool streaming(SubGhzMazdaV1Decoder *decoder, SubGhzMazdaV1Signal *signal)
{
    if (decoder->count < 71u)
        return false;
    const uint16_t start = decoder->count - 71u;
    if (decoder->last_pos >= 0 && (int32_t)start < (int32_t)decoder->last_pos + 142)
        return false;
    for (uint8_t polarity = 0; polarity < 2u; polarity++) {
        if (try_at(decoder, start, polarity, signal)) {
            decoder->last_pos = start;
            return true;
        }
    }
    return false;
}

static bool finish(SubGhzMazdaV1Decoder *decoder, SubGhzMazdaV1Signal *signal)
{
    if (decoder->count >= 71u) {
        for (uint16_t start = 0; start <= decoder->count - 71u; start++) {
            if (decoder->last_pos >= 0 && (int32_t)start < (int32_t)decoder->last_pos + 142)
                continue;
            for (uint8_t polarity = 0; polarity < 2u; polarity++) {
                if (try_at(decoder, start, polarity, signal)) {
                    decoder->last_pos = start;
                    decoder->collecting = false;
                    return true;
                }
            }
        }
    }
    decoder->collecting = false;
    return false;
}

bool subghz_mazda_v1_feed(SubGhzMazdaV1Decoder *decoder, bool level,
                          uint32_t duration, SubGhzMazdaV1Signal *signal)
{
    const uint32_t short_diff = duration > 505u ? duration - 505u : 505u - duration;
    const uint32_t long_diff = duration > 1010u ? duration - 1010u : 1010u - duration;
    const bool short_pulse = short_diff <= 200u;
    const bool long_pulse = long_diff <= 200u;
    if (!decoder->collecting) {
        if (short_pulse) {
            decoder->collecting = true;
            decoder->count = 0;
            decoder->last_pos = -32767;
            decoder->half = true;
        }
        return false;
    }
    if (decoder->count >= 380u)
        return finish(decoder, signal);
    bool added = false;
    if (long_pulse) {
        if (decoder->count < sizeof(decoder->bits)) {
            decoder->bits[decoder->count++] = level;
            added = true;
        }
        decoder->half = false;
    } else if (short_pulse) {
        if (decoder->half) {
            if (decoder->count < sizeof(decoder->bits)) {
                decoder->bits[decoder->count++] = level;
                added = true;
            }
            decoder->half = false;
        } else {
            decoder->half = true;
        }
    } else {
        return finish(decoder, signal);
    }
    return added && streaming(decoder, signal);
}

static bool replay_params(const SubGhzKeyParams *params, SubGhzKeyParams *replay)
{
    if (!params || params->bit_count != 71u || (params->key_value >> 56) != 0xECu ||
        !params->key2_present || params->key2 >= 128u)
        return false;
    *replay = *params;
    replay->bit_count = 63;
    replay->key_value = (((params->key_value & 0x00FFFFFFFFFFFFFFULL) << 7) |
                         params->key2) << 1;
    return true;
}

uint32_t subghz_mazda_v1_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    SubGhzKeyParams replay;
    return replay_params(params, &replay)
        ? subghz_mazda_v2_replay_required_pairs(&replay, repetitions) : 0u;
}

uint32_t subghz_mazda_v1_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    SubGhzKeyParams replay;
    if (!out || !replay_params(params, &replay))
        return 0;
    return subghz_mazda_v2_replay_encode(&replay, out, max_pairs, repetitions);
}
