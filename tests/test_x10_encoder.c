/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "m1_sub_ghz_decenc.h"
#include "subghz_x10_encoder.h"

uint8_t subghz_decode_firecracker_cm17a(uint16_t p, uint16_t pulsecount);

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
}

void tearDown(void) {}

static SubGhzKeyParams make_params(const char *protocol, uint64_t key, uint32_t bits)
{
    SubGhzKeyParams params = {0};
    strncpy(params.protocol, protocol, sizeof(params.protocol) - 1);
    params.key_value = key;
    params.bit_count = bits;
    return params;
}

static void test_x10_three_copy_upload(void)
{
    SubGhzKeyParams params = make_params("X10", 0x6A95A55AULL, 32);
    TEST_ASSERT_EQUAL_UINT32(102, subghz_x10_required_pairs(&params, 1));
    SubGhzRawPair out[102];
    TEST_ASSERT_EQUAL_UINT32(102, subghz_x10_encode(&params, out, 102, 1));
    for (uint8_t copy = 0; copy < 3; copy++) {
        const uint32_t base = copy * 34u;
        TEST_ASSERT_EQUAL_UINT32(9600, out[base].high_us);
        TEST_ASSERT_EQUAL_UINT32(4800, out[base].low_us);
        for (uint8_t bit = 0; bit < 32; bit++) {
            const bool value = ((params.key_value >> (31 - bit)) & 1u) != 0;
            TEST_ASSERT_EQUAL_UINT32(600, out[base + 1 + bit].high_us);
            TEST_ASSERT_EQUAL_UINT32(value ? 1800 : 600,
                                     out[base + 1 + bit].low_us);
        }
        TEST_ASSERT_EQUAL_UINT32(600, out[base + 33].high_us);
        TEST_ASSERT_EQUAL_UINT32(43200, out[base + 33].low_us);
    }
    params.key_value ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_x10_required_pairs(&params, 1));
}

static void test_firecracker_tx_decode_and_rejections(void)
{
    SubGhzKeyParams params = make_params("FireCracker", 0xD5AA6000ADULL, 40);
    TEST_ASSERT_EQUAL_UINT32(126, subghz_x10_required_pairs(&params, 1));
    SubGhzRawPair out[126];
    TEST_ASSERT_EQUAL_UINT32(126, subghz_x10_encode(&params, out, 126, 1));
    TEST_ASSERT_EQUAL_UINT32(8992, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(4496, out[0].low_us);
    TEST_ASSERT_EQUAL_UINT32(40464, out[41].low_us);

    uint16_t pulses = 0;
    for (uint8_t copy = 0; copy < 1; copy++) {
        for (uint8_t i = 0; i < 42; i++) {
            subghz_decenc_ctl.pulse_times[pulses++] = out[i].high_us;
            subghz_decenc_ctl.pulse_times[pulses++] = out[i].low_us;
        }
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_firecracker_cm17a(0, pulses));
    TEST_ASSERT_EQUAL_HEX64(params.key_value, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x60, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decenc_ctl.n8_buttonid);

    params.key_value ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_x10_required_pairs(&params, 1));
    params.key_value = 0xD5AA6000ADULL;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_x10_encode(&params, out, 125, 1));
    params.bit_count = 32;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_x10_required_pairs(&params, 1));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_x10_three_copy_upload);
    RUN_TEST(test_firecracker_tx_decode_and_rejections);
    return UNITY_END();
}
