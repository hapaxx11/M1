/* See COPYING.txt for license details. */

/* Fiat Ducato V0 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_ducato_v0.h"
#include "subghz_manchester_row.h"

static bool near(uint32_t duration, uint32_t expected)
{
    const uint32_t diff = duration > expected ? duration - expected : expected - duration;
    return diff <= 99u;
}

static void clear_frame(SubGhzDucatoV0Decoder *decoder)
{
    decoder->data = 0;
    decoder->crc = 0;
    decoder->count = 0;
    decoder->manchester = 1;
}

void subghz_ducato_v0_init(SubGhzDucatoV0Decoder *decoder)
{
    decoder->preamble_count = 0;
    decoder->step = 0;
    clear_frame(decoder);
}

static bool crc_valid(uint64_t key, uint8_t crc)
{
    const uint8_t acc = ((uint8_t)(key >> 56) & 0xB3u) ^
                        ((uint8_t)(key >> 48) & 0x80u) ^
                        ((uint8_t)(key >> 40) & 0x83u) ^
                        ((uint8_t)(key >> 32) & 0x22u) ^
                        ((uint8_t)(key >> 16) & 0x73u);
    return (crc & 1u) == (uint8_t)__builtin_parity(acc);
}

static bool finish(SubGhzDucatoV0Decoder *decoder, SubGhzDucatoV0Signal *signal)
{
    const uint32_t serial = ((uint32_t)decoder->data >> 8) & 0xFFFFFFu;
    const bool valid = serial != 0u && serial != 0xFFFFFFu &&
                       serial != 0x555555u && serial != 0xAAAAAAu;
    if (valid) {
        signal->data = decoder->data;
        signal->serial = serial;
        signal->button = decoder->data;
        signal->crc = decoder->crc;
        signal->crc_valid = crc_valid(decoder->data, decoder->crc);
    }
    subghz_ducato_v0_init(decoder);
    return valid;
}

bool subghz_ducato_v0_feed(SubGhzDucatoV0Decoder *decoder, bool level,
                           uint32_t duration, SubGhzDucatoV0Signal *signal)
{
    const bool short_pulse = near(duration, 200u);
    if (decoder->step == 0u) {
        if (level && short_pulse) {
            decoder->step = 1;
            decoder->preamble_count = 1;
            clear_frame(decoder);
        }
        return false;
    }
    if (decoder->step == 1u) {
        if (short_pulse) {
            decoder->preamble_count++;
        } else if (near(duration, 800u)) {
            if (decoder->preamble_count >= 120u) {
                decoder->step = 2;
                clear_frame(decoder);
            } else {
                decoder->step = 0;
            }
            decoder->preamble_count = 0;
        } else {
            decoder->step = 0;
            decoder->preamble_count = 0;
        }
        return false;
    }
    uint8_t event;
    if (short_pulse)
        event = level ? 0u : 2u;
    else if (near(duration, 400u))
        event = level ? 4u : 6u;
    else
        return false;
    static const uint8_t table[4] = {0x01, 0x91, 0x9B, 0xFB};
    const uint8_t state = decoder->manchester;
    if (state >= 4u) {
        decoder->manchester = 1;
        return false;
    }
    const uint8_t next = (table[state] >> event) & 3u;
    if (next == state)
        return false;
    decoder->manchester = next;
    if (next != 1u && next != 2u)
        return false;
    const bool bit = next == 1u;
    if (decoder->count < 64u)
        decoder->data = (decoder->data << 1) | bit;
    else
        decoder->crc = (decoder->crc << 1) | bit;
    decoder->count++;
    return decoder->count == 71u ? finish(decoder, signal) : false;
}

static bool ducato_valid(const SubGhzKeyParams *params)
{
    if (!params || params->bit_count != 71u || !params->key2_present ||
        params->key2 > 0x7Fu)
        return false;
    const uint32_t serial = (params->key_value >> 8) & 0xFFFFFFu;
    return serial != 0u && serial != 0xFFFFFFu &&
           serial != 0x555555u && serial != 0xAAAAAAu;
}

static uint32_t ducato_write(const SubGhzKeyParams *params, SubGhzRawPair *out,
                             uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        bool level = true;
        for (uint8_t i = 0; i < 120u; i++) {
            subghz_manchester_row_add(out, &pos, &low, level, 200u);
            level = !level;
        }
        subghz_manchester_row_add(out, &pos, &low, level, 800u);
        bool mid1 = true;
        for (uint8_t i = 0; i < 71u; i++) {
            const bool bit = i < 64u
                ? ((params->key_value >> (63u - i)) & 1u) != 0u
                : ((params->key2 >> (70u - i)) & 1u) != 0u;
            if (mid1) {
                subghz_manchester_row_add(out, &pos, &low, false, bit ? 200u : 400u);
                if (bit)
                    subghz_manchester_row_add(out, &pos, &low, true, 200u);
                else
                    mid1 = false;
            } else if (bit) {
                subghz_manchester_row_add(out, &pos, &low, true, 400u);
                mid1 = true;
            } else {
                subghz_manchester_row_add(out, &pos, &low, true, 200u);
                subghz_manchester_row_add(out, &pos, &low, false, 200u);
            }
        }
        subghz_manchester_row_add(out, &pos, &low, false, 3000u);
    }
    return pos + 1u;
}

uint32_t subghz_ducato_v0_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions)
{
    if (!ducato_valid(params) || repetitions == 0u)
        return 0u;
    return ducato_write(params, NULL, repetitions);
}

uint32_t subghz_ducato_v0_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions)
{
    const uint32_t required = subghz_ducato_v0_required_pairs(params, repetitions);
    if (!ducato_valid(params) || !out || required == 0u || required > max_pairs)
        return 0u;
    return ducato_write(params, out, repetitions);
}
