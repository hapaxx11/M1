/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_marelli.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static uint8_t test_crc8(const uint8_t *data)
{
    uint8_t crc = 3;
    for (uint8_t i = 0; i < 12u; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 1u) : (uint8_t)(crc << 1);
    }
    return crc;
}

static void test_rebuild_short_and_flipper_long_frames(void)
{
    uint8_t raw[13];
    subghz_marelli_rebuild_frame(0, 0x00ABCDEF, 88, raw);
    TEST_ASSERT_EQUAL_UINT8(0xAB, raw[8]);
    TEST_ASSERT_EQUAL_UINT8(0xCD, raw[9]);
    TEST_ASSERT_EQUAL_UINT8(0xEF, raw[10]);
    TEST_ASSERT_EQUAL_UINT8(0, raw[12]);

    subghz_marelli_rebuild_frame(0x0123456789ABCDEFULL, 0xA5C3F00F, 104, raw);
    TEST_ASSERT_EQUAL_UINT8(0, raw[8]);
    TEST_ASSERT_EQUAL_UINT8(0xA5, raw[9]);
    TEST_ASSERT_EQUAL_UINT8(0xC3, raw[10]);
    TEST_ASSERT_EQUAL_UINT8(0xF0, raw[11]);
    TEST_ASSERT_EQUAL_UINT8(test_crc8(raw), raw[12]);
}

static void test_reference_88bit_replay_and_default_te(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "MARELLI");
    params.bit_count = 88;
    params.key_value = 0xFFFC5A3C96E10F2DULL;
    params.key2 = 0x0081F0E1;
    params.key2_present = true;
    params.te = 120;
    TEST_ASSERT_EQUAL_UINT32(519, subghz_marelli_required_pairs(&params, 1));
    SubGhzRawPair out[519];
    TEST_ASSERT_EQUAL_UINT32(519, subghz_marelli_encode(&params, out, 519, 1));
    TEST_ASSERT_EQUAL_UINT32(120, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(120, out[0].low_us);
    TEST_ASSERT_EQUAL_UINT32(1560, out[99].low_us);
    TEST_ASSERT_EQUAL_UINT32(960, out[100].high_us);
    TEST_ASSERT_EQUAL_UINT32(120, out[100].low_us);
    TEST_ASSERT_EQUAL_UINT32(4440, out[172].low_us);
    TEST_ASSERT_EQUAL_MEMORY(out, out + 173, 173u * sizeof(out[0]));
    TEST_ASSERT_EQUAL_MEMORY(out, out + 346, 173u * sizeof(out[0]));

    params.te = 0;
    TEST_ASSERT_EQUAL_UINT32(519, subghz_marelli_encode(&params, out, 519, 1));
    TEST_ASSERT_EQUAL_UINT32(260, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(3380, out[99].low_us);
    TEST_ASSERT_EQUAL_UINT32(2080, out[100].high_us);
}

static void test_invalid_lengths_and_capacity(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "MARELLI");
    params.bit_count = 79;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_marelli_required_pairs(&params, 1));
    params.bit_count = 105;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_marelli_required_pairs(&params, 1));
    params.bit_count = 80;
    SubGhzRawPair out[1];
    TEST_ASSERT_EQUAL_UINT32(0, subghz_marelli_encode(&params, out, 1, 1));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_marelli_required_pairs(&params, 2));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_rebuild_short_and_flipper_long_frames);
    RUN_TEST(test_reference_88bit_replay_and_default_te);
    RUN_TEST(test_invalid_lengths_and_capacity);
    return UNITY_END();
}
