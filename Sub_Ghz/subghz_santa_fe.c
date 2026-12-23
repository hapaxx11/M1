/* See COPYING.txt for license details. */

/* SantaFe 13-16 codec adapted from KAT (BSD-3-Clause). */

#include "subghz_santa_fe.h"
#include <string.h>

#define SF_SHORT 125u
#define SF_LONG 375u
#define SF_DELTA 100u
#define SF_SYNC 12000u
#define SF_SYNC_DELTA 1800u
#define SF_END 3000u
#define SF_GAP 15000u

static bool near(uint32_t duration, uint32_t expected, uint32_t tolerance)
{
    const uint32_t diff = duration > expected ? duration - expected : expected - duration;
    return diff <= tolerance;
}

void subghz_santa_fe_init(SubGhzSantaFeDecoder *decoder)
{
    memset(decoder->data, 0, sizeof(decoder->data));
    decoder->count = 0;
    decoder->step = 0;
}

static uint8_t crc8(const uint8_t *data)
{
    uint8_t crc = 0xFFu;
    for (uint8_t i = 0; i < 9u; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x31u) : (uint8_t)(crc << 1);
    }
    return crc;
}

static bool publish(const SubGhzSantaFeDecoder *decoder, SubGhzSantaFeSignal *signal)
{
    if (decoder->data[9] != crc8(decoder->data))
        return false;
    uint64_t data = 0;
    for (uint8_t i = 0; i < 8u; i++)
        data = (data << 8) | decoder->data[i];
    signal->data = data;
    signal->serial = ((uint32_t)decoder->data[4] << 16) |
                     ((uint32_t)decoder->data[5] << 8) | decoder->data[6];
    signal->counter = decoder->data[7];
    signal->button = decoder->data[8];
    signal->tail = ((uint16_t)decoder->data[8] << 8) | decoder->data[9];
    return true;
}

bool subghz_santa_fe_feed(SubGhzSantaFeDecoder *decoder, bool level,
                          uint32_t duration, SubGhzSantaFeSignal *signal)
{
    bool found = false;
    switch (decoder->step) {
    case 0:
        if (level && near(duration, SF_LONG, SF_DELTA))
            decoder->step = 1;
        break;
    case 1:
        if (!level && near(duration, SF_SYNC, SF_SYNC_DELTA)) {
            subghz_santa_fe_init(decoder);
            decoder->step = 2;
        } else {
            decoder->step = 0;
        }
        break;
    case 2:
        if (level && (near(duration, SF_LONG, SF_DELTA) ||
                      near(duration, SF_SHORT, SF_DELTA))) {
            const bool bit = near(duration, SF_LONG, SF_DELTA);
            if (decoder->count < 80u) {
                if (bit)
                    decoder->data[decoder->count / 8u] |= 0x80u >> (decoder->count % 8u);
                decoder->count++;
            }
            decoder->step = 3;
        } else {
            if (duration > SF_END && decoder->count >= 80u)
                found = publish(decoder, signal);
            decoder->step = 0;
        }
        break;
    case 3:
        if (!level && (near(duration, SF_SHORT, SF_DELTA) ||
                       near(duration, SF_LONG, SF_DELTA))) {
            if (decoder->count >= 80u) {
                found = publish(decoder, signal);
                decoder->step = 0;
            } else {
                decoder->step = 2;
            }
        } else {
            if (duration > SF_END && decoder->count >= 80u)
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

uint32_t subghz_santa_fe_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    return params && params->bit_count == 80u && repetitions == 1u ? 243u : 0u;
}

uint32_t subghz_santa_fe_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!out || subghz_santa_fe_required_pairs(params, repetitions) == 0u ||
        max_pairs < 243u)
        return 0;
    const uint32_t rolling = params->rolling_present ? params->rolling : params->key_value >> 32;
    const uint32_t serial = (params->serial_present ? params->serial : params->key_value >> 8) &
                            0xFFFFFFu;
    const uint8_t counter = params->cnt_present ? (uint8_t)params->cnt : (uint8_t)params->key_value;
    const uint8_t button = params->btn_present ? (uint8_t)params->btn : 0u;
    uint8_t frame[10] = {
        rolling >> 24, rolling >> 16, rolling >> 8, rolling,
        serial >> 16, serial >> 8, serial, counter, button, 0,
    };
    frame[9] = crc8(frame);
    uint32_t index = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        out[index].high_us = SF_LONG;
        out[index++].low_us = SF_SYNC;
        for (uint8_t i = 0; i < 80u; i++) {
            const bool bit = ((frame[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            out[index].high_us = bit ? SF_LONG : SF_SHORT;
            uint32_t low = bit ? SF_SHORT : SF_LONG;
            if (i == 79u)
                low += SF_GAP;
            out[index++].low_us = low;
        }
    }
    return index;
}
