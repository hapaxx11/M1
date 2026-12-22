/* See COPYING.txt for license details. */

/* Microchip HCS361/HCS362 codecs adapted from KAT's rtl_433 ports
 * (KAT BSD-3-Clause; rtl_433 reference GPL-2.0). */

#include "subghz_hcs.h"
#include "subghz_blocks_math.h"
#include "subghz_pcm.h"
#include "subghz_keeloq.h"
#include "subghz_keeloq_mfkeys.h"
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
                if (valid && hcs361_frame(bytes, signal)) {
                    signal->variant = v;
                    return true;
                }
            } else {
                const bool parsed = hcs_pwm_data(pulses, count, start, 67,
                                                 te, tolerance, bytes);
                if (parsed) {
                    const bool valid = hcs361_frame(bytes, signal);
                    if (valid) {
                        signal->variant = v;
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
        if (valid && hcs362_frame(bytes, signal)) {
            signal->variant = 1u;
            return true;
        }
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
                if (hcs362_frame(bytes, signal)) {
                    signal->variant = 0u;
                    return true;
                }
            }
        }
    }
    return hcs362_mc_data(pulses, count, signal);
}

static uint64_t hcs_device_key(const KeeLoqMfrEntry *entry, uint32_t fix)
{
    switch (entry->learn_type) {
    case KEELOQ_LEARN_SIMPLE:
        return entry->key;
    case KEELOQ_LEARN_NORMAL:
        return keeloq_learn_normal(fix, entry->key);
    case KEELOQ_LEARN_SECURE:
        return keeloq_learn_secure(fix, 0, entry->key);
    case KEELOQ_LEARN_MAGIC_XOR_TYPE1:
        return keeloq_learn_magic_xor_type1(fix, entry->key);
    case KEELOQ_LEARN_FAAC_SLH:
        return keeloq_learn_faac_slh(0, entry->key);
    case KEELOQ_LEARN_MAGIC_SERIAL_TYPE1:
        return keeloq_learn_magic_serial_type1(fix, entry->key);
    case KEELOQ_LEARN_MAGIC_SERIAL_TYPE2:
        return keeloq_learn_magic_serial_type2(fix, entry->key);
    case KEELOQ_LEARN_MAGIC_SERIAL_TYPE3:
        return keeloq_learn_magic_serial_type3(fix, entry->key);
    default:
        return 0;
    }
}

bool hcs_identify(uint64_t data, char *manufacturer, size_t manufacturer_size,
                  uint16_t *counter)
{
    if (manufacturer && manufacturer_size > 0u) {
        strncpy(manufacturer, "Unknown", manufacturer_size - 1u);
        manufacturer[manufacturer_size - 1u] = '\0';
    }
    if (counter)
        *counter = 0;
    if (keeloq_mfkeys_count() == 0u)
        keeloq_mfkeys_load();
    const uint64_t reversed = subghz_protocol_blocks_reverse_key(data, 64);
    const uint32_t fix = reversed >> 32;
    const uint32_t hop = reversed;
    const uint8_t button = fix >> 28;
    for (uint32_t i = 0; i < keeloq_mfkeys_count(); i++) {
        KeeLoqMfrEntry entry;
        if (!keeloq_mfkeys_get_at(i, &entry))
            continue;
        const uint32_t plain = keeloq_decrypt(hop, hcs_device_key(&entry, fix));
        const uint8_t discriminator = plain >> 16;
        if ((plain >> 28) != button ||
            (discriminator != 0u && discriminator != (fix & 0xFFu)))
            continue;
        if (manufacturer && manufacturer_size > 0u) {
            strncpy(manufacturer, entry.name, manufacturer_size - 1u);
            manufacturer[manufacturer_size - 1u] = '\0';
        }
        if (counter)
            *counter = plain;
        return true;
    }
    return false;
}

static uint8_t hcs_kind(const SubGhzKeyParams *params)
{
    if (!params)
        return 0u;
    if (strcmp(params->protocol, "Microchip-HCS361") == 0 && params->bit_count == 67u)
        return 1u;
    if (strcmp(params->protocol, "Microchip-HCS362") == 0 && params->bit_count == 69u)
        return 2u;
    return 0u;
}

static uint32_t hcs_frame_pairs(uint8_t kind, uint8_t variant)
{
    if (kind == 1u) {
        if (variant >= 6u)
            return 0u;
        if (variant >= 4u)
            return 81u;
        return variant >= 2u ? 78u : 75u;
    }
    if (kind == 2u && variant <= 1u)
        return variant == 0u ? 82u : 154u;
    return 0u;
}

uint32_t hcs_required_pairs(const SubGhzKeyParams *params, uint8_t repetitions)
{
    const uint8_t kind = hcs_kind(params);
    const uint8_t variant = params && params->key2_present
        ? (uint8_t)(params->key2 >> 5) : 0u;
    const uint32_t per_frame = hcs_frame_pairs(kind, variant);
    return repetitions == 0u ? 0u : per_frame * repetitions;
}

