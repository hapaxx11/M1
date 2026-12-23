/* See COPYING.txt for license details. */

/* Honda V7 decoder adapted from KAT (BSD-3-Clause). */

#include "subghz_honda_v7.h"
#include <string.h>

static uint8_t classify(uint32_t duration)
{
    const uint32_t short_diff = duration > 250u ? duration - 250u : 250u - duration;
    const uint32_t long_diff = duration > 480u ? duration - 480u : 480u - duration;
    if (short_diff <= 100u)
        return 1;
    if (long_diff <= 100u)
        return 2;
    return 0;
}

void subghz_honda_v7_init(SubGhzHondaV7Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static uint8_t reverse8(uint8_t value)
{
    value = (uint8_t)((value >> 4) | (value << 4));
    value = (uint8_t)(((value & 0xCCu) >> 2) | ((value & 0x33u) << 2));
    return (uint8_t)(((value & 0xAAu) >> 1) | ((value & 0x55u) << 1));
}

static bool publish(SubGhzHondaV7Decoder *decoder, SubGhzHondaV7Signal *signal)
{
    if (decoder->count < 88u)
        return false;
    uint8_t natural[11];
    for (uint8_t i = 0; i < 11u; i++)
        natural[i] = reverse8(decoder->buffer[i]);
    const uint8_t button = natural[0] >> 4;
    const uint32_t serial = ((uint32_t)(natural[0] & 0x0Fu) << 24) |
                            ((uint32_t)natural[1] << 16) |
                            ((uint32_t)natural[2] << 8) | natural[3];
    uint8_t check = 0;
    for (uint8_t i = 0; i < 8u; i++)
        check ^= natural[i];
    if (button == 0u || button > 9u || serial == 0u || serial == 0x0FFFFFFFu ||
        check != natural[8])
        return false;
    uint64_t data = 0;
    for (uint8_t i = 0; i < 8u; i++)
        data = (data << 8) | natural[i];
    signal->data = data;
    signal->serial = serial;
    signal->button = button;
    signal->counter = ((uint16_t)natural[5] << 8) | natural[6];
    signal->tail = ((uint32_t)natural[8] << 16) |
                   ((uint32_t)natural[9] << 8) | natural[10];
    return true;
}

bool subghz_honda_v7_feed(SubGhzHondaV7Decoder *decoder, bool level,
                          uint32_t duration, SubGhzHondaV7Signal *signal)
{
    const uint8_t current = classify(duration);
    if (decoder->step == 0u) {
        if (level && current == 1u) {
            decoder->last_high = duration;
            decoder->preamble = 0;
            decoder->step = 1;
        }
        return false;
    }
    if (decoder->step == 1u) {
        if (level) {
            decoder->last_high = duration;
            return false;
        }
        if (classify(decoder->last_high) == 1u && current == 1u) {
            decoder->preamble++;
        } else if (current == 0u) {
            if (decoder->preamble >= 20u) {
                decoder->count = 0;
                memset(decoder->buffer, 0, sizeof(decoder->buffer));
                decoder->step = 2;
            } else {
                subghz_honda_v7_init(decoder);
            }
        } else if (decoder->preamble >= 20u &&
                   classify(decoder->last_high) == 2u && current == 2u) {
            decoder->count = 1;
            memset(decoder->buffer, 0, sizeof(decoder->buffer));
            decoder->buffer[0] = 1;
            decoder->step = 2;
        } else {
            subghz_honda_v7_init(decoder);
        }
        return false;
    }
    if (level) {
        decoder->last_high = duration;
        return false;
    }
    const uint8_t high = classify(decoder->last_high);
    if (high == current && (current == 1u || current == 2u)) {
        if (decoder->count < 88u) {
            if (current == 2u)
                decoder->buffer[decoder->count >> 3] |= 1u << (decoder->count & 7u);
            decoder->count++;
        }
    } else {
        subghz_honda_v7_init(decoder);
        return false;
    }
    if (decoder->count < 88u)
        return false;
    const bool found = publish(decoder, signal);
    subghz_honda_v7_init(decoder);
    return found;
}

static bool honda_v7_natural_frame(const SubGhzKeyParams *params, uint8_t natural[11])
{
    if (!params || params->bit_count != 88u || !params->key2_present ||
        params->key2 > 0xFFFFFFu)
        return false;
    for (uint8_t i = 0; i < 8u; i++)
        natural[i] = params->key_value >> (56u - 8u * i);
    natural[8] = params->key2 >> 16;
    natural[9] = params->key2 >> 8;
    natural[10] = params->key2;
    const uint8_t button = natural[0] >> 4;
    const uint32_t serial = ((uint32_t)(natural[0] & 0x0Fu) << 24) |
                            ((uint32_t)natural[1] << 16) |
                            ((uint32_t)natural[2] << 8) | natural[3];
    uint8_t check = 0;
    for (uint8_t i = 0; i < 8u; i++)
        check ^= natural[i];
    return button != 0u && button <= 9u && serial != 0u && serial != 0x0FFFFFFFu &&
           check == natural[8];
}

uint32_t subghz_honda_v7_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    uint8_t natural[11];
    if (!honda_v7_natural_frame(params, natural) || repetitions == 0u)
        return 0u;
    return 114u * repetitions;
}

uint32_t subghz_honda_v7_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    uint8_t natural[11];
    const uint32_t required = subghz_honda_v7_required_pairs(params, repetitions);
    if (!honda_v7_natural_frame(params, natural) || !out ||
        required == 0u || required > max_pairs)
        return 0u;
    uint32_t pos = 0;
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 24u; i++) {
            out[pos].high_us = 250u;
            out[pos++].low_us = 250u;
        }
        out[pos].high_us = 250u;
        out[pos++].low_us = 2000u;
        for (uint8_t i = 0; i < 88u; i++) {
            const uint8_t byte = reverse8(natural[i / 8u]);
            const bool bit = ((byte >> (i % 8u)) & 1u) != 0u;
            out[pos].high_us = bit ? 480u : 250u;
            out[pos++].low_us = bit ? 480u : 250u;
        }
        out[pos].high_us = 250u;
        out[pos++].low_us = 9000u;
    }
    return pos;
}
