/* See COPYING.txt for license details. */

/* Hitag2 RKE decoder adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_hitag2_rke.h"
#include "subghz_hitag2_keys.h"
#include <string.h>
#include <stdlib.h>

static uint8_t data_check(const uint8_t raw[13]);

static uint32_t bits_to_int(const uint8_t *bits, uint16_t start, uint8_t count)
{
    uint32_t value = 0;
    for (uint8_t i = 0; i < count; i++)
        value = (value << 1) | bits[start + i];
    return value;
}

static bool fields_valid(uint32_t uid, uint16_t counter, uint32_t keystream)
{
    return uid != 0u && uid != 0xFFFFFFFFu &&
           !((counter == 0u && keystream == 0u) ||
             (counter == 0x3FFu && keystream == 0xFFFFFFFFu));
}

static void fill_signal(SubGhzHitag2RkeSignal *signal, uint32_t uid,
                        uint8_t button, uint16_t counter, uint32_t keystream,
                        uint8_t check)
{
    memset(signal, 0, sizeof(*signal));
    signal->data = (uint64_t)uid << 32 | (uint64_t)(button & 0x0Fu) << 28 |
                   (uint64_t)(counter & 0x3FFu) << 18 | (keystream >> 14);
    signal->extra = (uint64_t)check << 32 | keystream;
    signal->serial = uid;
    signal->counter = counter;
    signal->button = button;
}

bool subghz_hitag2_rke_validate_fields(uint64_t data, uint32_t keystream,
                                       SubGhzHitag2RkeSignal *signal)
{
    const uint32_t uid = data >> 32;
    const uint8_t button = (data >> 28) & 0x0Fu;
    const uint16_t counter = (data >> 18) & 0x3FFu;
    if ((data & 0x3FFFFu) != (keystream >> 14) ||
        !fields_valid(uid, counter, keystream))
        return false;
    uint8_t raw[13];
    subghz_hitag2_rke_frame_data(uid, button, counter, keystream, raw);
    fill_signal(signal, uid, button, counter, keystream, data_check(raw));
    return true;
}

bool subghz_hitag2_rke_recovery_request(uint64_t data, uint32_t keystream,
                                        SubGhzHitag2HellRequest *request)
{
    SubGhzHitag2RkeSignal signal;
    if (!request || !subghz_hitag2_rke_validate_fields(data, keystream, &signal))
        return false;
    memset(request, 0, sizeof(*request));
    request->uid = signal.serial;
    request->hop = keystream;
    request->cnt = signal.counter;
    request->btn = signal.button;
    return true;
}

static void set_data_bit(uint8_t raw[13], uint8_t index, bool value)
{
    if (value)
        raw[index / 8u] |= 1u << (index % 8u);
}

static bool get_data_bit(const uint8_t raw[13], uint8_t index)
{
    return (raw[index / 8u] >> (index % 8u)) & 1u;
}

static uint8_t data_check(const uint8_t raw[13])
{
    uint8_t check = 0;
    for (uint8_t group = 0; group < 10u; group++) {
        uint8_t value = 0;
        for (uint8_t i = 0; i < 8u; i++)
            value = (value << 1) | get_data_bit(raw, 15u + group * 8u + i);
        check ^= value;
    }
    return check;
}

void subghz_hitag2_rke_frame_data(uint32_t uid, uint8_t button, uint16_t counter,
                                  uint32_t keystream, uint8_t out[13])
{
    memset(out, 0, 13u);
    for (uint8_t i = 0; i < 16u; i++)
        set_data_bit(out, i, (0x0001u >> (15u - i)) & 1u);
    for (uint8_t i = 0; i < 32u; i++)
        set_data_bit(out, 16u + i, (uid >> (31u - i)) & 1u);
    for (uint8_t i = 0; i < 4u; i++)
        set_data_bit(out, 48u + i, (button >> (3u - i)) & 1u);
    for (uint8_t i = 0; i < 10u; i++)
        set_data_bit(out, 52u + i, (counter >> (9u - i)) & 1u);
    for (uint8_t i = 0; i < 32u; i++)
        set_data_bit(out, 62u + i, (keystream >> (31u - i)) & 1u);
    const uint8_t check = data_check(out);
    for (uint8_t i = 0; i < 8u; i++)
        set_data_bit(out, 95u + i, (check >> (7u - i)) & 1u);
}

static bool hitag2_emit(SubGhzRawPair *out, uint32_t *index, uint32_t capacity,
                        bool level, uint32_t duration)
{
    if (*index >= capacity)
        return false;
    out[*index].high_us = level ? duration : 0u;
    out[*index].low_us = level ? 0u : duration;
    (*index)++;
    return true;
}

uint32_t subghz_hitag2_rke_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions)
{
    if (!params || params->bit_count != 103u || repetitions == 0u)
        return 0u;
    return 207u * repetitions;
}

uint32_t subghz_hitag2_rke_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions)
{
    SubGhzHitag2RkeSignal signal;
    if (!params || !out || !params->key2_present ||
        !params->hitag2_key_present ||
        !subghz_hitag2_rke_validate_fields(params->key_value,
                                           (uint32_t)params->key2, &signal) ||
        signal.counter == 0x3FFu)
        return 0u;
    const uint32_t required = subghz_hitag2_rke_required_pairs(params, repetitions);
    if (required == 0u || required > max_pairs)
        return 0u;

    const uint64_t key = subghz_hitag2_key_from_bytes(params->hitag2_key);
    const uint32_t counter_iv = (params->hitag2_epoch << 10) | signal.counter;
    if (subghz_hitag2_hell_authenticator(key, signal.serial, counter_iv,
                                         signal.button) != (uint32_t)params->key2)
        return 0u;
    const uint16_t next = signal.counter + 1u;
    const uint32_t keystream = subghz_hitag2_hell_authenticator(
        key, signal.serial, counter_iv + 1u, signal.button);
    uint8_t raw[13];
    subghz_hitag2_rke_frame_data(signal.serial, signal.button, next,
                                 keystream, raw);
    const uint32_t te = params->te >= 70u && params->te <= 320u
                            ? params->te : 240u;
    uint32_t index = 0;
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        bool last = false;
        for (uint8_t i = 0; i < 103u; i++) {
            const bool level = ((raw[i / 8u] >> (i % 8u)) & 1u) != 0u;
            if (level != last) {
                if (!hitag2_emit(out, &index, max_pairs, level, te * 2u))
                    return 0u;
            } else if (!hitag2_emit(out, &index, max_pairs, !level, te) ||
                       !hitag2_emit(out, &index, max_pairs, level, te)) {
                return 0u;
            }
            last = level;
        }
        if (!hitag2_emit(out, &index, max_pairs, !last, 2000u))
            return 0u;
    }
    return index;
}

static bool find_frame(const uint8_t *bits, uint16_t count,
                       SubGhzHitag2RkeSignal *signal)
{
    if (count < 88u)
        return false;
    for (uint16_t at = 0; at + 88u <= count; at++) {
        if (at < 15u || bits[at + 79u] != 0u ||
            bits_to_int(bits, at - 15u, 16) != 0x0001u)
            continue;
        uint8_t check = 0;
        for (uint8_t group = 0; group < 10u; group++)
            check ^= bits_to_int(bits, at + group * 8u, 8);
        const uint8_t actual = bits_to_int(bits, at + 80u, 8);
        if (check != actual)
            continue;
        const uint32_t uid = bits_to_int(bits, at + 1u, 32);
        const uint8_t button = bits_to_int(bits, at + 33u, 4);
        const uint16_t counter = bits_to_int(bits, at + 37u, 10);
        const uint32_t keystream = bits_to_int(bits, at + 47u, 32);
        if (!fields_valid(uid, counter, keystream))
            continue;
        fill_signal(signal, uid, button, counter, keystream, actual);
        return true;
    }
    return false;
}

static uint32_t estimate_te(const SubGhzHitag2RkeDecoder *decoder)
{
    uint16_t histogram[26] = {0};
    for (uint16_t i = 0; i < decoder->count; i++) {
        const uint16_t duration = decoder->durations[i] < 0
            ? -decoder->durations[i] : decoder->durations[i];
        if (duration >= 70u && duration <= 320u)
            histogram[(duration - 70u) / 10u]++;
    }
    uint8_t best = 0;
    for (uint8_t i = 1; i < 26u; i++) {
        if (histogram[i] > histogram[best])
            best = i;
    }
    return 70u + best * 10u + 5u;
}

static bool demodulate(const SubGhzHitag2RkeDecoder *decoder, uint32_t te,
                       bool polarity, SubGhzHitag2RkeSignal *signal)
{
    uint8_t bits[400];
    uint16_t count = 0;
    bool half = false;
    const uint32_t delta = te * 45u / 100u > 40u ? te * 45u / 100u : 40u;
    for (uint16_t i = 0; i < decoder->count && count < 399u; i++) {
        const int16_t value = decoder->durations[i];
        const uint32_t duration = value < 0 ? -value : value;
        const bool level = value > 0;
        const uint32_t long_diff = duration > te * 2u ? duration - te * 2u : te * 2u - duration;
        const uint32_t short_diff = duration > te ? duration - te : te - duration;
        if (long_diff <= delta) {
            bits[count++] = level == polarity;
            half = false;
        } else if (short_diff <= delta) {
            if (half) {
                bits[count++] = level == polarity;
                half = false;
            } else {
                half = true;
            }
        } else {
            half = false;
        }
    }
    return find_frame(bits, count, signal);
}

static bool process(SubGhzHitag2RkeDecoder *decoder,
                    SubGhzHitag2RkeSignal *signal)
{
    if (decoder->count < 88u)
        return false;
    const uint32_t te = estimate_te(decoder);
    return demodulate(decoder, te, false, signal) ||
           demodulate(decoder, te, true, signal);
}

void subghz_hitag2_rke_init(SubGhzHitag2RkeDecoder *decoder)
{
    decoder->count = 0;
}

bool subghz_hitag2_rke_feed(SubGhzHitag2RkeDecoder *decoder, bool level,
                            uint32_t duration, SubGhzHitag2RkeSignal *signal)
{
    if (duration >= 1500u) {
        const bool found = process(decoder, signal);
        decoder->count = 0;
        return found;
    }
    if (duration < 30u)
        return false;
    if (decoder->count >= 700u) {
        const bool found = process(decoder, signal);
        decoder->count = 0;
        if (found)
            return true;
    }
    decoder->durations[decoder->count++] = level ? (int16_t)duration : -(int16_t)duration;
    return false;
}
