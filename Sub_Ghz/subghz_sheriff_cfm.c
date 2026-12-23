/* See COPYING.txt for license details. */

/* Sheriff CFM codec adapted from KAT (BSD-3-Clause). */

#include "subghz_sheriff_cfm.h"
#include "subghz_keeloq.h"
#include "subghz_keeloq_mfkeys.h"
#include <string.h>

static bool near(uint32_t value, uint32_t expected, uint32_t tolerance)
{
    const uint32_t diff = value > expected ? value - expected : expected - value;
    return diff < tolerance;
}

static uint8_t swap_nibbles(uint8_t value)
{
    return (value << 4) | (value >> 4);
}

static void transform_decrypt(uint8_t hop[4], uint8_t model)
{
    if (model == 0u) {
        hop[0] = swap_nibbles(hop[0]);
        hop[2] = swap_nibbles(hop[2]);
        return;
    }
    hop[0] = ~hop[0];
    const uint8_t swap = hop[1];
    hop[1] = hop[2];
    hop[2] = swap;
    hop[0] = (hop[0] >> 1) | (hop[0] << 7);
    hop[1] = swap_nibbles(hop[1]);
    hop[1] = (hop[1] << 2) | (hop[1] >> 6);
}

static void transform_encrypt(uint8_t hop[4], uint8_t model)
{
    if (model == 0u) {
        hop[0] = swap_nibbles(hop[0]);
        hop[2] = swap_nibbles(hop[2]);
        return;
    }
    hop[1] = (hop[1] >> 2) | (hop[1] << 6);
    hop[1] = swap_nibbles(hop[1]);
    hop[0] = (hop[0] << 1) | (hop[0] >> 7);
    hop[0] = ~hop[0];
    const uint8_t swap = hop[1];
    hop[1] = hop[2];
    hop[2] = swap;
}

static uint64_t model_key(uint8_t model)
{
    if (keeloq_mfkeys_count() == 0u)
        keeloq_mfkeys_load();
    KeeLoqMfrEntry entry;
    if (!keeloq_mfkeys_find(model == 0u ? "ZX-730-750-1055" : "Pandora_M101",
                            &entry))
        return 0;
    return entry.key;
}

static bool decrypt_frame(uint64_t data, SubGhzSheriffSignal *signal)
{
    const uint32_t fix = data >> 32;
    const uint32_t encrypted = data;
    for (uint8_t model = 0; model < 2u; model++) {
        const uint64_t key = model_key(model);
        if (!key)
            continue;
        uint8_t hop[4] = {encrypted, encrypted >> 8, encrypted >> 16, encrypted >> 24};
        transform_decrypt(hop, model);
        const uint32_t transformed = (uint32_t)hop[0] | ((uint32_t)hop[1] << 8) |
                                     ((uint32_t)hop[2] << 16) | ((uint32_t)hop[3] << 24);
        const uint32_t plain = keeloq_decrypt(transformed, key);
        const uint8_t button = plain >> 24;
        if (button != 0x10u && button != 0x20u && button != 0x40u && button != 0x80u)
            continue;
        if (((plain >> 16) & 0x3FFu) != (fix & 0x3FFu))
            continue;
        memset(signal, 0, sizeof(*signal));
        signal->data = data;
        signal->serial = fix;
        signal->counter = plain;
        signal->button = button;
        signal->model = model;
        return true;
    }
    return false;
}

