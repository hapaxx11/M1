/* See COPYING.txt for license details. */

/* Nice One and O-Code behavior adapted from KAT's Nice FloR-S codec
 * (KAT BSD-3-Clause; protocol references GPL). */

#include "subghz_nice_variants.h"
#include "subghz_nice_flor_s.h"
#include "subghz_nice_flor_s_table_builtin.h"
#include <string.h>

#define NICE_TE_SHORT       500u
#define NICE_TE_LONG        1000u
#define NICE_DELTA          300u
#define NICE_PARCELS        16u
#define NICE_IC_PLAIN       0xFFFFu
#define NICE_MASK_44        0xFFFFFFFFFFFULL
#define NICE_MASK_52        0xFFFFFFFFFFFFFULL
#define NICE_O_CNT_C        0x8B89u

static bool nice_match(uint32_t value, uint32_t expected)
{
    return value >= expected ? value - expected <= NICE_DELTA
                             : expected - value <= NICE_DELTA;
}

uint8_t nice_one_crc(uint64_t wire64)
{
    uint8_t crc_data = 0xFF;
    for (int8_t i = 63; i >= 0; i--) {
        const uint8_t crc = ((wire64 >> i) & 1u) ? crc_data ^ 1u : crc_data;
        crc_data >>= 1;
        if (crc & 1u)
            crc_data ^= 0x97u;
    }
    uint8_t reversed = 0;
    for (uint8_t i = 0; i < 8u; i++) {
        reversed = (reversed << 1) | (crc_data & 1u);
        crc_data >>= 1;
    }
    return reversed;
}

uint32_t nice_one_tail(uint64_t frame, uint8_t parcel, uint8_t hold)
{
    uint8_t p[10] = {0};
    for (uint8_t i = 0; i < 7u; i++)
        p[i] = frame >> (48u - i * 8u);
    p[1] = (p[1] & 0x0Fu) | ((0x0Fu ^ (p[0] & 0x0Fu) ^ parcel) << 4);
    uint8_t k = parcel < 4u ? 0x8F : 0x80;
    k ^= parcel;
    p[7] = k;
    p[8] = (hold ? 0x10u : 0u) ^ (k << 4);
    const uint64_t wire64 = ((uint64_t)(p[0] & 0x0Fu) << 60) |
        (((uint64_t)p[1] << 56) | ((uint64_t)p[2] << 48) |
         ((uint64_t)p[3] << 40) | ((uint64_t)p[4] << 32) |
         ((uint64_t)p[5] << 24) | ((uint64_t)p[6] << 16) |
         ((uint64_t)p[7] << 8) | p[8]) >> 4;
    const uint8_t crc = nice_one_crc(wire64);
    p[8] |= crc >> 4;
    p[9] = crc << 4;
    return ((uint32_t)p[7] << 16) | ((uint32_t)p[8] << 8) | p[9];
}

static void nice_o_mask(uint8_t parcel, uint32_t *serial_mask, uint16_t *ic_mask)
{
    const uint32_t n = parcel;
    const uint32_t a = (0x0Eu - n) & 0x0Fu;
    const uint32_t b = n + 2u;
    const uint32_t odd = n & 1u;
    const uint32_t c = b + (odd << 1);
    const uint32_t bn = b & 0x0Fu;
    const uint32_t cn = c & 0x0Fu;
    uint32_t mask = (a << 8) | (bn << 4) | (bn << 20) |
                    (a << 24) | cn | (cn << 16);
    mask |= ((((b ^ (0x0Eu - n) ^ c) & 0x0Fu) + (odd << 2)) << 12) & 0xFFFFu;
    *serial_mask = mask & 0x0FFFFFFFu;
    *ic_mask = ((mask & 0xFFu) << 8) | ((mask >> 8) & 0xFFu);
}

static uint16_t nice_o_cnt_g(uint16_t counter)
{
    const uint16_t bits = counter & 0x2222u;
    return counter ^ (bits >> 1) ^ (bits << 1);
}

static uint16_t nice_o_cnt_swap(uint16_t counter)
{
    return nice_o_cnt_g(counter) ^ NICE_O_CNT_C;
}

