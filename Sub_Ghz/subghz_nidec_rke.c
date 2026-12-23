/* See COPYING.txt for license details. */

/* Nidec RKE decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_nidec_rke.h"
#include <string.h>

void subghz_nidec_init(SubGhzNidecDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static uint8_t frame_byte(uint64_t data, uint8_t index)
{
    return data >> (56u - 8u * index);
}

static bool process(SubGhzNidecDecoder *decoder, SubGhzNidecSignal *signal)
{
    const uint8_t bits = decoder->payload_bits < 64u ? decoder->payload_bits : 64u;
    if (bits < 56u)
        return false;
    uint64_t data = decoder->payload;
    if (bits < 64u)
        data <<= 64u - bits;
    const uint8_t byte5 = frame_byte(data, 5);
    const uint16_t sequence = ((uint16_t)frame_byte(data, 0) << 8) |
                              frame_byte(data, 1);
    const uint32_t serial = ((uint32_t)frame_byte(data, 2) << 16) |
                            ((uint32_t)frame_byte(data, 3) << 8) |
                            frame_byte(data, 4);
    const uint16_t security = ((uint16_t)frame_byte(data, 6) << 8) |
                              frame_byte(data, 7);
    const uint8_t button = byte5 & 0x0Fu;
    const bool valid_button = button == 3u || button == 4u || button == 5u ||
                              button == 6u || button == 0x0Fu;
    if ((byte5 & 0xF0u) != 0x50u || serial == 0u || serial == 0xFFFFFFu ||
        sequence == 0u || sequence == 0xFFFFu ||
        security == 0u || security == 0xFFFFu || !valid_button)
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->serial = serial;
    signal->counter = sequence;
    signal->security = security;
    signal->button = button;
    signal->bit_count = bits;
    return true;
}

bool subghz_nidec_feed(SubGhzNidecDecoder *decoder, bool level,
                       uint32_t duration, SubGhzNidecSignal *signal)
{
    if (!level) {
        if (duration >= 700u) {
            const bool found = decoder->active && process(decoder, signal);
            subghz_nidec_init(decoder);
            return found;
        }
        return false;
    }
    bool raw;
    if (duration >= 130u && duration < 375u)
        raw = true;
    else if (duration >= 375u && duration <= 700u)
        raw = false;
    else {
        subghz_nidec_init(decoder);
        return false;
    }
    if (!decoder->active) {
        decoder->sync = (decoder->sync << 1) | raw;
        if (decoder->sync == 0xFFFFFFF0u) {
            decoder->active = true;
            decoder->payload = 0;
            decoder->payload_bits = 0;
        }
        return false;
    }
    decoder->payload = (decoder->payload << 1) | !raw;
    decoder->payload_bits++;
    if (decoder->payload_bits >= 64u) {
        const bool found = process(decoder, signal);
        subghz_nidec_init(decoder);
        return found;
    }
    return false;
}

static bool nidec_valid(const SubGhzKeyParams *params, uint64_t *data)
{
    if (!params || params->bit_count < 56u || params->bit_count > 64u)
        return false;
    *data = params->key_value;
    const uint8_t byte5 = frame_byte(*data, 5);
    const uint16_t sequence = ((uint16_t)frame_byte(*data, 0) << 8) | frame_byte(*data, 1);
    const uint32_t serial = ((uint32_t)frame_byte(*data, 2) << 16) |
                            ((uint32_t)frame_byte(*data, 3) << 8) | frame_byte(*data, 4);
    const uint16_t security = ((uint16_t)frame_byte(*data, 6) << 8) | frame_byte(*data, 7);
    const uint8_t button = byte5 & 0x0Fu;
    const bool valid_button = button == 3u || button == 4u || button == 5u ||
                              button == 6u || button == 0x0Fu;
    return (byte5 & 0xF0u) == 0x50u && serial != 0u && serial != 0xFFFFFFu &&
           sequence != 0u && sequence != 0xFFFFu &&
           security != 0u && security != 0xFFFFu && valid_button;
}

uint32_t subghz_nidec_required_pairs(const SubGhzKeyParams *params,
                                     uint8_t repetitions)
{
    uint64_t data;
    if (!nidec_valid(params, &data) || repetitions == 0u)
        return 0u;
    return (32u + params->bit_count) * repetitions;
}

uint32_t subghz_nidec_encode(const SubGhzKeyParams *params,
                             SubGhzRawPair *out, uint32_t max_pairs,
                             uint8_t repetitions)
{
    uint64_t data;
    const uint32_t required = subghz_nidec_required_pairs(params, repetitions);
    if (!nidec_valid(params, &data) || !out || required == 0u || required > max_pairs)
        return 0u;
    uint32_t pos = 0;
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 28u; i++) {
            out[pos].high_us = 250u;
            out[pos++].low_us = 300u;
        }
        for (uint8_t i = 0; i < 4u; i++) {
            out[pos].high_us = 500u;
            out[pos++].low_us = 300u;
        }
        for (uint8_t i = 0; i < params->bit_count; i++) {
            const bool payload = ((data >> (63u - i)) & 1u) != 0u;
            out[pos].high_us = payload ? 500u : 250u;
            out[pos++].low_us = 300u;
        }
        out[pos - 1u].low_us += 1500u;
    }
    return pos;
}
