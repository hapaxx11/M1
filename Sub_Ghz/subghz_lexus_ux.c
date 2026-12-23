/* See COPYING.txt for license details. */

/* Lexus UX decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_lexus_ux.h"
#include "subghz_manchester_row.h"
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

static bool lexus_ux_frame(const SubGhzKeyParams *params, uint8_t frame[256])
{
    if (!params || params->bit_count != 256u || !params->key2_present ||
        (params->btn != 2u && params->btn != 4u))
        return false;
    memset(frame, 0, 256u);
    const uint64_t head = 0x00C480808880ULL;
    for (uint8_t i = 0; i < 48u; i++)
        frame[i] = (head >> (47u - i)) & 1u;
    for (uint16_t i = 8u; i < 256u; i += 8u)
        frame[i] = 1u;
    for (uint8_t i = 0; i < 4u; i++)
        frame[49u + i] = (params->btn >> (3u - i)) & 1u;
    uint8_t code = 0;
    for (uint16_t i = 53u; i < 199u; i++) {
        if ((i & 7u) == 0u)
            continue;
        frame[i] = code < 64u ? ((params->key_value >> (63u - code)) & 1u)
                              : ((params->key2 >> (127u - code)) & 1u);
        code++;
    }
    const uint32_t id = params->serial | 0x80808080u;
    for (uint8_t i = 0; i < 32u; i++)
        frame[200u + i] = (id >> (31u - i)) & 1u;
    frame[232] = 1u;
    frame[234] = 1u;
    uint16_t crc = 0;
    for (uint16_t i = 10u; i < 236u; i++) {
        const bool high = (crc & 0x8000u) != 0u;
        crc <<= 1;
        if (high != (frame[i] != 0u))
            crc ^= 0x1021u;
    }
    uint8_t crc_index = 0;
    for (uint16_t i = 236u; i < 254u; i++) {
        if ((i & 7u) == 0u)
            continue;
        frame[i] = (crc >> (15u - crc_index)) & 1u;
        crc_index++;
    }
    frame[254] = 1u;
    frame[255] = 1u;
    return true;
}

static uint32_t lexus_ux_write(const SubGhzKeyParams *params, SubGhzRawPair *out,
                               uint8_t repetitions)
{
    uint8_t frame[256];
    if (!lexus_ux_frame(params, frame))
        return 0u;
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    subghz_manchester_row_add(out, &pos, &low, false, 20000u);
    bool sent = false;
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint16_t i = 0; i < 256u; i++) {
            sent ^= frame[i] != 0u;
            subghz_manchester_row_add(out, &pos, &low, sent, 348u);
            subghz_manchester_row_add(out, &pos, &low, !sent, 348u);
        }
    }
    subghz_manchester_row_add(out, &pos, &low, false, 20000u);
    return pos + 1u;
}

uint32_t subghz_lexus_ux_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    if (repetitions == 0u)
        return 0u;
    return lexus_ux_write(params, NULL, repetitions);
}

uint32_t subghz_lexus_ux_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    const uint32_t required = subghz_lexus_ux_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return lexus_ux_write(params, out, repetitions);
}