static uint16_t nice_o_cnt_enc(uint16_t counter)
{
    return nice_o_cnt_g(counter ^ NICE_O_CNT_C);
}

static uint8_t nice_o_parcel(uint64_t frame)
{
    return (((frame >> 48) ^ (frame >> 44) ^ 0x0Fu) & 0x0Fu);
}

bool nice_variants_decode(const uint16_t *pulses, uint16_t count,
                          const uint8_t *table, NiceVariantSignal *signal)
{
    if (!pulses || !signal)
        return false;
    for (uint16_t start = 0; start + 3u < count; start++) {
        if ((start & 1u) != 0u || !nice_match(pulses[start], 1500) ||
            !nice_match(pulses[start + 1u], 1500))
            continue;
        uint8_t bytes[9] = {0};
        uint16_t bits = 0;
        uint16_t position = start + 2u;
        while (position + 1u < count && bits < 72u) {
            const uint16_t high = pulses[position];
            const uint16_t low = pulses[position + 1u];
            bool bit;
            if (nice_match(high, NICE_TE_LONG) && nice_match(low, NICE_TE_SHORT))
                bit = true;
            else if (nice_match(high, NICE_TE_SHORT) && nice_match(low, NICE_TE_LONG))
                bit = false;
            else
                break;
            if (bit)
                bytes[bits / 8u] |= 1u << (7u - bits % 8u);
            bits++;
            position += 2u;
        }
        if (bits != 52u && bits != 72u)
            continue;
        const uint64_t wire64 = ((uint64_t)bytes[0] << 56) |
            ((uint64_t)bytes[1] << 48) | ((uint64_t)bytes[2] << 40) |
            ((uint64_t)bytes[3] << 32) | ((uint64_t)bytes[4] << 24) |
            ((uint64_t)bytes[5] << 16) | ((uint64_t)bytes[6] << 8) | bytes[7];
        if (bits == 72u) {
            if (nice_one_crc(wire64) != bytes[8])
                continue;
        }

        uint64_t frame = 0;
        for (uint8_t i = 0; i < 52u; i++)
            frame = (frame << 1) | ((bytes[i / 8u] >> (7u - i % 8u)) & 1u);
        memset(signal, 0, sizeof(*signal));
        signal->data = bits == 72u ? wire64 : frame;
        signal->extra = bits == 72u ? bytes[8] : 0u;
        signal->bit_count = bits;
        signal->nice_one = bits == 72u;
        signal->button = frame >> 48;
        if (table) {
            const uint64_t plain = nice_flor_s_decrypt_ic(frame & NICE_MASK_44,
                                                           NICE_IC_PLAIN, table);
            signal->serial = (plain >> 16) & 0x0FFFFFFFu;
            signal->counter = plain;
        }
        return true;
    }
    return false;
}

uint32_t nice_variants_required_pairs(const SubGhzKeyParams *params,
                                      uint8_t repetitions)
{
    if (!params || repetitions == 0u ||
        (params->bit_count != 52u && params->bit_count != 72u))
        return 0;
    const uint32_t pairs = params->bit_count == 72u ? 74u : 54u;
    return pairs * NICE_PARCELS * repetitions;
}

static bool nice_pair(SubGhzRawPair *out, uint32_t *index, uint32_t capacity,
                      uint32_t high, uint32_t low)
{
    if (*index >= capacity)
        return false;
    out[*index].high_us = high;
    out[*index].low_us = low;
    (*index)++;
    return true;
}

static bool nice_bits(SubGhzRawPair *out, uint32_t *index, uint32_t capacity,
                      uint64_t value, uint8_t bits)
{
    for (uint8_t i = 0; i < bits; i++) {
        const bool bit = ((value >> (bits - 1u - i)) & 1u) != 0u;
        if (!nice_pair(out, index, capacity, bit ? NICE_TE_LONG : NICE_TE_SHORT,
                       bit ? NICE_TE_SHORT : NICE_TE_LONG))
            return false;
    }
    return true;
}

