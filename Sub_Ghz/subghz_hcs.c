/* See COPYING.txt for license details. */

/* Microchip HCS361/HCS362 codecs adapted from KAT's rtl_433 ports
 * (KAT BSD-3-Clause; rtl_433 reference GPL-2.0). */

#include "subghz_hcs.h"
#include "subghz_blocks_math.h"
#include "subghz_pcm.h"
#include <string.h>

static bool hcs_match(uint32_t value, uint32_t expected, uint32_t tolerance)
{
    return DURATION_DIFF(value, expected) <= tolerance;
}

static void hcs_add_bit(uint8_t *bytes, uint16_t bit, bool value)
{
    if (value)
        bytes[bit / 8u] |= 1u << (7u - bit % 8u);
}

static bool hcs_plausible(const uint8_t *bytes, uint32_t serial, bool allow_zero)
{
    const uint32_t hop = ((uint32_t)bytes[0] << 24) |
                         ((uint32_t)bytes[1] << 16) |
                         ((uint32_t)bytes[2] << 8) | bytes[3];
    const unsigned zeros = (unsigned)__builtin_popcount(hop);
    const unsigned ones = (unsigned)__builtin_popcount(~hop);
    return zeros > 3u && ones > 3u && serial != 0x0FFFFFFFu &&
           (allow_zero || serial != 0u);
}

static bool hcs_fields(const uint8_t *bytes, HcsSignal *signal, uint8_t bits)
{
    uint64_t data = 0;
    for (uint8_t i = 0; i < 8u; i++)
        data = (data << 8) | bytes[i];
    const uint32_t fix = subghz_protocol_blocks_reverse_key(data, 64) >> 32;
    signal->data = data;
    signal->serial = fix & 0x0FFFFFFFu;
    signal->button = fix >> 28;
    signal->bit_count = bits;
    return hcs_plausible(bytes, signal->serial, bits == 69u);
}

static bool hcs361_frame(const uint8_t *bytes, HcsSignal *signal)
{
    bool all_ff = true;
    for (uint8_t i = 0; i < 8u; i++)
        all_ff &= bytes[i] == 0xFFu;
    if (all_ff)
        return false;
    const uint8_t actual = (bytes[8] >> 5) & 3u;
    uint8_t crc = 0;
    uint8_t crc_battery = 0;
    for (uint8_t i = 0; i < 65u; i++) {
        const uint8_t bit = (bytes[i / 8u] >> (7u - i % 8u)) & 1u;
        const uint8_t crc_bit = ((crc >> 1) ^ bit) & 1u;
        if (i == 64u) {
            const uint8_t alternate = ((crc >> 1) ^ (bit ^ 1u)) & 1u;
            crc_battery = alternate | (((alternate ^ crc) << 1) & 2u);
        }
        crc = crc_bit | (((crc_bit ^ crc) << 1) & 2u);
    }
    if (actual != crc && actual != crc_battery)
        return false;
    if (!hcs_fields(bytes, signal, 67))
        return false;
    signal->extra = (bytes[8] >> 5) & 7u;
    return true;
}

static uint8_t hcs362_crc(const uint8_t *bytes)
{
    uint8_t crc0 = 0;
    uint8_t crc1 = 0;
    for (uint8_t i = 0; i < 65u; i++) {
        const uint8_t bit = (bytes[i / 8u] >> (7u - i % 8u)) & 1u;
        const uint8_t next1 = crc0 ^ bit;
        const uint8_t next0 = crc0 ^ bit ^ crc1;
        crc0 = next0;
        crc1 = next1;
    }
    return (crc1 << 1) | crc0;
}

static bool hcs362_frame(const uint8_t *bytes, HcsSignal *signal)
{
    bool all_ff = true;
    for (uint8_t i = 1; i < 8u; i++)
        all_ff &= bytes[i] == 0xFFu;
    const uint8_t actual = ((bytes[8] >> 6) & 1u) |
                           (((bytes[8] >> 5) & 1u) << 1);
    if (all_ff || actual != hcs362_crc(bytes) || !hcs_fields(bytes, signal, 69))
        return false;
    signal->extra = bytes[8] >> 3;
    return true;
}

static bool hcs_pwm_data(const uint16_t *pulses, uint16_t count,
                         uint16_t start, uint8_t bits, uint16_t te,
                         uint16_t tolerance, uint8_t *bytes)
{
    if ((uint32_t)start + (uint32_t)bits * 2u > count)
        return false;
    memset(bytes, 0, 9);
    for (uint8_t bit = 0; bit < bits; bit++) {
        const uint16_t high = pulses[start + bit * 2u];
        const uint16_t low = pulses[start + bit * 2u + 1u];
        const bool last = bit + 1u == bits;
        if (hcs_match(high, te, tolerance) &&
            (hcs_match(low, te * 2u, tolerance) || (last && low >= te * 2u)))
            hcs_add_bit(bytes, bit, true);
        else if (hcs_match(high, te * 2u, tolerance) &&
                 (hcs_match(low, te, tolerance) || (last && low >= te)))
            hcs_add_bit(bytes, bit, false);
        else
            return false;
    }
    return true;
}

static bool hcs_pwm_preamble(const uint16_t *pulses, uint16_t end,
                             uint16_t te, uint16_t tolerance, uint8_t *count)
{
    uint16_t start = 0;
    for (uint16_t i = 1; i < end; i += 2u) {
        if (pulses[i] > te * 4u)
            start = i + 1u;
    }
    if (start >= end)
        return false;
    uint8_t pulses_seen = 0;
    for (uint16_t i = start; i < end; i += 2u) {
        if (!hcs_match(pulses[i], te, tolerance))
            return false;
        pulses_seen++;
    }
    *count = pulses_seen;
    return pulses_seen > 0u;
}

