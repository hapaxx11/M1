/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_ats_restore.h"

#include <string.h>

static rfalIsoDepAtsParam param;

void setUp(void)
{
    memset(&param, 0xA5, sizeof(param));
    param.fsci = RFAL_ISODEP_DEFAULT_FSCI;
    param.fwi = RFAL_ISODEP_DEFAULT_FWI;
    param.sfgi = RFAL_ISODEP_DEFAULT_SFGI;
    param.didSupport = false;
    param.ta = RFAL_ISODEP_ATS_TA_SAME_D;
    param.t0 = RFAL_ISODEP_ATS_T0_TA_PRESENCE_MASK |
               RFAL_ISODEP_ATS_T0_TB_PRESENCE_MASK |
               RFAL_ISODEP_ATS_T0_TC_PRESENCE_MASK;
    param.hb = NULL;
    param.hbLen = 0U;
}

void tearDown(void) {}

void test_restore_full_ats_and_compose_identical_bytes(void)
{
    const uint8_t ats[] = {0x07, 0x78, 0x80, 0x42, 0x02, 0xAA, 0xBB};
    uint8_t out[NFC_ATS_MAX_LEN];

    TEST_ASSERT_TRUE(nfc_ats_restore(ats, sizeof(ats), &param));
    TEST_ASSERT_EQUAL_UINT8(8U, param.fsci);
    TEST_ASSERT_EQUAL_UINT8(4U, param.fwi);
    TEST_ASSERT_EQUAL_UINT8(2U, param.sfgi);
    TEST_ASSERT_TRUE(param.didSupport);
    TEST_ASSERT_EQUAL_UINT8(0x80U, param.ta);
    TEST_ASSERT_EQUAL_UINT8(0x70U, param.t0);
    TEST_ASSERT_EQUAL_UINT8(2U, param.hbLen);
    TEST_ASSERT_EQUAL_PTR(&ats[5], param.hb);
    TEST_ASSERT_EQUAL_UINT8(sizeof(ats), nfc_ats_compose(&param, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(ats, out, sizeof(ats));
}

void test_restore_optional_interface_bytes_and_defaults(void)
{
    const uint8_t no_interfaces[] = {0x02, 0x08};
    const uint8_t ta_only[] = {0x04, 0x18, 0x80, 0xAA};
    const uint8_t tb_only[] = {0x04, 0x28, 0x42, 0xBB};
    const uint8_t tc_only[] = {0x04, 0x48, 0x02, 0xCC};
    uint8_t out[NFC_ATS_MAX_LEN];

    setUp();
    TEST_ASSERT_TRUE(nfc_ats_restore(no_interfaces, sizeof(no_interfaces), &param));
    TEST_ASSERT_EQUAL_UINT8(0U, param.t0);
    TEST_ASSERT_EQUAL_UINT8(RFAL_ISODEP_DEFAULT_FWI, param.fwi);
    TEST_ASSERT_FALSE(param.didSupport);
    TEST_ASSERT_EQUAL_UINT8(sizeof(no_interfaces), nfc_ats_compose(&param, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(no_interfaces, out, sizeof(no_interfaces));

    setUp();
    TEST_ASSERT_TRUE(nfc_ats_restore(ta_only, sizeof(ta_only), &param));
    TEST_ASSERT_EQUAL_UINT8(RFAL_ISODEP_DEFAULT_FWI, param.fwi);
    TEST_ASSERT_EQUAL_UINT8(sizeof(ta_only), nfc_ats_compose(&param, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(ta_only, out, sizeof(ta_only));

    setUp();
    TEST_ASSERT_TRUE(nfc_ats_restore(tb_only, sizeof(tb_only), &param));
    TEST_ASSERT_EQUAL_UINT8(0x80U, param.ta);
    TEST_ASSERT_FALSE(param.didSupport);
    TEST_ASSERT_EQUAL_UINT8(sizeof(tb_only), nfc_ats_compose(&param, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(tb_only, out, sizeof(tb_only));

    setUp();
    TEST_ASSERT_TRUE(nfc_ats_restore(tc_only, sizeof(tc_only), &param));
    TEST_ASSERT_EQUAL_UINT8(RFAL_ISODEP_DEFAULT_SFGI, param.sfgi);
    TEST_ASSERT_TRUE(param.didSupport);
    TEST_ASSERT_EQUAL_UINT8(sizeof(tc_only), nfc_ats_compose(&param, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(tc_only, out, sizeof(tc_only));
}

void test_restore_accepts_maximum_historical_bytes(void)
{
    uint8_t ats[NFC_ATS_MAX_LEN];
    uint8_t out[NFC_ATS_MAX_LEN];

    ats[0] = sizeof(ats);
    ats[1] = 0x78;
    ats[2] = 0x80;
    ats[3] = 0x42;
    ats[4] = 0x02;
    for (size_t i = 5U; i < sizeof(ats); i++)
        ats[i] = (uint8_t)i;

    TEST_ASSERT_TRUE(nfc_ats_restore(ats, sizeof(ats), &param));
    TEST_ASSERT_EQUAL_UINT8(RFAL_ISODEP_ATS_HB_MAX_LEN, param.hbLen);
    TEST_ASSERT_EQUAL_UINT8(sizeof(ats), nfc_ats_compose(&param, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(ats, out, sizeof(ats));
}

void test_restore_rejects_malformed_ats_without_modifying_output(void)
{
    const uint8_t no_interfaces[] = {0x02, 0x08};
    const uint8_t bad_tl[] = {0x03, 0x08};
    const uint8_t missing_ta[] = {0x02, 0x10};
    const uint8_t missing_tb[] = {0x03, 0x30, 0x80};
    const uint8_t missing_tc[] = {0x03, 0x50, 0x80};
    const uint8_t reserved_fsci[] = {0x02, 0x0D};
    uint8_t excess_history[NFC_ATS_MAX_LEN + 1U] = {sizeof(excess_history), 0x08};
    const rfalIsoDepAtsParam original = param;
    const uint8_t *invalid[] = {bad_tl, missing_ta, missing_tb, missing_tc, reserved_fsci};
    const uint8_t lengths[] = {2U, 2U, 3U, 3U, 2U};

    for (size_t i = 0U; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        TEST_ASSERT_FALSE(nfc_ats_restore(invalid[i], lengths[i], &param));
        TEST_ASSERT_EQUAL_MEMORY(&original, &param, sizeof(param));
    }
    TEST_ASSERT_FALSE(nfc_ats_restore(excess_history, sizeof(excess_history), &param));
    TEST_ASSERT_EQUAL_MEMORY(&original, &param, sizeof(param));
    TEST_ASSERT_FALSE(nfc_ats_restore(NULL, 2U, &param));
    TEST_ASSERT_FALSE(nfc_ats_restore(no_interfaces, 0U, &param));
    TEST_ASSERT_FALSE(nfc_ats_restore(no_interfaces, 2U, NULL));
    TEST_ASSERT_EQUAL_MEMORY(&original, &param, sizeof(param));
}

void test_restore_filters_unsupported_bitrate_advertisements(void)
{
    const uint8_t ats[] = {0x03, 0x18, 0xF7};

    TEST_ASSERT_TRUE(nfc_ats_restore(ats, sizeof(ats), &param));
    TEST_ASSERT_EQUAL_UINT8(RFAL_ISODEP_ATS_TA_SAME_D, param.ta);
}

void test_compose_rejects_invalid_parameters_and_small_buffers(void)
{
    uint8_t history[] = {0xAA};
    uint8_t out[NFC_ATS_MAX_LEN];

    TEST_ASSERT_EQUAL_UINT8(0U, nfc_ats_compose(NULL, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8(0U, nfc_ats_compose(&param, NULL, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8(0U, nfc_ats_compose(&param, out, 4U));
    param.hb = history;
    param.hbLen = RFAL_ISODEP_ATS_HB_MAX_LEN + 1U;
    TEST_ASSERT_EQUAL_UINT8(0U, nfc_ats_compose(&param, out, sizeof(out)));
    param.hb = NULL;
    param.hbLen = 1U;
    TEST_ASSERT_EQUAL_UINT8(0U, nfc_ats_compose(&param, out, sizeof(out)));
    param.hbLen = 0U;
    param.fsci = RFAL_ISODEP_FSXI_4096 + 1U;
    TEST_ASSERT_EQUAL_UINT8(0U, nfc_ats_compose(&param, out, sizeof(out)));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_restore_full_ats_and_compose_identical_bytes);
    RUN_TEST(test_restore_optional_interface_bytes_and_defaults);
    RUN_TEST(test_restore_accepts_maximum_historical_bytes);
    RUN_TEST(test_restore_rejects_malformed_ats_without_modifying_output);
    RUN_TEST(test_restore_filters_unsupported_bitrate_advertisements);
    RUN_TEST(test_compose_rejects_invalid_parameters_and_small_buffers);
    return UNITY_END();
}
