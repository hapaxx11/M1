/* See COPYING.txt for license details. */

/* Renault 1-Button and Isuzu Static adapted from KAT (BSD-3-Clause). */

#include "subghz_auto_burst.h"
#include <string.h>

#define RENAULT_TE 473u
#define RENAULT_TOL 120u
#define RENAULT_BITS 72u
#define ISUZU_TE 523u
#define ISUZU_TOL 120u
#define ISUZU_BITS 64u
#define ISUZU_COPY_US 200000u

static bool read_bits(const SubGhzBurstReader *reader, uint8_t phase,
                      uint16_t start, uint8_t count, uint64_t *value)
{
    uint64_t out = 0;
    for (uint8_t i = 0; i < count; i++) {
        bool bit;
        if (!subghz_burst_bit(reader, phase, start + i, &bit))
            return false;
        out = (out << 1) | bit;
    }
    *value = out;
    return true;
}

static uint16_t run_before(const SubGhzBurstReader *reader, uint8_t phase,
                           uint16_t start, bool value)
{
    uint16_t count = 0;
    while (start > count) {
        bool bit;
        if (!subghz_burst_bit(reader, phase, start - count - 1u, &bit) || bit != value)
            break;
        count++;
    }
    return count;
}

void renault_one_button_init(RenaultOneButtonDecoder *decoder)
{
    subghz_burst_init(&decoder->reader, RENAULT_TE, RENAULT_TOL);
}

void renault_one_button_reset(RenaultOneButtonDecoder *decoder)
{
    subghz_burst_reset(&decoder->reader);
}

static bool renault_read(RenaultOneButtonDecoder *decoder,
                         SubGhzAutoBurstSignal *signal)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        const uint16_t bits = subghz_burst_bit_count(&decoder->reader, phase);
        if (bits < RENAULT_BITS + 1u)
            continue;
        const uint16_t start = bits - RENAULT_BITS - 1u;
        bool closing;
        if (!subghz_burst_bit(&decoder->reader, phase, start + RENAULT_BITS, &closing) ||
            !closing || run_before(&decoder->reader, phase, start, false) < 2u)
            continue;
        uint64_t data;
        uint64_t check;
        if (!read_bits(&decoder->reader, phase, start, 64, &data) ||
            !read_bits(&decoder->reader, phase, start + 64u, 8, &check))
            continue;
        uint8_t xor = (uint8_t)check;
        for (uint8_t i = 0; i < 8u; i++)
            xor ^= (uint8_t)(data >> (56u - 8u * i));
        const uint32_t serial = (data >> 36) & 0xFFFFFFu;
        if (xor != 0u || (data >> 60) != 3u || serial == 0u)
            continue;
        memset(signal, 0, sizeof(*signal));
        signal->data = data;
        signal->key2 = check;
        signal->serial = serial;
        signal->bit_count = RENAULT_BITS;
        return true;
    }
    return false;
}

bool renault_one_button_feed(RenaultOneButtonDecoder *decoder, bool level,
                             uint32_t duration, SubGhzAutoBurstSignal *signal)
{
    return subghz_burst_feed(&decoder->reader, level, duration) &&
           renault_read(decoder, signal);
}

bool renault_one_button_flush(RenaultOneButtonDecoder *decoder,
                              SubGhzAutoBurstSignal *signal)
{
    return subghz_burst_flush(&decoder->reader) && renault_read(decoder, signal);
}

void isuzu_static_init(IsuzuStaticDecoder *decoder)
{
    subghz_burst_init(&decoder->reader, ISUZU_TE, ISUZU_TOL);
    decoder->clock = 0;
    decoder->last_valid = false;
}

void isuzu_static_reset(IsuzuStaticDecoder *decoder)
{
    isuzu_static_init(decoder);
}

static bool isuzu_read(IsuzuStaticDecoder *decoder, uint64_t *data)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        const uint16_t bits = subghz_burst_bit_count(&decoder->reader, phase);
        const uint16_t spare = decoder->reader.count > phase + 2u * (ISUZU_BITS + 2u)
            ? decoder->reader.count - phase - 2u * (ISUZU_BITS + 2u) : 0u;
        if (bits != ISUZU_BITS + 2u || spare > 1u)
            continue;
        uint64_t tail;
        if (!read_bits(&decoder->reader, phase, 0, ISUZU_BITS, data) ||
            !read_bits(&decoder->reader, phase, ISUZU_BITS, 2, &tail) || tail != 3u)
            continue;
        return true;
    }
    return false;
}

bool isuzu_static_feed(IsuzuStaticDecoder *decoder, bool level,
                       uint32_t duration, SubGhzAutoBurstSignal *signal)
{
    const bool ended = subghz_burst_feed(&decoder->reader, level, duration);
    bool found = false;
    uint64_t data = 0;
    if (ended && isuzu_read(decoder, &data)) {
        found = decoder->last_valid && decoder->last_data == data &&
                decoder->clock - decoder->last_time < ISUZU_COPY_US;
        decoder->last_data = data;
        decoder->last_time = decoder->clock;
        decoder->last_valid = true;
        if (found) {
            memset(signal, 0, sizeof(*signal));
            signal->data = data;
            signal->bit_count = ISUZU_BITS;
            signal->button = (data >> 28) & 0x0Fu;
        }
    }
    decoder->clock += duration;
    return found;
}
