/* See COPYING.txt for license details. */

/* Toyota FoxFW codec adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_toyota_foxfw.h"
#include <string.h>

#define VARIANT_B 1u
#define VARIANT_C 2u

static bool near(uint32_t duration, uint32_t te, uint32_t delta)
{
    const uint32_t diff = duration > te ? duration - te : te - duration;
    return diff < delta;
}

void subghz_toyota_foxfw_init(SubGhzToyotaFoxfwDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static void c_reset(SubGhzToyotaFoxfwDecoder *decoder)
{
    decoder->step = ToyotaFoxfwReset;
    decoder->bits_lo = 0;
    decoder->bits_hi = 0;
    decoder->bit_count = 0;
    decoder->te_last = 0;
    decoder->have_high = false;
    decoder->preamble_count = 0;
}

void subghz_toyota_foxfw_reset(SubGhzToyotaFoxfwDecoder *decoder)
{
    if (decoder->just_emitted) {
        decoder->just_emitted = false;
        return;
    }
    c_reset(decoder);
}

uint8_t subghz_toyota_foxfw_variant_of_button(uint8_t button)
{
    switch (button & 0x0Fu) {
    case 0x0Bu:
    case 0x0Eu:
    case 0x0Du:
    case 0x07u:
        return VARIANT_C;
    case 0x0Au:
    case 0x05u:
    case 0x0Fu:
    case 0x04u:
        return VARIANT_B;
    default:
        return 0;
    }
}

static void push_bit(SubGhzToyotaFoxfwDecoder *decoder, bool bit)
{
    const uint8_t carry = decoder->bits_lo >> 63;
    decoder->bits_hi = (decoder->bits_hi << 1) | carry;
    decoder->bits_lo = (decoder->bits_lo << 1) | bit;
    decoder->bit_count++;
}

static uint32_t extract(const SubGhzToyotaFoxfwDecoder *decoder,
                        uint8_t offset, uint8_t length)
{
    uint32_t value = 0;
    const int16_t total = decoder->bit_count;
    for (uint8_t i = 0; i < length; i++) {
        const int16_t pos = total - 1 - (offset + i);
        uint8_t bit = 0;
        if (pos >= 64)
            bit = (decoder->bits_hi >> (pos - 64)) & 1u;
        else if (pos >= 0)
            bit = (decoder->bits_lo >> pos) & 1u;
        value = (value << 1) | bit;
    }
    return value;
}

static bool frame(const SubGhzToyotaFoxfwDecoder *decoder, uint8_t variant,
                  SubGhzToyotaFoxfwSignal *signal)
{
    const uint32_t hop = extract(decoder, 0, 32);
    const uint32_t serial = extract(decoder, 32, 28);
    const uint8_t button = extract(decoder, 60, 4) & 0x0Fu;
    if (serial == 0u || serial == 0x0FFFFFFFu ||
        hop == 0u || hop == 0xFFFFFFFFu ||
        subghz_toyota_foxfw_variant_of_button(button) != variant)
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = ((uint64_t)hop << 32) | ((uint64_t)serial << 4) | button;
    signal->serial = serial;
    signal->button = button;
    signal->bit_count = decoder->bit_count;
    signal->variant = variant;
    if (decoder->bit_count > 64u)
        signal->tail = extract(decoder, 64, decoder->bit_count - 64u);
    return true;
}

static bool decode_b(SubGhzToyotaFoxfwDecoder *decoder,
                     SubGhzToyotaFoxfwSignal *signal)
{
    return decoder->bit_count >= 67u && frame(decoder, decoder->variant, signal);
}

static bool decode_c(SubGhzToyotaFoxfwDecoder *decoder,
                     SubGhzToyotaFoxfwSignal *signal)
{
    if (decoder->bit_count < 66u || !frame(decoder, VARIANT_C, signal))
        return false;
    decoder->variant = VARIANT_C;
    return true;
}

static void start_data_c(SubGhzToyotaFoxfwDecoder *decoder)
{
    decoder->bits_lo = 0;
    decoder->bits_hi = 0;
    decoder->bit_count = 0;
    decoder->have_high = false;
    decoder->step = ToyotaFoxfwDataC;
}

static bool feed_b(SubGhzToyotaFoxfwDecoder *decoder, bool level,
                   uint32_t duration, SubGhzToyotaFoxfwSignal *signal)
{
    if (decoder->step == ToyotaFoxfwPreambleB) {
        if (level) {
            if (near(duration, 200, 60)) {
                decoder->te_last = duration;
                decoder->have_high = true;
            } else {
                c_reset(decoder);
            }
            return false;
        }
        if (!decoder->have_high) {
            c_reset(decoder);
            return false;
        }
        decoder->have_high = false;
        if (duration >= 1700u && duration <= 2200u) {
            if (decoder->preamble_count >= 10u) {
                decoder->bits_lo = 0;
                decoder->bits_hi = 0;
                decoder->bit_count = 0;
                decoder->step = ToyotaFoxfwDataB;
            } else {
                c_reset(decoder);
            }
            return false;
        }
        if (near(duration, 390, 60)) {
            decoder->preamble_count++;
            return false;
        }
        c_reset(decoder);
        return false;
    }
    if (decoder->step != ToyotaFoxfwDataB)
        return false;
    if (duration >= 1700u) {
        const bool found = decode_b(decoder, signal);
        c_reset(decoder);
        return found;
    }
    if (duration < 100u || duration > 500u) {
        c_reset(decoder);
        return false;
    }
    push_bit(decoder, duration > 287u);
    if (decoder->bit_count >= 67u) {
        const bool found = decode_b(decoder, signal);
        c_reset(decoder);
        return found;
    }
    return false;
}

static bool feed_c(SubGhzToyotaFoxfwDecoder *decoder, bool level,
                   uint32_t duration, SubGhzToyotaFoxfwSignal *signal)
{
    if (decoder->step == ToyotaFoxfwPreambleC) {
        if (level) {
            decoder->te_last = duration;
            decoder->have_high = true;
            return false;
        }
        if (!decoder->have_high) {
            c_reset(decoder);
            return false;
        }
        decoder->have_high = false;
        if (duration >= 1050u && duration <= 1500u) {
            if (decoder->preamble_count >= 6u)
                start_data_c(decoder);
            else
                c_reset(decoder);
            return false;
        }
        if (decoder->te_last >= 200u && decoder->te_last <= 550u &&
            duration >= 200u && duration <= 650u) {
            decoder->preamble_count++;
            return false;
        }
        c_reset(decoder);
        return false;
    }
    if (decoder->step != ToyotaFoxfwDataC)
        return false;
    if (level) {
        if (duration >= 200u && duration <= 1050u) {
            if (decoder->bit_count < 68u)
                push_bit(decoder, duration > 600u);
            decoder->have_high = true;
            decoder->te_last = duration;
            return false;
        }
        const bool found = decode_c(decoder, signal);
        c_reset(decoder);
        decoder->variant = VARIANT_C;
        decoder->step = ToyotaFoxfwPreambleC;
        decoder->te_last = duration;
        decoder->have_high = true;
        return found;
    }
    decoder->have_high = false;
    if (duration >= 1050u && duration <= 1500u) {
        const bool found = decode_c(decoder, signal);
        start_data_c(decoder);
        return found;
    }
    if (duration > 1000u) {
        const bool found = decode_c(decoder, signal);
        c_reset(decoder);
        decoder->variant = VARIANT_C;
        decoder->step = ToyotaFoxfwPreambleC;
        return found;
    }
    return false;
}

bool subghz_toyota_foxfw_feed(SubGhzToyotaFoxfwDecoder *decoder, bool level,
                              uint32_t duration, SubGhzToyotaFoxfwSignal *signal)
{
    decoder->just_emitted = false;
    if (decoder->step == ToyotaFoxfwReset) {
        if (!level)
            return false;
        const bool fits_b = near(duration, 200, 60) && duration < 310u;
        const bool fits_c = near(duration, 400, 100) && duration >= 310u;
        if (fits_b || fits_c) {
            decoder->variant = fits_b ? VARIANT_B : VARIANT_C;
            decoder->te_last = duration;
            decoder->have_high = true;
            decoder->preamble_count = 0;
            decoder->step = fits_b ? ToyotaFoxfwPreambleB : ToyotaFoxfwPreambleC;
        }
        return false;
    }
    const bool found = decoder->variant == VARIANT_B
        ? feed_b(decoder, level, duration, signal)
        : decoder->variant == VARIANT_C
            ? feed_c(decoder, level, duration, signal)
            : false;
    decoder->just_emitted = found;
    return found;
}