void subghz_sheriff_init(SubGhzSheriffDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static void add_bit(SubGhzSheriffDecoder *decoder, bool bit)
{
    if (decoder->bit_count < 64u)
        decoder->data = (decoder->data << 1) | bit;
    decoder->bit_count++;
}

bool subghz_sheriff_feed(SubGhzSheriffDecoder *decoder, bool level,
                         uint32_t duration, SubGhzSheriffSignal *signal)
{
    switch (decoder->step) {
    case 0:
        if (level && near(duration, 400, 140)) {
            decoder->step = 1;
            decoder->header_count++;
        }
        break;
    case 1:
        if (!level && near(duration, 400, 140)) {
            decoder->step = 0;
        } else if (decoder->header_count > 2u && near(duration, 4000, 1400)) {
            decoder->data = 0;
            decoder->bit_count = 0;
            decoder->step = 2;
        } else {
            decoder->step = 0;
            decoder->header_count = 0;
        }
        break;
    case 2:
        if (level) {
            decoder->high = duration;
            decoder->step = 3;
        }
        break;
    case 3:
        if (!level) {
            if (duration >= 940u) {
                decoder->step = 0;
                const bool found = decoder->bit_count >= 64u &&
                    decoder->bit_count <= 66u && decrypt_frame(decoder->data, signal);
                decoder->data = 0;
                decoder->bit_count = 0;
                decoder->header_count = 0;
                return found;
            }
            if (near(decoder->high, 400, 140) && near(duration, 800, 280)) {
                add_bit(decoder, true);
                decoder->step = 2;
            } else if (near(decoder->high, 800, 280) && near(duration, 400, 140)) {
                add_bit(decoder, false);
                decoder->step = 2;
            } else {
                decoder->step = 0;
                decoder->header_count = 0;
            }
        } else {
            decoder->step = 0;
            decoder->header_count = 0;
        }
        break;
    default:
        subghz_sheriff_init(decoder);
        break;
    }
    return false;
}

static uint64_t build_frame(uint8_t model, uint8_t button, uint32_t serial,
                            uint16_t counter)
{
    const uint32_t plain = ((uint32_t)button << 24) |
                           ((serial & 0x3FFu) << 16) | counter;
    const uint32_t encrypted = keeloq_encrypt(plain, model_key(model));
    uint8_t hop[4] = {encrypted, encrypted >> 8, encrypted >> 16, encrypted >> 24};
    transform_encrypt(hop, model);
    const uint32_t transformed = (uint32_t)hop[0] | ((uint32_t)hop[1] << 8) |
                                 ((uint32_t)hop[2] << 16) | ((uint32_t)hop[3] << 24);
    return ((uint64_t)serial << 32) | transformed;
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs)
{
    if (!params || params->bit_count != 64u)
        return 0;
    SubGhzSheriffSignal captured;
    if (!decrypt_frame(params->key_value, &captured))
        return 0;
    uint8_t button = captured.button;
    switch (params->btn) {
    case 1: button = 0x10; break;
    case 2: button = 0x20; break;
    case 4: button = 0x40; break;
    case 8: button = 0x80; break;
    default:
        if (params->btn == 0x10u || params->btn == 0x20u ||
            params->btn == 0x40u || params->btn == 0x80u)
            button = params->btn;
        break;
    }
    const uint16_t counter = params->cnt_present ? (params->cnt + 1u) : captured.counter + 1u;
    const uint64_t data = build_frame(captured.model, button, captured.serial, counter);
    if (max_pairs < 231u)
        return 0;
    uint32_t index = 0;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        for (uint8_t i = 0; i < 11u; i++) {
            out[index].high_us = 400;
            out[index++].low_us = 400;
        }
        out[index].high_us = 400;
        out[index++].low_us = 4000;
        for (uint8_t i = 0; i < 64u; i++) {
            const bool bit = ((data >> (63u - i)) & 1u) != 0u;
            out[index].high_us = bit ? 400 : 800;
            out[index++].low_us = bit ? 800 : 400;
        }
        out[index].high_us = 400;
        out[index++].low_us = 16000;
    }
    return index;
}

uint32_t subghz_sheriff_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions)
{
    if (!params || params->bit_count != 64u || repetitions != 1u)
        return 0;
    SubGhzSheriffSignal signal;
    return decrypt_frame(params->key_value, &signal) ? 231u : 0u;
}

uint32_t subghz_sheriff_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions)
{
    if (!out || repetitions != 1u)
        return 0;
    return encode_internal(params, out, max_pairs);
}
