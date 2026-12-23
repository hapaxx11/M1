/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "m1_sub_ghz_decenc.h"
#include "subghz_scher_khan.h"

void setUp(void) { memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl)); }
void tearDown(void) {}

static uint16_t build_waveform(uint64_t data, uint16_t bit_count)
{
    uint16_t n = 0;
    for (uint8_t i = 0; i < 6u; i++) {
        subghz_decenc_ctl.pulse_times[n++] = 750;
        subghz_decenc_ctl.pulse_times[n++] = 750;
    }
    for (uint8_t i = 0; i < 3u; i++) {
        subghz_decenc_ctl.pulse_times[n++] = 1500;
        subghz_decenc_ctl.pulse_times[n++] = 1500;
    }
    subghz_decenc_ctl.pulse_times[n++] = 750;
    subghz_decenc_ctl.pulse_times[n++] = 750;
    for (int bit = (int)bit_count - 1; bit >= 0; bit--) {
        const uint16_t d = ((data >> bit) & 1ULL) ? 1100u : 750u;
        subghz_decenc_ctl.pulse_times[n++] = d;
        subghz_decenc_ctl.pulse_times[n++] = d;
    }
    subghz_decenc_ctl.pulse_times[n++] = 1500;
    return n;
}

static void assert_tx_waveform(uint64_t data, uint16_t bit_count,
                               const SubGhzRawPair *out, uint32_t count)
{
    const uint32_t expected = 6u + 3u + 1u + (bit_count - 1u) + 1u;
    TEST_ASSERT_EQUAL_UINT32(expected, count);
    uint32_t i = 0;
    for (uint8_t p = 0; p < 6u; p++, i++) {
        TEST_ASSERT_EQUAL_UINT32(750, out[i].high_us);
        TEST_ASSERT_EQUAL_UINT32(750, out[i].low_us);
    }
    for (uint8_t p = 0; p < 3u; p++, i++) {
        TEST_ASSERT_EQUAL_UINT32(1500, out[i].high_us);
        TEST_ASSERT_EQUAL_UINT32(1500, out[i].low_us);
    }
    TEST_ASSERT_EQUAL_UINT32(750, out[i].high_us);
    TEST_ASSERT_EQUAL_UINT32(750, out[i].low_us);
    i++;
    for (int bit = (int)bit_count - 2; bit >= 0; bit--, i++) {
        const uint32_t d = ((data >> bit) & 1ULL) ? 1100u : 750u;
        TEST_ASSERT_EQUAL_UINT32(d, out[i].high_us);
        TEST_ASSERT_EQUAL_UINT32(d, out[i].low_us);
    }
    TEST_ASSERT_EQUAL_UINT32(1500, out[i].high_us);
    TEST_ASSERT_EQUAL_UINT32(0, out[i].low_us);
}