typedef struct {
    uint16_t te;
    uint8_t tolerance;
    bool sync;
    bool piwm;
} Hcs361Variant;

static const Hcs361Variant hcs361_variants[] = {
    {400, 140, true, false}, {200, 70, true, false},
    {200, 140, false, false}, {100, 70, false, false},
    {400, 140, false, true}, {200, 70, false, true},
};

static bool hcs361_piwm_preamble(const uint16_t *pulses, uint16_t end,
                                 uint16_t te, uint16_t tolerance)
{
    uint16_t start = 0;
    for (uint16_t i = 1; i < end; i += 2u) {
        if (pulses[i] > te * 4u)
            start = i + 1u;
    }
    if (start >= end || ((end - start) & 1u) != 0u)
        return false;
    for (uint16_t i = start; i < end; i++) {
        const uint16_t expected = ((i - start) & 1u) == 0u ? te : te * 2u;
        if (!hcs_match(pulses[i], expected, tolerance))
            return false;
    }
    return true;
}

bool hcs361_decode(const uint16_t *pulses, uint16_t count, HcsSignal *signal)
{
    if (!pulses || !signal)
        return false;
    for (uint8_t v = 0; v < sizeof(hcs361_variants) / sizeof(hcs361_variants[0]); v++) {
        const Hcs361Variant *variant = &hcs361_variants[v];
        const uint16_t te = variant->te;
        const uint16_t tolerance = variant->tolerance;
        for (uint16_t i = 0; i + 1u < count; i++) {
            uint16_t start;
            bool preamble = false;
            if (variant->piwm) {
                if ((i & 1u) != 0u || !hcs_match(pulses[i], te * 10u, tolerance) ||
                    !hcs_match(pulses[i + 1u], te * 10u, tolerance))
                    continue;
                preamble = hcs361_piwm_preamble(pulses, i, te, tolerance);
                start = i + 2u;
            } else if (variant->sync) {
                if ((i & 1u) != 0u || !hcs_match(pulses[i], te * 10u, tolerance) ||
                    !hcs_match(pulses[i + 1u], te * 10u, tolerance))
                    continue;
                uint8_t pre_count;
                preamble = hcs_pwm_preamble(pulses, i, te, tolerance, &pre_count);
                start = i + 2u;
            } else {
                if ((i & 1u) == 0u || !hcs_match(pulses[i], te * 10u, tolerance) ||
                    !hcs_match(pulses[i - 1u], te, tolerance))
                    continue;
                uint8_t pre_count;
                preamble = hcs_pwm_preamble(pulses, i, te, tolerance, &pre_count);
                start = i + 1u;
            }
            if (!preamble)
                continue;
            uint8_t bytes[9];
            if (variant->piwm) {
                if ((uint32_t)start + 67u > count)
                    continue;
                memset(bytes, 0, sizeof(bytes));
                bool valid = true;
                for (uint8_t bit = 0; bit < 67u; bit++) {
                    if (hcs_match(pulses[start + bit], te, tolerance))
                        hcs_add_bit(bytes, bit, true);
                    else if (!hcs_match(pulses[start + bit], te * 2u, tolerance))
                        valid = false;
                    if (!valid)
                        break;
                }
                if (valid && hcs361_frame(bytes, signal))
                    return true;
            } else {
                const bool parsed = hcs_pwm_data(pulses, count, start, 67,
                                                 te, tolerance, bytes);
                if (parsed) {
                    const bool valid = hcs361_frame(bytes, signal);
                    if (valid) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

static bool hcs362_mc_data(const uint16_t *pulses, uint16_t count,
                           HcsSignal *signal)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        uint8_t raw[18];
        const uint16_t raw_bits = subghz_pcm_extract(
            pulses, count, 214, 50, 900, 0xAAAAAAu, 24, phase != 0u,
            raw, 144);
        uint16_t start = 0;
        while (start < raw_bits &&
               ((raw[start / 8u] >> (7u - start % 8u)) & 1u) == 0u)
            start++;
        if (start < 3u || start + 2u + 69u * 2u > raw_bits ||
            ((raw[start / 8u] >> (7u - start % 8u)) & 1u) == 0u)
            continue;
        start++;
        if (((raw[start / 8u] >> (7u - start % 8u)) & 1u) != 0u)
            continue;
        start++;
        uint8_t bytes[9] = {0};
        bool valid = true;
        for (uint8_t bit = 0; bit < 69u; bit++) {
            const uint16_t first_bit = start + bit * 2u;
            const bool first = ((raw[first_bit / 8u] >> (7u - first_bit % 8u)) & 1u) != 0u;
            const uint16_t second_bit = first_bit + 1u;
            const bool second = ((raw[second_bit / 8u] >> (7u - second_bit % 8u)) & 1u) != 0u;
            if (first == second) {
                valid = false;
                break;
            }
            hcs_add_bit(bytes, bit, first);
        }
        if (valid && hcs362_frame(bytes, signal))
            return true;
    }
    return false;
}

bool hcs362_decode(const uint16_t *pulses, uint16_t count, HcsSignal *signal)
{
    if (!pulses || !signal)
        return false;
    for (uint16_t i = 1; i < count; i += 2u) {
        uint8_t pre_count = 0;
        if (hcs_match(pulses[i], 600, 50) && hcs_match(pulses[i - 1u], 200, 50) &&
            hcs_pwm_preamble(pulses, i, 200, 50, &pre_count) && pre_count == 12u) {
            uint8_t bytes[9];
            if (hcs_pwm_data(pulses, count, i + 1u, 69, 200, 50, bytes)) {
                if (hcs362_frame(bytes, signal))
                    return true;
            }
        }
    }
    return hcs362_mc_data(pulses, count, signal);
}
