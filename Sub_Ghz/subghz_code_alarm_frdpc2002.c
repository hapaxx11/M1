/* See COPYING.txt for license details. */

/* Code Alarm FRDPC2002 decoder adapted from KAT/rtl_433 (BSD-3-Clause). */

#include "subghz_code_alarm_frdpc2002.h"
#include "subghz_manchester_row.h"
#include <string.h>

static void add_bit(SubGhzCodeAlarmDecoder *decoder, bool bit)
{
    if (decoder->count < sizeof(decoder->bits))
        decoder->bits[decoder->count] = bit;
    else
        decoder->overflow = true;
    decoder->count++;
}

static uint8_t get_byte(const uint8_t *bits, uint8_t offset)
{
    uint8_t value = 0;
    for (uint8_t i = 0; i < 8u; i++)
        value = (value << 1) | bits[offset + i];
    return value;
}

static bool process(const SubGhzCodeAlarmDecoder *decoder,
                    SubGhzCodeAlarmSignal *signal)
{
    if (decoder->overflow || decoder->count != 60u ||
        get_byte(decoder->bits, 0) != 0u || get_byte(decoder->bits, 8) != 0u)
        return false;
    uint8_t data[5];
    uint8_t code[5];
    uint32_t sum = 0;
    for (uint8_t i = 0; i < 5u; i++) {
        data[i] = get_byte(decoder->bits, 19u + i * 8u);
        code[i] = get_byte(decoder->bits, 23u + i * 8u);
        sum += data[i];
    }
    if (sum == 0u || sum >= 0xFFu * 5u)
        return false;
    memset(signal, 0, sizeof(*signal));
    for (uint8_t i = 0; i < 60u; i++)
        signal->data = (signal->data << 1) | decoder->bits[i];
    signal->serial = ((uint32_t)(code[0] ^ code[1]) << 16) |
                     ((uint32_t)(code[1] ^ code[2]) << 8) |
                     (code[2] ^ code[3]);
    signal->button = data[0] >> 4;
    return true;
}

bool subghz_code_alarm_validate(uint64_t data, SubGhzCodeAlarmSignal *signal)
{
    SubGhzCodeAlarmDecoder decoder = {0};
    decoder.count = 60u;
    for (int8_t i = 59; i >= 0; i--)
        decoder.bits[59 - i] = ((data >> i) & 1u) != 0u;
    return process(&decoder, signal);
}

static void pack_row(uint64_t data, uint8_t bits[8])
{
    memset(bits, 0, 8u);
    for (uint8_t i = 0; i < 60u; i++) {
        if (((data >> (59u - i)) & 1u) != 0u)
            bits[i / 8u] |= 0x80u >> (i % 8u);
    }
}

uint32_t subghz_code_alarm_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions)
{
    if (!params || params->bit_count != 60u)
        return 0u;
    SubGhzCodeAlarmSignal signal;
    if (!subghz_code_alarm_validate(params->key_value, &signal))
        return 0u;
    uint8_t bits[8];
    pack_row(params->key_value, bits);
    return subghz_manchester_row_required_pairs(bits, 60u, 550u, 550u, 5000u,
                                                repetitions);
}

uint32_t subghz_code_alarm_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions)
{
    if (subghz_code_alarm_required_pairs(params, repetitions) == 0u)
        return 0u;
    uint8_t bits[8];
    pack_row(params->key_value, bits);
    return subghz_manchester_row_encode(bits, 60u, 550u, 550u, 5000u,
                                        out, max_pairs, repetitions);
}

void subghz_code_alarm_init(SubGhzCodeAlarmDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->count = 1;
}

bool subghz_code_alarm_feed(SubGhzCodeAlarmDecoder *decoder, bool level,
                            uint32_t duration, SubGhzCodeAlarmSignal *signal)
{
    if (level) {
        decoder->pulse = duration;
        decoder->have_pulse = true;
        return false;
    }
    if (!decoder->have_pulse)
        return false;
    decoder->have_pulse = false;
    if (decoder->row_closed) {
        if (duration <= 1600u)
            return false;
        const bool found = process(decoder, signal);
        subghz_code_alarm_init(decoder);
        return found;
    }
    if (decoder->pulse < 450u || decoder->pulse > 1200u ||
        duration < 450u || duration > 1200u) {
        if (2u * decoder->pulse > 1650u && decoder->pulse <= 1200u)
            add_bit(decoder, true);
        decoder->time_since_last = 0;
        decoder->row_closed = true;
    } else if (2u * (decoder->pulse + decoder->time_since_last) > 1650u) {
        add_bit(decoder, true);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += decoder->pulse;
    }
    if (duration > 1600u) {
        const bool found = process(decoder, signal);
        subghz_code_alarm_init(decoder);
        return found;
    }
    if (decoder->row_closed)
        return false;
    if (2u * (duration + decoder->time_since_last) > 1650u) {
        add_bit(decoder, false);
        decoder->time_since_last = 0;
    } else {
        decoder->time_since_last += duration;
    }
    return false;
}
