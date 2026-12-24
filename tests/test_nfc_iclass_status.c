/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_iclass_status.h"
#include "picopass.h"
#include <string.h>

static uint8_t blocks[PICOPASS_MAX_APP_LIMIT * PICOPASS_BLOCK_LEN];
static uint8_t valid_bits[PICOPASS_MAX_APP_LIMIT / 8];

void setUp(void)
{
    memset(blocks, 0, sizeof(blocks));
    memset(valid_bits, 0, sizeof(valid_bits));
}

void tearDown(void) {}

static void set_valid(uint8_t block, bool valid)
{
    const uint8_t mask = (uint8_t)(1U << (block & 7U));
    if(valid) {
        valid_bits[block >> 3] |= mask;
    } else {
        valid_bits[block >> 3] &= (uint8_t)~mask;
    }
}

static void set_all_valid(void)
{
    memset(valid_bits, 0xFF, sizeof(valid_bits));
}

static void set_secured_legacy(void)
{
    blocks[PICOPASS_CFG_BLOCK * PICOPASS_BLOCK_LEN + 7] = 0;
    memset(&blocks[PICOPASS_AIA_BLOCK * PICOPASS_BLOCK_LEN], 0xFF, PICOPASS_BLOCK_LEN);
    memset(&blocks[PICOPASS_KD_BLOCK * PICOPASS_BLOCK_LEN], 0x6D, PICOPASS_BLOCK_LEN);
}

static void test_secured_2k_legacy_kd_summary(void)
{
    nfc_iclass_status_t status;
    set_all_valid();
    set_secured_legacy();
    set_valid(PICOPASS_KC_BLOCK, false);
    set_valid(20, false);
    set_valid(29, false);
    set_valid(31, false);

    TEST_ASSERT_TRUE(nfc_iclass_status_from_dump(blocks, valid_bits, sizeof(valid_bits),
                                                 PICOPASS_MAX_APP_LIMIT, &status));
    TEST_ASSERT_EQUAL_UINT16(28, status.read_blocks);
    TEST_ASSERT_EQUAL_UINT16(4, status.unread_blocks);
    TEST_ASSERT_EQUAL(NFC_ICLASS_AUTH_OK_KD, status.auth);
    TEST_ASSERT_TRUE(status.legacy_known);
    TEST_ASSERT_TRUE(status.legacy);
    TEST_ASSERT_EQUAL_STRING("Auth OK Kd Legacy", nfc_iclass_auth_status_text(&status));
    TEST_ASSERT_EQUAL_STRING("iCLASS 2Kbit", nfc_iclass_capacity_text(PICOPASS_MAX_APP_LIMIT));
}

static void test_unsecured_summary_does_not_require_auth(void)
{
    nfc_iclass_status_t status;
    for(uint8_t block = 0; block < 7; block++) {
        set_valid(block, true);
    }
    set_valid(PICOPASS_KD_BLOCK, false);
    set_valid(PICOPASS_KC_BLOCK, false);
    blocks[PICOPASS_CFG_BLOCK * PICOPASS_BLOCK_LEN + 7] = PICOPASS_FUSE_CRYPT0;

    TEST_ASSERT_TRUE(nfc_iclass_status_from_dump(blocks, valid_bits, sizeof(valid_bits), 7, &status));
    TEST_ASSERT_EQUAL_UINT16(5, status.read_blocks);
    TEST_ASSERT_EQUAL_UINT16(2, status.unread_blocks);
    TEST_ASSERT_EQUAL(NFC_ICLASS_AUTH_NOT_REQUIRED, status.auth);
    TEST_ASSERT_EQUAL_STRING("Auth N/A", nfc_iclass_auth_status_text(&status));
    TEST_ASSERT_EQUAL_STRING("iCLASS", nfc_iclass_capacity_text(7));
}

static void test_secured_summary_reports_failed_auth(void)
{
    nfc_iclass_status_t status;
    set_all_valid();
    set_secured_legacy();
    set_valid(PICOPASS_KD_BLOCK, false);
    set_valid(PICOPASS_KC_BLOCK, false);

    TEST_ASSERT_TRUE(nfc_iclass_status_from_dump(blocks, valid_bits, sizeof(valid_bits),
                                                 PICOPASS_MAX_APP_LIMIT, &status));
    TEST_ASSERT_EQUAL_UINT16(30, status.read_blocks);
    TEST_ASSERT_EQUAL_UINT16(2, status.unread_blocks);
    TEST_ASSERT_EQUAL(NFC_ICLASS_AUTH_FAILED, status.auth);
    TEST_ASSERT_EQUAL_STRING("Auth Failed Legacy", nfc_iclass_auth_status_text(&status));
}

