/* See COPYING.txt for license details. */

/* VAG Polo/Atlas decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_vag_polo.h"
#include <string.h>

static bool near(uint32_t duration, uint32_t expected)
{
    const uint32_t diff = duration > expected ? duration - expected : expected - duration;
    return diff < 150u;
}

void subghz_vag_polo_init(SubGhzVagPoloDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->manchester = ManchesterStateMid1;
}

static ManchesterEvent event(bool level, uint32_t duration)
{
    if (near(duration, 300u))
        return level ? ManchesterEventShortLow : ManchesterEventShortHigh;
    if (near(duration, 590u))
        return level ? ManchesterEventLongLow : ManchesterEventLongHigh;
    return ManchesterEventReset;
}

static void publish(const uint8_t payload[10], SubGhzVagPoloSignal *signal)
{
    uint64_t data = 0;
    for (uint8_t i = 2; i < 10u; i++)
        data = (data << 8) | payload[i];
    signal->data = data;
    signal->serial = ((uint32_t)payload[1] << 24) | ((uint32_t)payload[2] << 16) |
                     ((uint32_t)payload[3] << 8) | payload[4];
    signal->header = ((uint16_t)payload[0] << 8) | payload[1];
    switch (payload[0] >> 4) {
    case 0x7:
        signal->button = 1;
        break;
    case 0xD:
        signal->button = 3;
        break;
    case 0xF:
        signal->button = 4;
        break;
    default:
        signal->button = 2;
        break;
    }
}

bool subghz_vag_polo_feed(SubGhzVagPoloDecoder *decoder, bool level,
                          uint32_t duration, SubGhzVagPoloSignal *signal)
{
    if (decoder->step == 0u) {
        if (level && near(duration, 300u)) {
            decoder->step = 1;
            decoder->manchester = ManchesterStateMid1;
            decoder->sync = 0;
            decoder->preamble_ones = 0;
        }
        return false;
    }
    const ManchesterEvent ev = event(level, duration);
    if (ev == ManchesterEventReset) {
        decoder->step = 0;
        return false;
    }
    bool bit;
    if (!manchester_advance(decoder->manchester, ev, &decoder->manchester, &bit))
        return false;
    if (decoder->step == 1u) {
        decoder->sync = (decoder->sync << 1) | bit;
        if (bit) {
            decoder->preamble_ones++;
        } else if (decoder->preamble_ones < 32u) {
            decoder->preamble_ones = 0;
            decoder->sync = 0;
            return false;
        }
        if ((decoder->sync == 0x3F91u || decoder->sync == 0x3FCDu) &&
            decoder->preamble_ones >= 32u) {
            decoder->atlas = decoder->sync == 0x3FCDu;
            decoder->payload_bits = 0;
            memset(decoder->payload, 0, sizeof(decoder->payload));
            decoder->step = 2;
        }
        return false;
    }
    const uint8_t index = decoder->payload_bits >> 3;
    if (index < sizeof(decoder->payload))
        decoder->payload[index] = (decoder->payload[index] << 1) | bit;
    decoder->payload_bits++;
    if (decoder->payload_bits < 80u)
        return false;
    const uint8_t high = decoder->payload[0] >> 4;
    const bool known = high == 0x7u || high == 0xBu ||
                       (decoder->atlas && (high == 0xDu || high == 0xFu));
    if (known)
        publish(decoder->payload, signal);
    subghz_vag_polo_init(decoder);
    return known;
}