static bool hcs_emit(SubGhzRawPair *out, uint32_t *pos, bool level,
                     uint32_t duration)
{
    out[*pos].high_us = level ? duration : 0u;
    out[*pos].low_us = level ? 0u : duration;
    (*pos)++;
    return true;
}

uint32_t hcs_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                    uint32_t max_pairs, uint8_t repetitions)
{
    const uint8_t kind = hcs_kind(params);
    const uint8_t variant = params && params->key2_present
        ? (uint8_t)(params->key2 >> 5) : 0u;
    const uint32_t required = hcs_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;

    char manufacturer[48];
    uint16_t counter;
    if (!hcs_identify(params->key_value, manufacturer, sizeof(manufacturer),
                      &counter))
        return 0u;
    KeeLoqMfrEntry entry;
    if (!keeloq_mfkeys_find(manufacturer, &entry))
        return 0u;
    const uint64_t reversed = subghz_protocol_blocks_reverse_key(params->key_value, 64);
    const uint32_t fix = reversed >> 32;
    const uint32_t hop = reversed;
    const uint64_t device_key = hcs_device_key(&entry, fix);
    uint32_t plain = keeloq_decrypt(hop, device_key);
    plain = (plain & 0xFFFF0000u) | (uint16_t)(counter + 1u);
    const uint32_t next_hop = keeloq_encrypt(plain, device_key);
    const uint64_t data = subghz_protocol_blocks_reverse_key(
        (uint64_t)fix << 32 | next_hop, 64);
    uint8_t bytes[9] = {0};
    for (uint8_t i = 0; i < 8u; i++)
        bytes[i] = (uint8_t)(data >> (56u - i * 8u));

    uint8_t extra = (uint8_t)(params->key2 & 0x1Fu);
    if (kind == 1u) {
        bytes[8] = (uint8_t)((extra & 4u) << 5);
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
        if (extra & 4u)
            crc = crc_battery;
        bytes[8] |= (uint8_t)(crc << 5);
    } else {
        const uint8_t crc = hcs362_crc(bytes);
        extra = (extra & 0x13u) | (uint8_t)((crc & 1u) << 3) |
                (uint8_t)((crc & 2u) << 1);
        bytes[8] = (uint8_t)(extra << 3);
    }

    uint32_t pos = 0;
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        if (kind == 1u) {
            const Hcs361Variant *mode = &hcs361_variants[variant];
            const uint32_t te = mode->te;
            if (mode->piwm) {
                for (uint8_t i = 0; i < 12u; i++)
                    hcs_emit(out, &pos, (i & 1u) == 0u,
                             (i & 1u) == 0u ? te : te * 2u);
            } else {
                const uint8_t preamble = mode->sync ? 6u : 10u;
                for (uint8_t i = 0; i < preamble; i++) {
                    out[pos].high_us = te;
                    out[pos++].low_us = !mode->sync && i + 1u == preamble
                        ? te * 10u : te * 2u;
                }
            }
            if (mode->sync || mode->piwm) {
                out[pos].high_us = te * 10u;
                out[pos++].low_us = te * 10u;
            }
            for (uint8_t bit = 0; bit < 67u; bit++) {
                const bool value = ((bytes[bit / 8u] >> (7u - bit % 8u)) & 1u) != 0u;
                if (mode->piwm) {
                    hcs_emit(out, &pos, (bit & 1u) == 0u, value ? te : te * 2u);
                } else {
                    out[pos].high_us = value ? te : te * 2u;
                    out[pos++].low_us = value ? te * 2u : te;
                }
            }
        } else if (variant == 0u) {
            for (uint8_t i = 0; i < 12u; i++) {
                out[pos].high_us = 200u;
                out[pos++].low_us = i == 11u ? 600u : 200u;
            }
            for (uint8_t bit = 0; bit < 69u; bit++) {
                const bool value = ((bytes[bit / 8u] >> (7u - bit % 8u)) & 1u) != 0u;
                out[pos].high_us = value ? 200u : 400u;
                out[pos++].low_us = value ? 400u : 200u;
            }
        } else {
            for (uint8_t i = 0; i < 12u; i++) {
                out[pos].high_us = 214u;
                out[pos++].low_us = i == 11u ? 856u : 214u;
            }
            hcs_emit(out, &pos, true, 214u);
            hcs_emit(out, &pos, false, 214u);
            for (uint8_t bit = 0; bit < 69u; bit++) {
                const bool value = ((bytes[bit / 8u] >> (7u - bit % 8u)) & 1u) != 0u;
                hcs_emit(out, &pos, value, 214u);
                hcs_emit(out, &pos, !value, 214u);
            }
            hcs_emit(out, &pos, true, 214u);
        }
        hcs_emit(out, &pos, false, 50000u);
    }
    return pos;
}
