/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "m1_sub_ghz_decenc.h"
#include "subghz_fiat_v2.h"

extern uint32_t m1_fiat_v1_bcm_generate_authenticator(uint32_t uid,
                                                      uint8_t button,
                                                      uint16_t control,
                                                      const uint8_t key[6],
                                                      uint32_t epoch);

static const uint8_t known_key[6] = {0xB7, 0x92, 0x80, 0xAE, 0xCC, 0x37};

void setUp(void) { memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl)); }
void tearDown(void) {}

static void assert_current_raw(const uint8_t expected[FIAT_V2_WIRE_BYTES])
{
    uint8_t actual[FIAT_V2_WIRE_BYTES];
    for (uint8_t i = 0; i < 8u; i++)
        actual[i] = (uint8_t)(subghz_decenc_ctl.n64_decodedvalue >> (56u - i * 8u));
    for (uint8_t i = 8u; i < FIAT_V2_WIRE_BYTES; i++)
        actual[i] = (uint8_t)(subghz_decenc_ctl.n32_key2 >> ((13u - i) * 8u));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, actual, FIAT_V2_WIRE_BYTES);
}

static void decode_first_frame(const SubGhzRawPair *out, uint32_t pair_count)
{
    uint16_t count = 0;
    for (uint32_t i = 128; i < pair_count; i++)
    {
        subghz_decenc_ctl.pulse_times[count++] = out[i].high_us;
        subghz_decenc_ctl.pulse_times[count++] = out[i].low_us;
        if (out[i].low_us >= 900u)
            break;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_fiat_v2(FIAT_V2, count));
}

static void make_raw(uint8_t raw[FIAT_V2_WIRE_BYTES])
{
    memset(raw, 0, FIAT_V2_WIRE_BYTES);
    raw[1] = 0x01;
    raw[2] = 0x12; raw[3] = 0x34; raw[4] = 0x56; raw[5] = 0x78;
    raw[6] = 0x00;
    raw[7] = 0x80;
    raw[8] = 0x00;
}

static void set_nonfca_counter(uint8_t *raw, uint16_t counter)
{
    const uint16_t wire = (uint16_t)(~counter & 0x07FFu);
    raw[7] = (raw[7] & 0xC0u) | ((wire >> 5) & 0x3Fu);
    raw[8] = (raw[8] & 0x07u) | ((wire & 0x1Fu) << 3);
}

