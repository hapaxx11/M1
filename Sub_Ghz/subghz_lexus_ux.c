/* See COPYING.txt for license details. */

/* Lexus UX decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_lexus_ux.h"
#include <string.h>

void subghz_lexus_ux_init(SubGhzLexusUxDecoder *decoder)
{
    subghz_burst_init_skewed(&decoder->reader, 348, 2, decoder->storage,
                             sizeof(decoder->storage), decoder->pulses,
                             sizeof(decoder->pulses) / sizeof(decoder->pulses[0]));
}

static bool sent_bit(const SubGhzBurstReader *reader, uint8_t phase,
                     uint16_t index, bool *bit)
{
    return subghz_burst_bit(reader, phase, index, bit);
}

static bool frame_bit(const SubGhzBurstReader *reader, uint8_t phase,
                      uint16_t index, bool *bit)
{
    if (index == 0u)
        return false;
    bool before, now;
    if (!sent_bit(reader, phase, index - 1u, &before) ||
        !sent_bit(reader, phase, index, &now))
        return false;
    *bit = before != now;
    return true;
}

static bool value_bit(const SubGhzBurstReader *reader, uint8_t phase,
                      uint16_t at, uint16_t index, bool *bit)
{
    if (index == 0u) {
        *bit = false;
        return true;
    }
    return frame_bit(reader, phase, at + index, bit);
}

static uint16_t crc16(const SubGhzBurstReader *reader, uint8_t phase, uint16_t at)
{
    uint16_t crc = 0;
    for (uint16_t i = 10u; i < 236u; i++) {
        bool bit;
        if (!value_bit(reader, phase, at, i, &bit))
            return 0;
        const bool high = (crc & 0x8000u) != 0u;
        crc <<= 1;
        if (high != bit)
            crc ^= 0x1021u;
    }
    return crc;
}

static bool valid_frame(const SubGhzBurstReader *reader, uint8_t phase,
                        uint16_t at)
{
    static const uint8_t head[48] = {
        0,0,0,0,0,0,0,0, 1,1,0,0,0,1,0,0,
        1,0,0,0,0,0,0,0, 1,0,0,0,0,0,0,0,
        1,0,0,0,1,0,0,0, 1,0,0,0,0,0,0,0,
    };
    for (uint8_t i = 1; i < 48u; i++) {
        bool bit;
        if (!value_bit(reader, phase, at, i, &bit) || bit != head[i])
            return false;
    }
    for (uint16_t i = 8u; i < 256u; i += 8u) {
        bool bit;
        if (!value_bit(reader, phase, at, i, &bit) || !bit)
            return false;
    }
    bool bit;
    if (!value_bit(reader, phase, at, 254, &bit) || !bit ||
        !value_bit(reader, phase, at, 255, &bit) || !bit)
        return false;
    uint16_t received = 0;
    for (uint16_t i = 236u; i < 254u; i++) {
        if ((i & 7u) == 0u)
            continue;
        if (!value_bit(reader, phase, at, i, &bit))
            return false;
        received = (received << 1) | bit;
    }
    return crc16(reader, phase, at) == received;
}

static bool publish(const SubGhzBurstReader *reader, uint8_t phase,
                    uint16_t at, SubGhzLexusUxSignal *signal)
{
    memset(signal, 0, sizeof(*signal));
    for (uint16_t i = 200u; i < 232u; i++) {
        bool bit;
        if (!value_bit(reader, phase, at, i, &bit))
            return false;
        signal->serial = (signal->serial << 1) | bit;
    }
    for (uint16_t i = 49u; i < 53u; i++) {
        bool bit;
        if (!value_bit(reader, phase, at, i, &bit))
            return false;
        signal->button = (signal->button << 1) | bit;
    }
    uint8_t code_count = 0;
    for (uint16_t i = 53u; i < 199u; i++) {
        if ((i & 7u) == 0u)
            continue;
        bool bit;
        if (!value_bit(reader, phase, at, i, &bit))
            return false;
        if (code_count < 64u)
            signal->data = (signal->data << 1) | bit;
        else
            signal->extra = (signal->extra << 1) | bit;
        code_count++;
    }
    return true;
}

static bool read_burst(const SubGhzBurstReader *reader, SubGhzLexusUxSignal *signal)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        const uint16_t sent = subghz_burst_bit_count(reader, phase);
        if (sent < 256u)
            continue;
        for (uint16_t at = 0; at <= sent - 256u; at++) {
            if (valid_frame(reader, phase, at))
                return publish(reader, phase, at, signal);
        }
    }
    return false;
}

bool subghz_lexus_ux_feed(SubGhzLexusUxDecoder *decoder, bool level,
                          uint32_t duration, SubGhzLexusUxSignal *signal)
{
    return subghz_burst_feed(&decoder->reader, level, duration) &&
           read_burst(&decoder->reader, signal);
}

bool subghz_lexus_ux_flush(SubGhzLexusUxDecoder *decoder,
                           SubGhzLexusUxSignal *signal)
{
    return subghz_burst_flush(&decoder->reader) && read_burst(&decoder->reader, signal);
}