static void assert_encoder_roundtrip(SubGhzKeyParams *params,
                                     uint64_t expected_data,
                                     uint16_t expected_bits)
{
    SubGhzRawPair out[80];
    const uint32_t count = subghz_scher_khan_encode(params, out, 80, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    uint16_t n = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        if (out[i].high_us)
            subghz_decenc_ctl.pulse_times[n++] = out[i].high_us;
        if (out[i].low_us)
            subghz_decenc_ctl.pulse_times[n++] = out[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_scher_khan_magic_code(
        SCHER_KHAN_MAGIC_CODE, n));
    TEST_ASSERT_EQUAL_HEX64(expected_data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(expected_bits, subghz_decenc_ctl.ndecodedbitlength);
}

void test_dynamic_sample_decodes(void)
{
    const uint64_t sample = 0x0E8C1619E830CULL;
    const uint16_t n = build_waveform(sample, 50);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_scher_khan_magic_code(
        SCHER_KHAN_MAGIC_CODE, n));
    TEST_ASSERT_EQUAL_HEX64(sample, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0xE8C169, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX8(1, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_HEX16(0x830C, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_HEX64((uint64_t)SCHER_KHAN_VARIANT_DYNAMIC << 16,
                            subghz_decenc_ctl.n32_key2);
}

void test_static_and_response_variants_decode(void)
{
    const uint64_t sample = 0x15555AAAAULL;
    uint16_t n = build_waveform(sample, 34);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_scher_khan_magic_code(
        SCHER_KHAN_MAGIC_CODE, n));
    TEST_ASSERT_EQUAL_HEX64((uint64_t)SCHER_KHAN_VARIANT_STATIC << 16,
                            subghz_decenc_ctl.n32_key2);

    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    n = build_waveform(sample, 62);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_scher_khan_magic_code(
        SCHER_KHAN_MAGIC_CODE, n));
    TEST_ASSERT_EQUAL_HEX64((uint64_t)SCHER_KHAN_VARIANT_RESPONSE << 16,
                            subghz_decenc_ctl.n32_key2);
}

void test_dynamic_encoder_matches_kat_sample(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Scher-Khan");
    params.key_value = 0x0E8C1619E830CULL;
    params.bit_count = 51;
    params.btn = 2;
    params.cnt = 0x830C;
    params.cnt_present = true;

    const uint64_t expected_data = 0x0E8C1629D830DULL;
    TEST_ASSERT_EQUAL_HEX64(0x0E8C1629D830CULL,
        subghz_scher_khan_dynamic_encode(params.key_value, 2, 0x830C));

    SubGhzRawPair out[80];
    const uint32_t required = subghz_scher_khan_required_pairs(&params, 1);
    TEST_ASSERT_EQUAL_UINT32(61, required);
    const uint32_t count = subghz_scher_khan_encode(&params, out, 80, 1);
    assert_tx_waveform(expected_data, 51, out, count);
}

void test_pro_encode_decode_and_waveform(void)
{
    const uint64_t captured = 0x0123456789ABCDULL;
    const uint64_t encoded = subghz_scher_khan_pro_encode(captured, 2, 0x1234, NULL);
    uint32_t serial = 0;
    uint16_t counter = 0;
    uint8_t button = 0;
    TEST_ASSERT_TRUE(subghz_scher_khan_pro_decode(encoded, &serial, &button, &counter, NULL));
    TEST_ASSERT_EQUAL_HEX8(2, button);
    TEST_ASSERT_EQUAL_HEX16(0x1234, counter);

    const uint16_t n = build_waveform(encoded, 56);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_scher_khan_magic_code(
        SCHER_KHAN_MAGIC_CODE, n));
    TEST_ASSERT_EQUAL_HEX8(2, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_HEX16(0x1234, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_HEX64((uint64_t)SCHER_KHAN_VARIANT_PRO << 16,
                            subghz_decenc_ctl.n32_key2);
}

void test_pro_corrupted_checksum_waveform_is_rejected(void)
{
    const uint64_t encoded = subghz_scher_khan_pro_encode(
        0x0123456789ABCDULL, 2, 0x1234, NULL);
    const uint64_t corrupted = encoded ^ 1ULL;
    TEST_ASSERT_FALSE(subghz_scher_khan_pro_decode(corrupted, NULL, NULL, NULL, NULL));
    const uint16_t n = build_waveform(corrupted, 56);
    TEST_ASSERT_NOT_EQUAL(0, subghz_decode_scher_khan_magic_code(
        SCHER_KHAN_MAGIC_CODE, n));
}

void test_pro_key_only_wrapper_uses_decoded_fields(void)
{
    const uint64_t captured = subghz_scher_khan_pro_encode(0x0123456789ABCDULL, 2, 0x1234, NULL);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Scher-Khan");
    params.key_value = captured;
    params.bit_count = 57;

    const uint64_t expected = subghz_scher_khan_pro_encode(captured, 2, 0x1235, NULL);
    SubGhzRawPair out[80];
    const uint32_t count = subghz_scher_khan_encode(&params, out, 80, 1);
    assert_tx_waveform(expected, 57, out, count);
}

void test_dynamic_encoder_decoder_roundtrip(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Scher-Khan");
    params.key_value = 0x0E8C1619E830CULL;
    params.bit_count = 51;
    params.btn = 2;
    params.cnt = 0x830C;
    params.cnt_present = true;
    assert_encoder_roundtrip(&params, 0x0E8C1629D830DULL, 51);
    TEST_ASSERT_EQUAL_HEX8(2, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_HEX16(0x830D, subghz_decenc_ctl.n32_rollingcode);
}

void test_pro_encoder_decoder_roundtrip(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Scher-Khan");
    params.key_value = subghz_scher_khan_pro_encode(0x0123456789ABCDULL, 2, 0x1234, NULL);
    params.bit_count = 57;
    const uint64_t expected = subghz_scher_khan_pro_encode(params.key_value, 2, 0x1235, NULL);
    assert_encoder_roundtrip(&params, expected, 57);
    TEST_ASSERT_EQUAL_HEX8(2, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_HEX16(0x1235, subghz_decenc_ctl.n32_rollingcode);
}

void test_pro_polynomial_selection_is_validated(void)
{
    bool found_pro1 = false, found_pro2 = false;
    for (uint64_t data = 0x01000000000000ULL; data < 0x01000000000100ULL; data++)
    {
        uint8_t kind = 0;
        const uint64_t encoded = subghz_scher_khan_pro_encode(data, 1, 1, &kind);
        TEST_ASSERT_TRUE(subghz_scher_khan_pro_decode(encoded, NULL, NULL, NULL, &kind));
        if (kind == 1) found_pro1 = true;
        if (kind == 2) found_pro2 = true;
    }
    TEST_ASSERT_TRUE(found_pro1);
    TEST_ASSERT_TRUE(found_pro2);
}

void test_custom_tx_selection_preserves_legacy_magicar(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Scher-Khan");
    params.bit_count = 64;
    TEST_ASSERT_FALSE(subghz_key_use_custom_encoder(&params));

    params.extra[15] = SCHER_KHAN_VARIANT_RESPONSE;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    params.bit_count = 51;
    params.extra[15] = SCHER_KHAN_VARIANT_DYNAMIC;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    params.bit_count = 82;
    params.extra[15] = SCHER_KHAN_VARIANT_RESPONSE;
    TEST_ASSERT_FALSE(subghz_key_use_custom_encoder(&params));
}

void test_compustar_valid_static_frames_are_left_to_compustar(void)
{
    const uint64_t compustar = 0x4F5A7F00FULL;
    const uint64_t mask = (1ULL << 35) - 1u;
    uint16_t count = build_waveform(~compustar & mask, 34);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_scher_khan_magic_code(
        SCHER_KHAN_MAGIC_CODE, count));
    count = build_waveform(~(compustar ^ 0x100u) & mask, 34);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_scher_khan_magic_code(
        SCHER_KHAN_MAGIC_CODE, count));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_dynamic_sample_decodes);
    RUN_TEST(test_static_and_response_variants_decode);
    RUN_TEST(test_dynamic_encoder_matches_kat_sample);
    RUN_TEST(test_pro_encode_decode_and_waveform);
    RUN_TEST(test_pro_corrupted_checksum_waveform_is_rejected);
    RUN_TEST(test_pro_key_only_wrapper_uses_decoded_fields);
    RUN_TEST(test_dynamic_encoder_decoder_roundtrip);
    RUN_TEST(test_pro_encoder_decoder_roundtrip);
    RUN_TEST(test_pro_polynomial_selection_is_validated);
    RUN_TEST(test_custom_tx_selection_preserves_legacy_magicar);
    RUN_TEST(test_compustar_valid_static_frames_are_left_to_compustar);
    return UNITY_END();
}
