/* See COPYING.txt for license details. */

/* Hyundai/Kia RIO codec adapted from KAT (BSD-3-Clause). */

#include "subghz_hyundai_kia_rio.h"

#define RIO_SHORT 312u
#define RIO_LONG 728u
#define RIO_DELTA 150u
#define RIO_SYNC 10400u
#define RIO_SYNC_DELTA 1560u
#define RIO_END 3000u
#define RIO_GAP 10000u

static bool near(uint32_t duration, uint32_t expected, uint32_t tolerance)
{
    const uint32_t diff = duration > expected ? duration - expected : expected - duration;
    return diff <= tolerance;
}

void subghz_hyundai_kia_rio_init(SubGhzHyundaiKiaRioDecoder *decoder)
{
    decoder->data = 0;
    decoder->count = 0;
    decoder->step = 0;
}

static uint16_t checksum(uint32_t serial, uint16_t mask)
{
    return (uint16_t)~((uint16_t)(serial ^ (serial >> 16)) ^ mask);
}

static bool publish(const SubGhzHyundaiKiaRioDecoder *decoder,
                    SubGhzHyundaiKiaRioSignal *signal)
{
    const uint32_t serial = decoder->data >> 32;
    const uint16_t mask = decoder->data >> 16;
    if ((uint16_t)decoder->data != checksum(serial, mask))
        return false;
    signal->data = decoder->data;
    signal->serial = serial;
    signal->button = mask >> 8;
    return true;
}

bool subghz_hyundai_kia_rio_feed(SubGhzHyundaiKiaRioDecoder *decoder, bool level,
                                 uint32_t duration,
                                 SubGhzHyundaiKiaRioSignal *signal)
{
    bool found = false;
    switch (decoder->step) {
    case 0:
        if (level && near(duration, RIO_SHORT, RIO_DELTA))
            decoder->step = 1;
        break;
    case 1:
        if (!level && near(duration, RIO_SYNC, RIO_SYNC_DELTA)) {
            decoder->data = 0;
            decoder->count = 0;
            decoder->step = 2;
        } else {
            decoder->step = 0;
        }
        break;
    case 2:
        if (level && near(duration, RIO_LONG, RIO_DELTA)) {
            decoder->data = (decoder->data << 1) | 1u;
            decoder->count++;
            decoder->step = 3;
        } else if (level && near(duration, RIO_SHORT, RIO_DELTA)) {
            decoder->data <<= 1;
            decoder->count++;
            decoder->step = 3;
        } else {
            if (duration > RIO_END && decoder->count >= 64u)
                found = publish(decoder, signal);
            decoder->step = 0;
        }
        break;
    case 3:
        if (!level && (near(duration, RIO_SHORT, RIO_DELTA) ||
                       near(duration, RIO_LONG, RIO_DELTA))) {
            if (decoder->count >= 64u) {
                found = publish(decoder, signal);
                decoder->step = 0;
            } else {
                decoder->step = 2;
            }
        } else {
            if (duration > RIO_END && decoder->count >= 64u)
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

uint32_t subghz_hyundai_kia_rio_required_pairs(const SubGhzKeyParams *params,
                                               uint8_t repetitions)
{
    return params && params->bit_count == 64u && repetitions == 1u ? 195u : 0u;
}

uint32_t subghz_hyundai_kia_rio_encode(const SubGhzKeyParams *params,
                                       SubGhzRawPair *out, uint32_t max_pairs,
                                       uint8_t repetitions)
{
    if (!out || subghz_hyundai_kia_rio_required_pairs(params, repetitions) == 0u ||
        max_pairs < 195u)
        return 0;
    const uint32_t serial = params->serial_present ? params->serial : params->key_value >> 32;
    const uint8_t button = params->btn_present ? (uint8_t)params->btn
                                               : (uint8_t)(params->key_value >> 24);
    const uint16_t mask = (uint16_t)button << 8;
    const uint64_t data = ((uint64_t)serial << 32) | ((uint64_t)mask << 16) |
                          checksum(serial, mask);
    uint32_t index = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        out[index].high_us = RIO_SHORT;
        out[index++].low_us = RIO_SYNC;
        for (uint8_t i = 0; i < 64u; i++) {
            const bool bit = ((data >> (63u - i)) & 1u) != 0u;
            out[index].high_us = bit ? RIO_LONG : RIO_SHORT;
            uint32_t low = bit ? RIO_SHORT : RIO_LONG;
            if (i == 63u)
                low += RIO_GAP;
            out[index++].low_us = low;
        }
    }
    return index;
}
