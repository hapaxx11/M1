/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_nice_variants.h"
#include "subghz_nice_flor_s.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

#define MAX_WIRE_PAIRS 1200u

static const uint8_t table[32] = {
    0x19, 0x05, 0x3F, 0x61, 0xCB, 0x6D, 0x45, 0x0A,
    0x03, 0x07, 0x40, 0x05, 0x47, 0x86, 0xB4, 0x4A,
    0x29, 0x9E, 0x66, 0xC7, 0x5D, 0x76, 0xAF, 0x65,
    0x3C, 0x4D, 0x8F, 0xAE, 0x67, 0x94, 0x1D, 0x55,
};

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
}

void tearDown(void) {}

static void pair(SubGhzRawPair *out, uint16_t *count, uint32_t high, uint32_t low)
{
    TEST_ASSERT_LESS_THAN_UINT16(MAX_WIRE_PAIRS, *count);
    out[*count].high_us = high;
    out[*count].low_us = low;
    (*count)++;
}

static void bits(SubGhzRawPair *out, uint16_t *count, uint64_t value, uint8_t bit_count)
{
    for (uint8_t i = 0; i < bit_count; i++) {
        const bool bit = ((value >> (bit_count - 1u - i)) & 1u) != 0u;
        pair(out, count, bit ? 1000 : 500, bit ? 500 : 1000);
    }
}

static uint16_t make_wire(SubGhzRawPair *out, uint64_t frame, bool nice_one,
                          bool bad_crc)
{
    uint16_t count = 0;
    pair(out, &count, 1500, 1500);
    bits(out, &count, frame, 52);
    if (nice_one) {
        uint32_t tail = nice_one_tail(frame, 0, 0);
        if (bad_crc)
            tail ^= 0x10u;
        bits(out, &count, tail >> 4, 20);
    }
    pair(out, &count, 1500, 18500);
    return count;
}

static uint64_t decode_frame52_at(const SubGhzRawPair *pairs, uint16_t start)
{
    uint64_t frame = 0;
    for (uint8_t i = 0; i < 52u; i++) {
        const SubGhzRawPair *p = &pairs[start + i];
        TEST_ASSERT_TRUE(p->high_us == 500 || p->high_us == 1000);
        frame = (frame << 1) | (p->high_us == 1000);
    }
    return frame;
}

static uint64_t decode_frame52(const SubGhzRawPair *pairs, uint16_t parcel)
{
    return decode_frame52_at(pairs, parcel * 54u + 1u);
}

static void test_nice_one_golden_tails(void)
{
    TEST_ASSERT_EQUAL_HEX32(0x844660, nice_one_tail(0x5A71338906A10ULL, 4, 0));
    TEST_ASSERT_EQUAL_HEX32(0x8EF010, nice_one_tail(0x1B88CB65B5D9EULL, 14, 14));
    TEST_ASSERT_EQUAL_HEX32(0x8CC710, nice_one_tail(0x2947B2516609CULL, 12, 0));
    TEST_ASSERT_EQUAL_HEX32(0x889930, nice_one_tail(0x633A84237E267ULL, 8, 8));
    TEST_ASSERT_EQUAL_HEX32(0x8AA550, nice_one_tail(0x0A0CD9ABE4E5CULL, 10, 0));
    TEST_ASSERT_EQUAL_HEX32(0x876DB0, nice_one_tail(0xE6EEA2FD80696ULL, 7, 7));
}

static void test_ic_cipher_is_plain_compatible_and_roundtrips(void)
{
    const uint64_t plain = 0x0436C6820444ULL;
    TEST_ASSERT_EQUAL_HEX64(nice_flor_s_encrypt(plain, table),
        nice_flor_s_encrypt_ic(plain, 0xFFFF, table));
    const uint64_t encrypted = nice_flor_s_encrypt_ic(plain, 0x1234, table);
    TEST_ASSERT_EQUAL_HEX64(plain,
        nice_flor_s_decrypt_ic(encrypted, 0x1234, table));
}

