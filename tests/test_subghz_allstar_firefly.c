/* See COPYING.txt for license details. */

#include "unity.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

uint8_t subghz_decode_allstar_firefly(uint16_t p, uint16_t pulsecount);

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_protocols_list[0].te_short = 600;
    subghz_protocols_list[0].te_long = 4000;
    subghz_protocols_list[0].data_bits = 18;
}
void tearDown(void) {}

static uint16_t build_frame(uint32_t key, bool leading_gap, bool jitter)
{
    uint16_t i = 0;
    if (leading_gap)
        subghz_decenc_ctl.pulse_times[i++] = 30000;
    for (int bit = 17; bit >= 0; bit--)
    {
        bool one = (key >> bit) & 1U;
        subghz_decenc_ctl.pulse_times[i++] = one ? 4000 : 600;
        subghz_decenc_ctl.pulse_times[i++] = one ? 600 : 4000;
    }
    if (jitter)
    {
        subghz_decenc_ctl.pulse_times[leading_gap ? 1 : 0] += 250;
        subghz_decenc_ctl.pulse_times[leading_gap ? 2 : 1] -= 250;
    }
    subghz_decenc_ctl.pulse_times[i++] = 600;
    subghz_decenc_ctl.pulse_times[i++] = 30000;
    return i;
}

static void check_roundtrip(uint32_t key, bool leading_gap, bool jitter)
{
    uint16_t count = build_frame(key, leading_gap, jitter);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_allstar_firefly(0, count));
    TEST_ASSERT_EQUAL_HEX32(key, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(18, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT16(0, subghz_decenc_ctl.ndecodedprotocol);
}

void test_upstream_sample(void) { check_roundtrip(0x34B9, false, false); }
void test_all_zeros(void) { check_roundtrip(0, false, false); }
void test_all_ones(void) { check_roundtrip(0x3FFFF, false, false); }
void test_leading_gap_and_jitter(void) { check_roundtrip(0x2A55A, true, true); }

void test_rejects_truncated_frame(void)
{
    uint16_t count = build_frame(0x34B9, false, false);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_allstar_firefly(0, count - 4));
}

void test_rejects_invalid_symbol(void)
{
    uint16_t count = build_frame(0x34B9, false, false);
    subghz_decenc_ctl.pulse_times[0] = 600;
    subghz_decenc_ctl.pulse_times[1] = 600;
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_allstar_firefly(0, count));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_upstream_sample);
    RUN_TEST(test_all_zeros);
    RUN_TEST(test_all_ones);
    RUN_TEST(test_leading_gap_and_jitter);
    RUN_TEST(test_rejects_truncated_frame);
    RUN_TEST(test_rejects_invalid_symbol);
    return UNITY_END();
}