uint32_t nice_variants_encode_with_table(const SubGhzKeyParams *params,
                                         SubGhzRawPair *out, uint32_t max_pairs,
                                         uint8_t repetitions, const uint8_t *table)
{
    if (!params || !out || !table ||
        nice_variants_required_pairs(params, repetitions) > max_pairs)
        return 0;
    const bool nice_one = params->bit_count == 72u;
    const bool o_code = params->installer_code_present;
    const uint64_t frame = (nice_one ? params->key_value >> 12
                                    : params->key_value) & NICE_MASK_52;
    uint32_t serial_mask = 0;
    uint16_t ic_mask = 0;
    if (o_code)
        nice_o_mask(nice_o_parcel(frame), &serial_mask, &ic_mask);
    const uint16_t installer = o_code ? params->installer_code : NICE_IC_PLAIN;
    const uint64_t plain = nice_flor_s_decrypt_ic(frame & NICE_MASK_44,
                                                   installer ^ ic_mask, table);
    uint32_t serial = params->serial_present ? params->serial
        : ((plain >> 16) ^ serial_mask) & 0x0FFFFFFFu;
    uint16_t counter = params->cnt_present ? params->cnt
        : o_code ? nice_o_cnt_swap(plain) : plain;
    switch (params->counter_mode) {
    case 0u:
        counter++;
        break;
    case 1u:
        counter = counter == 0xFFFEu ? 1u : 0xFFFEu;
        break;
    case 0xFFu:
        break;
    default:
        counter = counter >= 1u ? 0u : 1u;
        break;
    }
    uint8_t button = params->btn >= 1u && params->btn <= 15u ? params->btn
        : (plain >> 48) & 0x0Fu;
    if (button == 0u)
        button = frame >> 48;

    uint32_t index = 0;
    for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
        for (uint8_t parcel = 0; parcel < NICE_PARCELS; parcel++) {
            uint64_t encrypted;
            if (o_code) {
                nice_o_mask(parcel, &serial_mask, &ic_mask);
                const uint64_t value = ((uint64_t)((serial ^ serial_mask) & 0x0FFFFFFFu) << 16) |
                                       nice_o_cnt_enc(counter);
                encrypted = nice_flor_s_encrypt_ic(value, installer ^ ic_mask, table);
            } else {
                encrypted = nice_flor_s_encrypt_ic(((uint64_t)serial << 16) | counter,
                                                   NICE_IC_PLAIN, table);
            }
            const uint8_t header = (button << 4) | (0x0Fu ^ button ^ parcel);
            const uint64_t parcel_frame = ((uint64_t)header << 44) |
                                          (encrypted & NICE_MASK_44);
            if (!nice_pair(out, &index, max_pairs, 1500, 1500) ||
                !nice_bits(out, &index, max_pairs, parcel_frame, 52) ||
                (nice_one && !nice_bits(out, &index, max_pairs,
                                        nice_one_tail(parcel_frame, parcel, parcel) >> 4,
                                        20)) ||
                !nice_pair(out, &index, max_pairs, 1500, 18500))
                return 0;
        }
    }
    return index;
}

uint32_t nice_variants_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                              uint32_t max_pairs, uint8_t repetitions)
{
    if (nice_flor_s_table_builtin_available())
        return nice_variants_encode_with_table(params, out, max_pairs, repetitions,
                                               nice_flor_s_table_builtin);
    if (!params || !out || repetitions == 0u ||
        (params->bit_count != 52u && params->bit_count != 72u))
        return 0;
    const bool nice_one = params->bit_count == 72u;
    const uint64_t frame = (nice_one ? params->key_value >> 12
                                    : params->key_value) & NICE_MASK_52;
    uint32_t index = 0;
    if (!nice_pair(out, &index, max_pairs, 1500, 1500) ||
        !nice_bits(out, &index, max_pairs, frame, 52))
        return 0;
    if (nice_one) {
        const uint32_t tail = ((params->key_value & 0xFFFu) << 8) |
                              params->nice_one_crc;
        if (!nice_bits(out, &index, max_pairs, tail, 20))
            return 0;
    }
    if (!nice_pair(out, &index, max_pairs, 1500, 18500))
        return 0;
    return index;
}