static void test_plain_flor_s_waveform_decodes_fields(void)
{
    const uint64_t encrypted = nice_flor_s_encrypt_ic(0x0436C6820444ULL,
                                                       0xFFFF, table);
    const uint64_t frame = ((uint64_t)((2u << 4) | (0x0Fu ^ 2u ^ 3u)) << 44) |
                           encrypted;
    SubGhzRawPair wire[128];
    const uint16_t count = make_wire(wire, frame, false, false);
    NiceVariantSignal signal;
    TEST_ASSERT_FALSE(nice_variants_decode(NULL, 0, table, &signal));
    uint16_t merged[256];
    uint16_t merged_count = 0;
    for (uint16_t i = 0; i < count; i++) {
        if (wire[i].high_us)
            merged[merged_count++] = wire[i].high_us;
        if (wire[i].low_us)
            merged[merged_count++] = wire[i].low_us;
    }
    TEST_ASSERT_TRUE(nice_variants_decode(merged, merged_count, table, &signal));
    TEST_ASSERT_EQUAL_HEX64(frame, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x0436C682, signal.serial);
    TEST_ASSERT_EQUAL_UINT16(0x0444, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    TEST_ASSERT_EQUAL_UINT16(52, signal.bit_count);
    TEST_ASSERT_FALSE(signal.nice_one);
}

static uint16_t make_wire_tail(SubGhzRawPair *out, uint64_t frame,
                               uint32_t tail20)
{
    uint16_t count = 0;
    pair(out, &count, 1500, 1500);
    bits(out, &count, frame, 52);
    bits(out, &count, tail20, 20);
    pair(out, &count, 1500, 18500);
    return count;
}

static void test_nice_one_crc_waveform_and_rejection(void)
{
    const uint64_t frame = 0x1724A7D9A522FULL;
    const uint32_t tail = 0x899D6u;
    const uint64_t wire64 = (frame << 12) | (tail >> 8);
    SubGhzRawPair wire[128];
    uint16_t count = make_wire_tail(wire, frame, tail);
    uint16_t durations[256];
    uint16_t count_durations = 0;
    for (uint16_t i = 0; i < count; i++) {
        durations[count_durations++] = wire[i].high_us;
        durations[count_durations++] = wire[i].low_us;
    }
    NiceVariantSignal signal;
    TEST_ASSERT_TRUE(nice_variants_decode(durations, count_durations, table, &signal));
    TEST_ASSERT_EQUAL_HEX64(wire64, signal.data);
    TEST_ASSERT_EQUAL_UINT8(tail & 0xFFu, signal.extra);
    TEST_ASSERT_EQUAL_UINT16(72, signal.bit_count);
    TEST_ASSERT_TRUE(signal.nice_one);

    count = make_wire_tail(wire, frame, tail ^ 1u);
    count_durations = 0;
    for (uint16_t i = 0; i < count; i++) {
        durations[count_durations++] = wire[i].high_us;
        durations[count_durations++] = wire[i].low_us;
    }
    TEST_ASSERT_FALSE(nice_variants_decode(durations, count_durations, table, &signal));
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

static uint16_t nice_o_g(uint16_t counter)
{
    const uint16_t bits = counter & 0x2222u;
    return counter ^ (bits >> 1) ^ (bits << 1);
}

static void test_nice_one_tx_recomputes_tail_and_next_counter(void)
{
    const uint64_t encrypted = nice_flor_s_encrypt_ic(0x0436C6820444ULL,
                                                       0xFFFF, table);
    const uint64_t frame = ((uint64_t)((2u << 4) | (0x0Fu ^ 2u ^ 3u)) << 44) |
                           encrypted;
    const uint32_t tail = nice_one_tail(frame, 0, 0);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Nice FloR-S");
    params.bit_count = 72;
    params.key_value = (frame << 12) | ((tail >> 12) & 0xFFFu);
    params.nice_one_crc = (tail >> 4) & 0xFFu;
    params.serial = 0x0436C682;
    params.serial_present = true;
    params.cnt = 0x0444;
    params.cnt_present = true;
    params.btn = 2;
    SubGhzRawPair out[1184];
    TEST_ASSERT_EQUAL_UINT32(1184, nice_variants_required_pairs(&params, 1));
    TEST_ASSERT_EQUAL_UINT32(1184,
        nice_variants_encode_with_table(&params, out, 1184, 1, table));
    const uint64_t sent = decode_frame52(out, 0);
    const uint64_t plain = nice_flor_s_decrypt_ic(sent & 0xFFFFFFFFFFFULL,
                                                   0xFFFF, table);
    TEST_ASSERT_EQUAL_UINT16(0x0445, plain & 0xFFFFu);
    const uint32_t sent_tail = nice_one_tail(sent, 0, 0);
    TEST_ASSERT_EQUAL_UINT8((sent_tail >> 4) & 0xFFu,
        nice_one_crc((sent << 12) | ((sent_tail >> 12) & 0xFFFu)));
    for (uint8_t parcel = 0; parcel < 16u; parcel++) {
        uint16_t durations[148];
        uint16_t count = 0;
        for (uint8_t i = 0; i < 74u; i++) {
            const SubGhzRawPair p = out[parcel * 74u + i];
            durations[count++] = p.high_us;
            durations[count++] = p.low_us;
        }
        NiceVariantSignal decoded;
        TEST_ASSERT_TRUE(nice_variants_decode(durations, count, table, &decoded));
        const uint64_t parcel_frame = decode_frame52_at(out, parcel * 74u + 1u);
        const uint32_t parcel_tail = nice_one_tail(parcel_frame, parcel, parcel);
        TEST_ASSERT_EQUAL_HEX64((parcel_frame << 12) | ((parcel_tail >> 12) & 0xFFFu),
                                decoded.data);
        TEST_ASSERT_EQUAL_UINT8((parcel_tail >> 4) & 0xFFu, decoded.extra);
        TEST_ASSERT_EQUAL_HEX32(0x0436C682, decoded.serial);
        TEST_ASSERT_EQUAL_UINT16(0x0445, decoded.counter);
        TEST_ASSERT_EQUAL_UINT8(2, decoded.button);
    }
}

static uint16_t transmitted_counter(uint8_t mode, uint16_t counter)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Nice FloR-S");
    params.bit_count = 52;
    params.key_value = 0x1724A7D9A522FULL;
    params.serial = 0x0436C682;
    params.serial_present = true;
    params.cnt = counter;
    params.cnt_present = true;
    params.btn = 2;
    params.counter_mode = mode;
    SubGhzRawPair out[864];
    TEST_ASSERT_EQUAL_UINT32(864,
        nice_variants_encode_with_table(&params, out, 864, 1, table));
    const uint64_t sent = decode_frame52(out, 0);
    return nice_flor_s_decrypt_ic(sent & 0xFFFFFFFFFFFULL, 0xFFFF, table) & 0xFFFFu;
}

static void test_kat_counter_modes_and_static_replay(void)
{
    TEST_ASSERT_EQUAL_UINT16(0x1234, transmitted_counter(0, 0x1233));
    TEST_ASSERT_EQUAL_UINT16(0, transmitted_counter(0, 0xFFFF));
    TEST_ASSERT_EQUAL_UINT16(0xFFFE, transmitted_counter(1, 0x0010));
    TEST_ASSERT_EQUAL_UINT16(1, transmitted_counter(1, 0xFFFE));
    TEST_ASSERT_EQUAL_UINT16(0, transmitted_counter(2, 5));
    TEST_ASSERT_EQUAL_UINT16(1, transmitted_counter(2, 0));
    TEST_ASSERT_EQUAL_UINT16(0x1234, transmitted_counter(0xFF, 0x1234));
}

static void test_o_code_tx_covers_all_parcels(void)
{
    const uint32_t serial = 0x0ABC123;
    const uint16_t counter = 0x1234;
    uint32_t serial_mask;
    uint16_t ic_mask;
    nice_o_mask(0, &serial_mask, &ic_mask);
    const uint64_t initial_value = ((uint64_t)(serial ^ serial_mask) << 16) |
                                   nice_o_g(counter ^ 0x8B89u);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Nice FloR-S");
    params.bit_count = 52;
    params.key_value = nice_flor_s_encrypt_ic(initial_value, 0x1234u ^ ic_mask, table);
    params.serial = serial;
    params.serial_present = true;
    params.cnt = counter;
    params.cnt_present = true;
    params.btn = 2;
    params.counter_mode = 0xFF;
    params.installer_code = 0x1234;
    params.installer_code_present = true;
    SubGhzRawPair out[864];
    TEST_ASSERT_EQUAL_UINT32(864, nice_variants_required_pairs(&params, 1));
    TEST_ASSERT_EQUAL_UINT32(864,
        nice_variants_encode_with_table(&params, out, 864, 1, table));
    for (uint8_t parcel = 0; parcel < 16u; parcel++) {
        const uint64_t sent = decode_frame52(out, parcel);
        nice_o_mask(parcel, &serial_mask, &ic_mask);
        const uint64_t value = ((uint64_t)(serial ^ serial_mask) << 16) |
                               nice_o_g(counter ^ 0x8B89u);
        const uint64_t expected = ((uint64_t)((2u << 4) | (0x0Fu ^ 2u ^ parcel)) << 44) |
            nice_flor_s_encrypt_ic(value, 0x1234u ^ ic_mask, table);
        TEST_ASSERT_EQUAL_HEX64(expected, sent);
        uint16_t durations[108];
        uint16_t count = 0;
        for (uint8_t i = 0; i < 54u; i++) {
            const SubGhzRawPair p = out[parcel * 54u + i];
            durations[count++] = p.high_us;
            durations[count++] = p.low_us;
        }
        NiceVariantSignal decoded;
        TEST_ASSERT_TRUE(nice_variants_decode(durations, count, table, &decoded));
        TEST_ASSERT_EQUAL_HEX64(expected, decoded.data);
        TEST_ASSERT_EQUAL_UINT16(52, decoded.bit_count);
        TEST_ASSERT_EQUAL_UINT8(2, decoded.button);
        TEST_ASSERT_FALSE(decoded.nice_one);
    }
}

static void test_nice_registry_adapter_and_rejections(void)
{
    const uint64_t encrypted = nice_flor_s_encrypt_ic(0x0436C6820444ULL,
                                                       0xFFFF, table);
    const uint64_t frame = ((uint64_t)((2u << 4) | (0x0Fu ^ 2u ^ 3u)) << 44) |
                           encrypted;
    SubGhzRawPair wire[128];
    const uint16_t count = make_wire(wire, frame, false, false);
    uint16_t durations[256];
    uint16_t count_durations = 0;
    for (uint16_t i = 0; i < count; i++) {
        durations[count_durations++] = wire[i].high_us;
        durations[count_durations++] = wire[i].low_us;
    }
    memcpy(subghz_decenc_ctl.pulse_times, durations,
           count_durations * sizeof(uint16_t));
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_nice_flor_s(NICE_FLOR_S, count_durations));
    TEST_ASSERT_EQUAL_HEX64(frame, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(52, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(NICE_FLOR_S, 1));

    SubGhzKeyParams params = {0};
    params.bit_count = 51;
    TEST_ASSERT_EQUAL_UINT32(0, nice_variants_required_pairs(&params, 1));
    params.bit_count = 52;
    TEST_ASSERT_EQUAL_UINT32(0,
        nice_variants_encode_with_table(&params, wire, 1, 1, NULL));

    const uint64_t captured_encrypted = nice_flor_s_encrypt_ic(0x0436C6820444ULL,
                                                                0xFFFF, table);
    const uint64_t captured = ((uint64_t)((2u << 4) | (0x0Fu ^ 2u ^ 3u)) << 44) |
                              captured_encrypted;
    params.bit_count = 52;
    params.key_value = captured;
    TEST_ASSERT_EQUAL_UINT32(54, nice_variants_encode(&params, wire, 128, 1));
    TEST_ASSERT_EQUAL_HEX64(captured, decode_frame52(wire, 0));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_nice_one_golden_tails);
    RUN_TEST(test_ic_cipher_is_plain_compatible_and_roundtrips);
    RUN_TEST(test_plain_flor_s_waveform_decodes_fields);
    RUN_TEST(test_nice_one_crc_waveform_and_rejection);
    RUN_TEST(test_nice_one_tx_recomputes_tail_and_next_counter);
    RUN_TEST(test_kat_counter_modes_and_static_replay);
    RUN_TEST(test_o_code_tx_covers_all_parcels);
    RUN_TEST(test_nice_registry_adapter_and_rejections);
    return UNITY_END();
}