static void test_missing_config_reports_unknown_auth(void)
{
    nfc_iclass_status_t status;
    set_valid(PICOPASS_CSN_BLOCK, true);

    TEST_ASSERT_TRUE(nfc_iclass_status_from_dump(blocks, valid_bits, sizeof(valid_bits),
                                                 PICOPASS_MAX_APP_LIMIT, &status));
    TEST_ASSERT_EQUAL(NFC_ICLASS_AUTH_UNKNOWN, status.auth);
    TEST_ASSERT_FALSE(status.legacy_known);
    TEST_ASSERT_EQUAL_STRING("Auth Unknown", nfc_iclass_auth_status_text(&status));
}

static void test_short_validity_map_is_bounded(void)
{
    nfc_iclass_status_t status;
    set_all_valid();
    set_secured_legacy();

    TEST_ASSERT_TRUE(nfc_iclass_status_from_dump(blocks, valid_bits, 1,
                                                 PICOPASS_MAX_APP_LIMIT, &status));
    TEST_ASSERT_EQUAL_UINT16(8, status.read_blocks);
    TEST_ASSERT_EQUAL_UINT16(24, status.unread_blocks);
    TEST_ASSERT_EQUAL(NFC_ICLASS_AUTH_OK_KD, status.auth);
}

static void test_null_validity_map_means_all_blocks_valid(void)
{
    nfc_iclass_status_t status;
    set_secured_legacy();

    TEST_ASSERT_TRUE(nfc_iclass_status_from_dump(blocks, NULL, 0,
                                                 PICOPASS_MAX_APP_LIMIT, &status));
    TEST_ASSERT_EQUAL_UINT16(PICOPASS_MAX_APP_LIMIT, status.read_blocks);
    TEST_ASSERT_EQUAL_UINT16(0, status.unread_blocks);
}

static void test_one_block_dump_never_reads_fixed_blocks(void)
{
    uint8_t one_block[PICOPASS_BLOCK_LEN] = {0};
    uint8_t valid[1] = {1};
    nfc_iclass_status_t status;

    TEST_ASSERT_TRUE(nfc_iclass_status_from_dump(one_block, NULL, 0, 1, &status));
    TEST_ASSERT_EQUAL_UINT16(1, status.read_blocks);
    TEST_ASSERT_EQUAL_UINT16(0, status.unread_blocks);
    TEST_ASSERT_EQUAL(NFC_ICLASS_AUTH_UNKNOWN, status.auth);
    TEST_ASSERT_FALSE(status.legacy_known);

    memset(&status, 0xFF, sizeof(status));
    TEST_ASSERT_TRUE(nfc_iclass_status_from_dump(one_block, valid, sizeof(valid), 1, &status));
    TEST_ASSERT_EQUAL_UINT16(1, status.read_blocks);
    TEST_ASSERT_EQUAL(NFC_ICLASS_AUTH_UNKNOWN, status.auth);
    TEST_ASSERT_FALSE(status.legacy_known);
}

static void test_invalid_inputs_are_rejected(void)
{
    nfc_iclass_status_t status;
    TEST_ASSERT_FALSE(nfc_iclass_status_from_dump(NULL, valid_bits, sizeof(valid_bits), 32, &status));
    TEST_ASSERT_FALSE(nfc_iclass_status_from_dump(blocks, valid_bits, sizeof(valid_bits), 0, &status));
    TEST_ASSERT_FALSE(nfc_iclass_status_from_dump(blocks, valid_bits, sizeof(valid_bits), 33, &status));
    TEST_ASSERT_FALSE(nfc_iclass_status_from_dump(blocks, valid_bits, sizeof(valid_bits), 32, NULL));
    TEST_ASSERT_EQUAL_STRING("Auth Unknown", nfc_iclass_auth_status_text(NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_secured_2k_legacy_kd_summary);
    RUN_TEST(test_unsecured_summary_does_not_require_auth);
    RUN_TEST(test_secured_summary_reports_failed_auth);
    RUN_TEST(test_missing_config_reports_unknown_auth);
    RUN_TEST(test_short_validity_map_is_bounded);
    RUN_TEST(test_null_validity_map_means_all_blocks_valid);
    RUN_TEST(test_one_block_dump_never_reads_fixed_blocks);
    RUN_TEST(test_invalid_inputs_are_rejected);
    return UNITY_END();
}