static void test_unknown_key_replays_exact_frame(void)
{
    uint8_t raw[FIAT_V2_WIRE_BYTES];
    make_raw(raw);
    set_nonfca_counter(raw, 0x123);
    raw[9] = 0xDE; raw[10] = 0xAD; raw[11] = 0xBE; raw[12] = 0xEF;

    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Fiat V2");
    params.bit_count = FIAT_V2_WIRE_BITS;
    memcpy(params.extra, raw, sizeof(raw));

    SubGhzRawPair out[FIAT_V2_MAX_PAIRS];
    const uint32_t count = subghz_fiat_v2_encode(&params, out,
                                                 FIAT_V2_MAX_PAIRS, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(FIAT_V2_MAX_PAIRS, count);

    decode_first_frame(out, count);
    assert_current_raw(raw);
}

static void test_known_key_advances_counter_and_hop(void)
{
    uint8_t raw[FIAT_V2_WIRE_BYTES];
    make_raw(raw);
    set_nonfca_counter(raw, 0x123);
    const uint32_t hop = m1_fiat_v1_bcm_generate_authenticator(
        0x12345678, 2, 0x123, known_key, 0);
    raw[9] = (uint8_t)(hop >> 24);
    raw[10] = (uint8_t)(hop >> 16);
    raw[11] = (uint8_t)(hop >> 8);
    raw[12] = (uint8_t)hop;

    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Fiat V2");
    params.bit_count = FIAT_V2_WIRE_BITS;
    params.cnt = 0x123;
    params.cnt_present = true;
    params.btn = 2;
    memcpy(params.extra, raw, sizeof(raw));

    SubGhzRawPair out[FIAT_V2_MAX_PAIRS];
    const uint32_t count = subghz_fiat_v2_encode(&params, out,
                                                 FIAT_V2_MAX_PAIRS, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);

    decode_first_frame(out, count);
    TEST_ASSERT_EQUAL_HEX32(0x124, subghz_decenc_ctl.n32_rollingcode);

    const uint32_t expected_hop = m1_fiat_v1_bcm_generate_authenticator(
        0x12345678, 2, 0x124, known_key, 0);
    uint8_t expected[FIAT_V2_WIRE_BYTES];
    make_raw(expected);
    set_nonfca_counter(expected, 0x124);
    expected[9] = (uint8_t)(expected_hop >> 24);
    expected[10] = (uint8_t)(expected_hop >> 16);
    expected[11] = (uint8_t)(expected_hop >> 8);
    expected[12] = (uint8_t)expected_hop;
    assert_current_raw(expected);
}

static void test_imported_key_advances_counter_and_hop(void)
{
    const uint8_t imported[6] = {0xDE, 0x9C, 0x28, 0x13, 0xE9, 0x9B};
    uint8_t raw[FIAT_V2_WIRE_BYTES];
    make_raw(raw);
    set_nonfca_counter(raw, 0x123);
    const uint32_t hop = m1_fiat_v1_bcm_generate_authenticator(
        0x12345678, 2, 0x123, imported, 0);
    raw[9] = (uint8_t)(hop >> 24);
    raw[10] = (uint8_t)(hop >> 16);
    raw[11] = (uint8_t)(hop >> 8);
    raw[12] = (uint8_t)hop;

    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Fiat V2");
    params.bit_count = FIAT_V2_WIRE_BITS;
    params.cnt = 0x123;
    params.cnt_present = true;
    params.btn = 2;
    memcpy(params.extra, raw, sizeof(raw));
    memcpy(params.hitag2_key, imported, 6);
    params.hitag2_key_present = true;

    SubGhzRawPair out[FIAT_V2_MAX_PAIRS];
    const uint32_t count = subghz_fiat_v2_encode(&params, out,
                                                 FIAT_V2_MAX_PAIRS, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);
    decode_first_frame(out, count);
    TEST_ASSERT_EQUAL_HEX32(0x124, subghz_decenc_ctl.n32_rollingcode);
    const uint32_t expected_hop = m1_fiat_v1_bcm_generate_authenticator(
        0x12345678, 2, 0x124, imported, 0);
    uint8_t expected[FIAT_V2_WIRE_BYTES];
    make_raw(expected);
    set_nonfca_counter(expected, 0x124);
    expected[9] = (uint8_t)(expected_hop >> 24);
    expected[10] = (uint8_t)(expected_hop >> 16);
    expected[11] = (uint8_t)(expected_hop >> 8);
    expected[12] = (uint8_t)expected_hop;
    assert_current_raw(expected);
}

static void test_real_fca_flags_replay_without_inventing_a_hop(void)
{
    uint8_t raw[FIAT_V2_WIRE_BYTES] = {0};
    raw[1] = 0x01;
    raw[2] = 0x12; raw[3] = 0x34; raw[4] = 0x56; raw[5] = 0x78;
    raw[6] = 0x7F; raw[7] = 0xBB; raw[8] = 0x20; raw[9] = 0x18;
    const uint32_t hop = m1_fiat_v1_bcm_generate_authenticator(
        0x12345678, 2, 0x1F9, known_key, 0);
    raw[10] = (uint8_t)(hop >> 24);
    raw[11] = (uint8_t)(hop >> 16);
    raw[12] = (uint8_t)(hop >> 8);
    raw[13] = (uint8_t)hop;

    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Fiat V2");
    params.bit_count = FIAT_V2_WIRE_BITS;
    params.cnt = 0x123;
    params.cnt_present = true;
    params.btn = 3;
    memcpy(params.extra, raw, sizeof(raw));
    SubGhzRawPair out[FIAT_V2_MAX_PAIRS];
    const uint32_t count = subghz_fiat_v2_encode(&params, out,
                                                 FIAT_V2_MAX_PAIRS, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);
    decode_first_frame(out, count);
    assert_current_raw(raw);
}

static void test_maserati_replay_preserves_checked_frame(void)
{
    uint8_t raw[FIAT_V2_WIRE_BYTES] = {0};
    raw[1] = 0x01;
    raw[2] = 0x5C; raw[3] = 0x34; raw[4] = 0x56; raw[5] = 0x78;
    raw[6] = 0x10; raw[7] = 0x44; raw[8] = 0x14;
    raw[12] = 0xC4; raw[13] = 0x02;

    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Fiat V2");
    params.bit_count = FIAT_V2_WIRE_BITS;
    params.cnt = 0x123;
    params.cnt_present = true;
    params.btn = 2;
    memcpy(params.extra, raw, sizeof(raw));
    SubGhzRawPair out[FIAT_V2_MAX_PAIRS];
    const uint32_t count = subghz_fiat_v2_encode(&params, out,
                                                 FIAT_V2_MAX_PAIRS, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);
    decode_first_frame(out, count);
    assert_current_raw(raw);
}

static void test_invalid_raw_is_rejected(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Fiat V2");
    params.bit_count = FIAT_V2_WIRE_BITS;
    SubGhzRawPair out[FIAT_V2_MAX_PAIRS];
    TEST_ASSERT_EQUAL_UINT32(FIAT_V2_MAX_PAIRS,
                             subghz_fiat_v2_required_pairs(&params, 1));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_fiat_v2_encode(&params, out,
                                                      FIAT_V2_MAX_PAIRS - 1u, 1));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_fiat_v2_encode(&params, out,
                                                      FIAT_V2_MAX_PAIRS, 1));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_unknown_key_replays_exact_frame);
    RUN_TEST(test_known_key_advances_counter_and_hop);
    RUN_TEST(test_imported_key_advances_counter_and_hop);
    RUN_TEST(test_real_fca_flags_replay_without_inventing_a_hop);
    RUN_TEST(test_maserati_replay_preserves_checked_frame);
    RUN_TEST(test_invalid_raw_is_rejected);
    return UNITY_END();
}
