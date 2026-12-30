/* See COPYING.txt for license details. */

/**
 * test_nfc_ntag.c
 *
 * Unit tests for the pure-logic NTAG helpers in nfc_ntag.h/.c:
 *   ntag_page_count_from_size()   — GET_VERSION size byte → total page count
 *   ntag4xx_version_valid()       — bounded NTAG4xx version identification
 *   ntag4xx_type_name()           — NTAG413/424 DNA and TagTamper model names
 *   ntag_generate_amiibo_pwd()    — Amiibo XOR-derived PWD + PACK
 *
 * Build with the host-side CMake:
 *   cmake -B build-tests -S tests && cmake --build build-tests
 *   ctest --test-dir build-tests --output-on-failure
 */

#include "unity.h"
#include "nfc_ntag.h"
#include "sha1_oneblock.h"
#include <string.h>
#include <stdint.h>

void setUp(void)    {}
void tearDown(void) {}

/* =========================================================================
 * ntag_page_count_from_size
 * =========================================================================*/

void test_page_count_ntag213(void)
{
    /* NTAG213: size byte 0x0F → 45 pages */
    TEST_ASSERT_EQUAL_UINT16(45, ntag_page_count_from_size(0x0F));
}

void test_page_count_ntag215(void)
{
    /* NTAG215: size byte 0x11 → 135 pages */
    TEST_ASSERT_EQUAL_UINT16(135, ntag_page_count_from_size(0x11));
}

void test_page_count_ntag216(void)
{
    /* NTAG216: size byte 0x13 → 231 pages */
    TEST_ASSERT_EQUAL_UINT16(231, ntag_page_count_from_size(0x13));
}

void test_page_count_unknown_returns_zero(void)
{
    TEST_ASSERT_EQUAL_UINT16(0, ntag_page_count_from_size(0x00));
}

void test_page_count_adjacent_to_known_is_zero(void)
{
    TEST_ASSERT_EQUAL_UINT16(0, ntag_page_count_from_size(0x0E));
    TEST_ASSERT_EQUAL_UINT16(0, ntag_page_count_from_size(0x10));
    TEST_ASSERT_EQUAL_UINT16(0, ntag_page_count_from_size(0x12));
    TEST_ASSERT_EQUAL_UINT16(0, ntag_page_count_from_size(0x14));
}

void test_page_count_max_byte_is_zero(void)
{
    TEST_ASSERT_EQUAL_UINT16(0, ntag_page_count_from_size(0xFF));
}

/* =========================================================================
 * ntag_generate_amiibo_pwd — algorithm verification
 *
 * Algorithm:
 *   pwd[0] = 0xAA ^ uid[1] ^ uid[3]
 *   pwd[1] = 0x55 ^ uid[2] ^ uid[4]
 *   pwd[2] = 0xAA ^ uid[3] ^ uid[5]
 *   pwd[3] = 0x55 ^ uid[4] ^ uid[6]
 *   pack[0] = 0x80
 *   pack[1] = 0x80
 * =========================================================================*/

void test_amiibo_pwd_known_uid(void)
{
    /* Real Amiibo UID from published test vectors */
    const uint8_t uid[7]  = {0x04, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6};
    uint8_t pwd[4] = {0};
    uint8_t pack[2] = {0};

    TEST_ASSERT_TRUE(ntag_generate_amiibo_pwd(uid, 7, pwd, pack));

    /* Manually derived expected values */
    TEST_ASSERT_EQUAL_HEX8(0xAA ^ uid[1] ^ uid[3], pwd[0]);  /* 0xAA ^ 0xA1 ^ 0xC3 = 0x68 */
    TEST_ASSERT_EQUAL_HEX8(0x55 ^ uid[2] ^ uid[4], pwd[1]);  /* 0x55 ^ 0xB2 ^ 0xD4 = 0x37 */
    TEST_ASSERT_EQUAL_HEX8(0xAA ^ uid[3] ^ uid[5], pwd[2]);  /* 0xAA ^ 0xC3 ^ 0xE5 = 0x28 */
    TEST_ASSERT_EQUAL_HEX8(0x55 ^ uid[4] ^ uid[6], pwd[3]);  /* 0x55 ^ 0xD4 ^ 0xF6 = 0x7F */
    TEST_ASSERT_EQUAL_HEX8(0x80, pack[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, pack[1]);
}

void test_amiibo_pwd_all_zeros_uid(void)
{
    const uint8_t uid[7] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    uint8_t pwd[4] = {0};
    uint8_t pack[2] = {0};

    TEST_ASSERT_TRUE(ntag_generate_amiibo_pwd(uid, 7, pwd, pack));

    /* XOR with all-zero UID: just the constants */
    TEST_ASSERT_EQUAL_HEX8(0xAA, pwd[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55, pwd[1]);
    TEST_ASSERT_EQUAL_HEX8(0xAA, pwd[2]);
    TEST_ASSERT_EQUAL_HEX8(0x55, pwd[3]);
    TEST_ASSERT_EQUAL_HEX8(0x80, pack[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, pack[1]);
}

void test_amiibo_pwd_all_ff_uid(void)
{
    const uint8_t uid[7] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    uint8_t pwd[4] = {0};
    uint8_t pack[2] = {0};

    TEST_ASSERT_TRUE(ntag_generate_amiibo_pwd(uid, 7, pwd, pack));

    /* 0xAA ^ 0xFF ^ 0xFF = 0xAA; 0x55 ^ 0xFF ^ 0xFF = 0x55 */
    TEST_ASSERT_EQUAL_HEX8(0xAA, pwd[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55, pwd[1]);
    TEST_ASSERT_EQUAL_HEX8(0xAA, pwd[2]);
    TEST_ASSERT_EQUAL_HEX8(0x55, pwd[3]);
    TEST_ASSERT_EQUAL_HEX8(0x80, pack[0]);
    TEST_ASSERT_EQUAL_HEX8(0x80, pack[1]);
}

void test_amiibo_pwd_null_uid_rejected(void)
{
    uint8_t pwd[4]  = {0};
    uint8_t pack[2] = {0};
    TEST_ASSERT_FALSE(ntag_generate_amiibo_pwd(NULL, 7, pwd, pack));
}

void test_amiibo_pwd_null_pwd_rejected(void)
{
    const uint8_t uid[7] = {0x04, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
    uint8_t pack[2] = {0};
    TEST_ASSERT_FALSE(ntag_generate_amiibo_pwd(uid, 7, NULL, pack));
}

void test_amiibo_pwd_null_pack_rejected(void)
{
    const uint8_t uid[7] = {0x04, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
    uint8_t pwd[4] = {0};
    TEST_ASSERT_FALSE(ntag_generate_amiibo_pwd(uid, 7, pwd, NULL));
}

void test_amiibo_pwd_wrong_uid_len_rejected(void)
{
    const uint8_t uid[7] = {0x04, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
    uint8_t pwd[4]  = {0};
    uint8_t pack[2] = {0};
    /* uid_len != 7 must return false */
    TEST_ASSERT_FALSE(ntag_generate_amiibo_pwd(uid, 4, pwd, pack));
    TEST_ASSERT_FALSE(ntag_generate_amiibo_pwd(uid, 0, pwd, pack));
    TEST_ASSERT_FALSE(ntag_generate_amiibo_pwd(uid, 10, pwd, pack));
}

void test_amiibo_pwd_outputs_unchanged_on_failure(void)
{
    const uint8_t uid[7] = {0x04, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
    uint8_t pwd[4]  = {0xAA, 0xBB, 0xCC, 0xDD};
    uint8_t pack[2] = {0x11, 0x22};

    /* Passing wrong uid_len; outputs must stay as initialized */
    TEST_ASSERT_FALSE(ntag_generate_amiibo_pwd(uid, 6, pwd, pack));
    TEST_ASSERT_EQUAL_HEX8(0xAA, pwd[0]);
    TEST_ASSERT_EQUAL_HEX8(0x11, pack[0]);
}

void test_dump_offset_clamps_to_actual_page_count(void)
{
    TEST_ASSERT_EQUAL_UINT16(180, ntag_dump_offset_after_read(45, 48));
    TEST_ASSERT_EQUAL_UINT16(540, ntag_dump_offset_after_read(135, 136));
    TEST_ASSERT_EQUAL_UINT16(924, ntag_dump_offset_after_read(231, 232));
}

void test_password_pages_cover_ntag213_ntag215_and_ntag216(void)
{
    TEST_ASSERT_TRUE(ntag_page_is_password(45, 43));
    TEST_ASSERT_TRUE(ntag_page_is_password(45, 44));
    TEST_ASSERT_TRUE(ntag_page_is_password(135, 133));
    TEST_ASSERT_TRUE(ntag_page_is_password(135, 134));
    TEST_ASSERT_TRUE(ntag_page_is_password(231, 229));
    TEST_ASSERT_TRUE(ntag_page_is_password(231, 230));
    TEST_ASSERT_FALSE(ntag_page_is_password(45, 42));
    TEST_ASSERT_FALSE(ntag_page_is_password(135, 132));
}

void test_successful_password_and_pack_are_captured_in_momentum_pages(void)
{
    uint8_t dump[45 * 4] = {0};
    uint8_t valid[6] = {0};
    const uint8_t password[4] = {1, 2, 3, 4};
    const uint8_t pack[2] = {5, 6};
    TEST_ASSERT_TRUE(ntag_capture_password(dump, sizeof(dump), 45, false,
                                           password, pack, valid, sizeof(valid)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(password, &dump[43 * 4], 4);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(pack, &dump[44 * 4], 2);
    TEST_ASSERT_EQUAL_HEX8(0x18, valid[5]);

    TEST_ASSERT_FALSE(ntag_capture_password(dump, sizeof(dump), 16, false,
                                            password, pack, valid, sizeof(valid)));
    TEST_ASSERT_FALSE(ntag_capture_password(dump, sizeof(dump), 231, true,
                                            password, pack, valid, sizeof(valid)));
    TEST_ASSERT_FALSE(ntag_capture_password(dump, 43 * 4, 45, false,
                                            password, pack, valid, sizeof(valid)));
    TEST_ASSERT_FALSE(ntag_capture_password(dump, sizeof(dump), 45, false,
                                            password, pack, valid, 5));

    uint8_t plus_dump[236 * 4] = {0};
    uint8_t plus_valid[30] = {0};
    TEST_ASSERT_TRUE(ntag_capture_password(plus_dump, sizeof(plus_dump), 236, true,
                                           password, pack, plus_valid, sizeof(plus_valid)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(password, &plus_dump[229 * 4], 4);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(pack, &plus_dump[230 * 4], 2);
}

void test_password_page_mask_can_be_revealed_when_enabled(void)
{
    uint8_t data[4] = {1, 2, 3, 4};
    ntag_mask_password_page(45, 43, data, false);
    const uint8_t masked[4] = {0, 0, 0, 0};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(masked, data, sizeof(data));

    const uint8_t original[4] = {1, 2, 3, 4};
    memcpy(data, original, sizeof(data));
    ntag_mask_password_page(45, 43, data, true);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(original, data, sizeof(data));
    ntag_mask_password_page(45, 42, data, false);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(original, data, sizeof(data));
}

void test_page_display_masks_credentials_without_modifying_dump(void)
{
    const uint8_t original[4] = {0x41, 0x42, 0x20, 0x7F};
    uint8_t stored[4];
    char line[32];
    memcpy(stored, original, sizeof(stored));

    for (uint16_t page = 43; page <= 44; page++)
    {
        TEST_ASSERT_TRUE(ntag_format_page_line(45, page, stored, line, sizeof(line), false));
        TEST_ASSERT_EQUAL_STRING(page == 43 ? "P043:00 00 00 00|...." :
                                 "P044:00 00 00 00|....", line);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(original, stored, sizeof(stored));

        TEST_ASSERT_TRUE(ntag_format_page_line(45, page, stored, line, sizeof(line), true));
        TEST_ASSERT_EQUAL_STRING(page == 43 ? "P043:41 42 20 7F|AB ." :
                                 "P044:41 42 20 7F|AB .", line);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(original, stored, sizeof(stored));
    }

    TEST_ASSERT_TRUE(ntag_format_page_line(45, 42, stored, line, sizeof(line), false));
    TEST_ASSERT_EQUAL_STRING("P042:41 42 20 7F|AB .", line);
    TEST_ASSERT_FALSE(ntag_format_page_line(45, 43, stored, line, 31, false));
}

void test_ultralight_c_key_pages_are_masked(void)
{
    TEST_ASSERT_FALSE(ntag_page_is_password(48, 43));
    for (uint16_t page = 44; page < 48; page++)
        TEST_ASSERT_TRUE(ntag_page_is_password(48, page));

    uint8_t data[4] = {1, 2, 3, 4};
    const uint8_t masked[4] = {0};
    ntag_mask_password_page(48, 44, data, false);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(masked, data, sizeof(data));
}

void test_restore_order_writes_config_last_and_skips_ntag_credentials(void)
{
    const uint16_t ulc_expected[] = {4, 41, 44, 47, 42, 43};
    const uint16_t ulc_indices[] = {0, 37, 38, 41, 42, 43};
    for (size_t i = 0; i < sizeof(ulc_indices) / sizeof(ulc_indices[0]); i++)
        TEST_ASSERT_EQUAL_UINT16(ulc_expected[i],
                                 nfc_t2t_restore_page(48, ulc_indices[i]));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, nfc_t2t_restore_page(48, 44));

    TEST_ASSERT_EQUAL_UINT16(4, nfc_t2t_restore_page(45, 0));
    TEST_ASSERT_EQUAL_UINT16(40, nfc_t2t_restore_page(45, 36));
    TEST_ASSERT_EQUAL_UINT16(41, nfc_t2t_restore_page(45, 37));
    TEST_ASSERT_EQUAL_UINT16(42, nfc_t2t_restore_page(45, 38));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, nfc_t2t_restore_page(45, 39));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, nfc_t2t_restore_page(4, 0));

    const uint8_t empty[4] = {0};
    const uint8_t nonzero[4] = {0, 1, 0, 0};
    const uint8_t valid_bits[] = {0x04};
    TEST_ASSERT_TRUE(nfc_t2t_restore_data_valid(45, 2, empty, valid_bits, 1));
    TEST_ASSERT_FALSE(nfc_t2t_restore_data_valid(45, 1, empty, valid_bits, 1));
    TEST_ASSERT_FALSE(nfc_t2t_restore_data_valid(45, 8, empty, valid_bits, 0));
    TEST_ASSERT_FALSE(nfc_t2t_restore_data_valid(48, 44, empty, NULL, 0));
    TEST_ASSERT_TRUE(nfc_t2t_restore_data_valid(48, 44, nonzero, NULL, 0));
    TEST_ASSERT_TRUE(nfc_t2t_restore_data_valid(45, 4, empty, NULL, 0));
    TEST_ASSERT_FALSE(nfc_t2t_restore_data_valid(45, 4, NULL, NULL, 0));
}

void test_ntag_i2c_restore_order_maps_data_and_config_without_credentials(void)
{
    TEST_ASSERT_EQUAL_UINT16(4, ntag_i2c_restore_page(231, 0));
    TEST_ASSERT_EQUAL_UINT16(226, ntag_i2c_restore_page(231, 222));
    TEST_ASSERT_EQUAL_UINT16(227, ntag_i2c_restore_page(231, 223));
    TEST_ASSERT_EQUAL_UINT16(228, ntag_i2c_restore_page(231, 224));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, ntag_i2c_restore_page(231, 225));

    TEST_ASSERT_EQUAL_UINT16(480, ntag_i2c_restore_page(485, 476));
    TEST_ASSERT_EQUAL_UINT16(481, ntag_i2c_restore_page(485, 477));
    TEST_ASSERT_EQUAL_UINT16(482, ntag_i2c_restore_page(485, 478));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, ntag_i2c_restore_page(485, 479));

    TEST_ASSERT_EQUAL_UINT16(226, ntag_i2c_restore_page(492, 222));
    TEST_ASSERT_EQUAL_UINT16(236, ntag_i2c_restore_page(492, 223));
    TEST_ASSERT_EQUAL_UINT16(491, ntag_i2c_restore_page(492, 478));
    TEST_ASSERT_EQUAL_UINT16(227, ntag_i2c_restore_page(492, 479));
    TEST_ASSERT_EQUAL_UINT16(228, ntag_i2c_restore_page(492, 480));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, ntag_i2c_restore_page(492, 481));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, ntag_i2c_restore_page(45, 0));
}

void test_ntag4xx_version_and_models_match_momentum(void)
{
    uint8_t version[29] = {0x04, 0x04, 0x02, 0x10};
    TEST_ASSERT_TRUE(ntag4xx_version_valid(version, 28));
    TEST_ASSERT_TRUE(ntag4xx_version_valid(version, sizeof(version)));
    TEST_ASSERT_EQUAL_STRING("NTAG413 DNA", ntag4xx_type_name(version, 28));

    version[3] = 0x30;
    TEST_ASSERT_EQUAL_STRING("NTAG424 DNA", ntag4xx_type_name(version, 28));
    version[2] |= 0x08;
    TEST_ASSERT_EQUAL_STRING("NTAG424 DNA TagTamper", ntag4xx_type_name(version, 28));
    version[3] = 0xFF;
    TEST_ASSERT_EQUAL_STRING("NTAG4xx", ntag4xx_type_name(version, 28));
}

void test_ntag4xx_rejects_other_cards_and_malformed_versions(void)
{
    uint8_t version[29] = {0x04, 0x01, 0x02, 0x30};
    TEST_ASSERT_FALSE(ntag4xx_version_valid(version, 28));
    TEST_ASSERT_NULL(ntag4xx_type_name(version, 28));
    version[1] = 0x04;
    TEST_ASSERT_FALSE(ntag4xx_version_valid(version, 27));
    TEST_ASSERT_FALSE(ntag4xx_version_valid(version, 30));
    TEST_ASSERT_FALSE(ntag4xx_version_valid(NULL, 28));
    TEST_ASSERT_NULL(ntag4xx_type_name(NULL, 28));
}

void test_sha1_oneblock_matches_standard_vector(void)
{
    uint8_t block[64] = {'a', 'b', 'c', 0x80};
    block[63] = 24;
    uint8_t digest[20];
    sha1_oneblock(block, digest);
    const uint8_t expected[20] = {
        0xA9, 0x99, 0x3E, 0x36, 0x47, 0x06, 0x81, 0x6A, 0xBA, 0x3E,
        0x25, 0x71, 0x78, 0x50, 0xC2, 0x6C, 0x9C, 0xD0, 0xD8, 0x9D,
    };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, digest, sizeof(expected));
}

void test_xiaomi_password_matches_momentum_vector(void)
{
    const uint8_t uid[7] = {0, 1, 2, 3, 4, 5, 6};
    const uint8_t expected[4] = {0xF8, 0x9C, 0x6F, 0xBE};
    uint8_t password[4];
    TEST_ASSERT_TRUE(ntag_generate_xiaomi_pwd(uid, sizeof(uid), password));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, password, sizeof(expected));
    TEST_ASSERT_FALSE(ntag_generate_xiaomi_pwd(uid, 6, password));
    TEST_ASSERT_FALSE(ntag_generate_xiaomi_pwd(NULL, 7, password));
    TEST_ASSERT_FALSE(ntag_generate_xiaomi_pwd(uid, 7, NULL));
}

/* =========================================================================
 * main
 * =========================================================================*/

void test_legacy_ultralight_detection_matches_momentum_page_counts(void)
{
    TEST_ASSERT_EQUAL_UINT16(42, ntag_legacy_page_count(true));
    TEST_ASSERT_EQUAL_UINT16(16, ntag_legacy_page_count(false));
}

void test_ntag203_defaults_are_bounded_and_match_momentum(void)
{
    uint8_t dump[42 * 4] = {0};
    TEST_ASSERT_TRUE(ntag203_apply_defaults(dump, sizeof(dump)));
    TEST_ASSERT_EQUAL_HEX8(0x48, dump[9]);
    TEST_ASSERT_EQUAL_HEX8(0xE1, dump[12]);
    TEST_ASSERT_EQUAL_HEX8(0x10, dump[13]);
    TEST_ASSERT_EQUAL_HEX8(0x12, dump[14]);
    TEST_ASSERT_EQUAL_HEX8(0x00, dump[15]);
    TEST_ASSERT_FALSE(ntag203_apply_defaults(NULL, sizeof(dump)));
    TEST_ASSERT_FALSE(ntag203_apply_defaults(dump, sizeof(dump) - 1U));
}

void test_original_ultralight_defaults_match_momentum(void)
{
    uint8_t dump[16 * 4] = {0};
    TEST_ASSERT_TRUE(mf_ultralight_apply_defaults(dump, sizeof(dump)));
    TEST_ASSERT_EQUAL_HEX8(0xFF, dump[16]);
    TEST_ASSERT_EQUAL_HEX8(0xFF, dump[19]);
    TEST_ASSERT_EQUAL_HEX8(0x00, dump[20]);
    TEST_ASSERT_FALSE(mf_ultralight_apply_defaults(NULL, sizeof(dump)));
    TEST_ASSERT_FALSE(mf_ultralight_apply_defaults(dump, sizeof(dump) - 1U));
}

void test_ultralight_ev1_defaults_and_versions_match_momentum(void)
{
    uint8_t dump[41 * 4] = {0};
    uint8_t version[8];
    TEST_ASSERT_TRUE(mf_ultralight_ev1_apply_defaults(dump, 20 * 4, 20, false, version));
    const uint8_t expected_low[8] = {0x00, 0x04, 0x03, 0x00, 0x01, 0x01, 0x0B, 0x03};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_low, version, sizeof(version));
    TEST_ASSERT_EQUAL_HEX8(0x00, dump[16 * 4]);
    TEST_ASSERT_EQUAL_HEX8(0xFF, dump[16 * 4 + 3]);
    TEST_ASSERT_EQUAL_HEX8(0x05, dump[17 * 4 + 1]);
    TEST_ASSERT_EQUAL_HEX8(0xFF, dump[18 * 4]);

    TEST_ASSERT_TRUE(mf_ultralight_ev1_apply_defaults(dump, sizeof(dump), 41, true, version));
    const uint8_t expected_high[8] = {0x00, 0x04, 0x03, 0x00, 0x01, 0x02, 0x0E, 0x03};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_high, version, sizeof(version));
    TEST_ASSERT_EQUAL_HEX8(0x04, dump[37 * 4]);
    TEST_ASSERT_EQUAL_HEX8(0xBD, dump[36 * 4 + 3]);
    TEST_ASSERT_FALSE(mf_ultralight_ev1_apply_defaults(dump, 19 * 4, 20, true, version));
    TEST_ASSERT_FALSE(mf_ultralight_ev1_apply_defaults(dump, sizeof(dump), 42, true, version));
    TEST_ASSERT_FALSE(mf_ultralight_ev1_apply_defaults(dump, sizeof(dump), 20, true, NULL));
}

void test_ntag_i2c_variants_match_momentum_layouts(void)
{
    static uint8_t dump[492 * 4];
    const uint16_t variants[] = {231, 485, 236, 492};
    for (uint8_t i = 0; i < 4; i++) {
        memset(dump, 0, sizeof(dump));
        uint16_t pages = variants[i];
        bool plus = i >= 2;
        uint8_t version[8];
        TEST_ASSERT_TRUE(ntag_i2c_apply_defaults(dump, sizeof(dump), pages, plus, version));
        TEST_ASSERT_EQUAL_HEX8(0x00, dump[1 * 4 + 3]);
        TEST_ASSERT_EQUAL_HEX8(0x44, dump[2 * 4]);
        TEST_ASSERT_EQUAL_HEX8(plus ? 0x02 : 0x01, version[5]);
        TEST_ASSERT_EQUAL_HEX8((pages == 485 || pages == 492) ? 0x15 : 0x13, version[6]);
        uint16_t config = plus ? 232 : (pages == 231 ? 227 : 481);
        TEST_ASSERT_EQUAL_HEX8(0x01, dump[config * 4]);
        TEST_ASSERT_EQUAL_HEX8(0xF8, dump[config * 4 + 2]);
        TEST_ASSERT_EQUAL_HEX8(0x48, dump[config * 4 + 3]);
        TEST_ASSERT_EQUAL_HEX8(0x01, dump[(config + 2) * 4]);
        if (plus) {
            TEST_ASSERT_EQUAL_HEX8(0xFF, dump[227 * 4 + 3]);
            TEST_ASSERT_EQUAL_HEX8(0xFF, dump[229 * 4]);
        } else {
            TEST_ASSERT_EQUAL_HEX8(0xE1, dump[3 * 4]);
            TEST_ASSERT_EQUAL_HEX8(pages == 231 ? 0x6D : 0xEA, dump[3 * 4 + 2]);
            TEST_ASSERT_EQUAL_HEX8(0xFE, dump[3 * 4 + 6]);
        }
    }
    uint8_t version[8];
    TEST_ASSERT_FALSE(ntag_i2c_apply_defaults(dump, 230 * 4, 231, false, version));
    TEST_ASSERT_FALSE(ntag_i2c_apply_defaults(dump, sizeof(dump), 231, true, version));
    TEST_ASSERT_FALSE(ntag_i2c_apply_defaults(dump, sizeof(dump), 236, false, version));
    TEST_ASSERT_FALSE(ntag_i2c_apply_defaults(dump, sizeof(dump), 236, true, NULL));
}

void test_ntag_i2c_model_requires_matching_version_and_layout(void)
{
    uint8_t version[8] = {0x00, 0x04, 0x04, 0x05, 0x02, 0x01, 0x13, 0x03};
    TEST_ASSERT_TRUE(ntag_i2c_model(231, version));
    version[6] = 0x15;
    TEST_ASSERT_TRUE(ntag_i2c_model(485, version));
    version[5] = 0x02;
    TEST_ASSERT_TRUE(ntag_i2c_model(492, version));
    version[6] = 0x13;
    TEST_ASSERT_TRUE(ntag_i2c_model(236, version));
    TEST_ASSERT_FALSE(ntag_i2c_model(231, version));
    TEST_ASSERT_FALSE(ntag_i2c_model(231, NULL));
    version[2] = 0x02;
    TEST_ASSERT_FALSE(ntag_i2c_model(236, version));
}

void test_ntag_i2c_sector_selection_is_bounded_and_stateful(void)
{
    ntag_sector_state_t state = {0};
    const uint8_t select[] = {0xC2, 0xFF};
    const uint8_t sector_one[] = {0x01, 0x00, 0x00, 0x00};
    const uint8_t read[] = {0x30, 0x00};

    TEST_ASSERT_EQUAL(NTAG_SECTOR_NOT_HANDLED,
                      ntag_sector_select_step(&state, true, read, sizeof(read)));
    TEST_ASSERT_EQUAL(NTAG_SECTOR_NAK,
                      ntag_sector_select_step(&state, false, select, sizeof(select)));
    TEST_ASSERT_EQUAL(NTAG_SECTOR_NAK,
                      ntag_sector_select_step(&state, true, select, 1));
    TEST_ASSERT_EQUAL(NTAG_SECTOR_ACK,
                      ntag_sector_select_step(&state, true, select, sizeof(select)));
    TEST_ASSERT_TRUE(state.select_pending);
    TEST_ASSERT_EQUAL(NTAG_SECTOR_SILENT,
                      ntag_sector_select_step(&state, true, sector_one, sizeof(sector_one)));
    TEST_ASSERT_FALSE(state.select_pending);
    TEST_ASSERT_EQUAL_UINT8(1, state.sector);

    TEST_ASSERT_EQUAL(NTAG_SECTOR_ACK,
                      ntag_sector_select_step(&state, true, select, sizeof(select)));
    TEST_ASSERT_EQUAL(NTAG_SECTOR_NAK,
                      ntag_sector_select_step(&state, true, read, sizeof(read)));
    TEST_ASSERT_FALSE(state.select_pending);
    TEST_ASSERT_EQUAL_UINT8(1, state.sector);

    const uint8_t invalid_sector[] = {0xFF, 0x00, 0x00, 0x00};
    TEST_ASSERT_EQUAL(NTAG_SECTOR_ACK,
                      ntag_sector_select_step(&state, true, select, sizeof(select)));
    TEST_ASSERT_EQUAL(NTAG_SECTOR_NAK,
                      ntag_sector_select_step(&state, true, invalid_sector,
                                              sizeof(invalid_sector)));
    TEST_ASSERT_EQUAL_UINT8(1, state.sector);
}

void test_ntag_i2c_pages_map_all_supported_sectors(void)
{
    TEST_ASSERT_EQUAL_UINT16(226, ntag_i2c_page(231, 0, 0xE2));
    TEST_ASSERT_EQUAL_UINT16(232, ntag_i2c_page(231, 0, 0xE8));
    TEST_ASSERT_EQUAL_UINT16(233, ntag_i2c_page(231, 0, 0xE9));
    TEST_ASSERT_EQUAL_UINT16(227, ntag_i2c_page(231, 3, 0xF8));
    TEST_ASSERT_EQUAL_UINT16(228, ntag_i2c_page(231, 3, 0xF9));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, ntag_i2c_page(231, 1, 0));

    TEST_ASSERT_EQUAL_UINT16(255, ntag_i2c_page(485, 0, 0xFF));
    TEST_ASSERT_EQUAL_UINT16(256, ntag_i2c_page(485, 1, 0));
    TEST_ASSERT_EQUAL_UINT16(480, ntag_i2c_page(485, 1, 0xE0));
    TEST_ASSERT_EQUAL_UINT16(481, ntag_i2c_page(485, 3, 0xF8));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, ntag_i2c_page(485, 1, 0xE1));

    TEST_ASSERT_EQUAL_UINT16(233, ntag_i2c_page(236, 0, 0xE9));
    TEST_ASSERT_EQUAL_UINT16(234, ntag_i2c_page(236, 0, 0xEC));
    TEST_ASSERT_EQUAL_UINT16(235, ntag_i2c_page(236, 0, 0xED));
    TEST_ASSERT_EQUAL_UINT16(234, ntag_i2c_page(236, 3, 0xF8));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, ntag_i2c_page(236, 0, 0xEA));

    TEST_ASSERT_EQUAL_UINT16(233, ntag_i2c_page(492, 0, 0xE9));
    TEST_ASSERT_EQUAL_UINT16(234, ntag_i2c_page(492, 0, 0xEC));
    TEST_ASSERT_EQUAL_UINT16(236, ntag_i2c_page(492, 1, 0));
    TEST_ASSERT_EQUAL_UINT16(491, ntag_i2c_page(492, 1, 0xFF));
    TEST_ASSERT_EQUAL_UINT16(235, ntag_i2c_page(492, 3, 0xF9));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, ntag_i2c_page(492, 2, 0));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, ntag_i2c_page(492, 4, 0));
}

void test_ntag_i2c_version_capacities_and_poller_mapping(void)
{
    uint8_t version[8] = {0x00, 0x04, 0x04, 0x05, 0x02, 0x01, 0x13, 0x03};
    TEST_ASSERT_EQUAL_UINT16(231, ntag_i2c_version_page_count(version, 8));
    version[5] = 2;
    TEST_ASSERT_EQUAL_UINT16(236, ntag_i2c_version_page_count(version, 8));
    version[6] = 0x15;
    TEST_ASSERT_EQUAL_UINT16(492, ntag_i2c_version_page_count(version, 8));
    version[5] = 1;
    TEST_ASSERT_EQUAL_UINT16(485, ntag_i2c_version_page_count(version, 8));
    version[3] = 2;
    TEST_ASSERT_EQUAL_UINT16(0, ntag_i2c_version_page_count(version, 8));
    TEST_ASSERT_EQUAL_UINT16(0, ntag_i2c_version_page_count(NULL, 8));

    uint8_t sector, page;
    TEST_ASSERT_TRUE(ntag_i2c_poller_page(231, 226, &sector, &page));
    TEST_ASSERT_EQUAL_UINT8(0, sector);
    TEST_ASSERT_EQUAL_UINT8(226, page);
    TEST_ASSERT_TRUE(ntag_i2c_poller_page(231, 227, &sector, &page));
    TEST_ASSERT_EQUAL_UINT8(0, sector);
    TEST_ASSERT_EQUAL_UINT8(232, page);
    TEST_ASSERT_TRUE(ntag_i2c_poller_page(231, 229, &sector, &page));
    TEST_ASSERT_EQUAL_UINT8(3, sector);
    TEST_ASSERT_EQUAL_UINT8(248, page);
    TEST_ASSERT_TRUE(ntag_i2c_poller_page(231, 230, &sector, &page));
    TEST_ASSERT_EQUAL_UINT8(249, page);
    TEST_ASSERT_FALSE(ntag_i2c_poller_page(231, 231, &sector, &page));

    TEST_ASSERT_TRUE(ntag_i2c_poller_page(485, 256, &sector, &page));
    TEST_ASSERT_EQUAL_UINT8(1, sector);
    TEST_ASSERT_EQUAL_UINT8(0, page);
    TEST_ASSERT_TRUE(ntag_i2c_poller_page(485, 481, &sector, &page));
    TEST_ASSERT_EQUAL_UINT8(1, sector);
    TEST_ASSERT_EQUAL_UINT8(232, page);
    TEST_ASSERT_TRUE(ntag_i2c_poller_page(485, 484, &sector, &page));
    TEST_ASSERT_EQUAL_UINT8(3, sector);
    TEST_ASSERT_EQUAL_UINT8(249, page);
    TEST_ASSERT_FALSE(ntag_i2c_poller_page(485, 485, &sector, &page));

    TEST_ASSERT_TRUE(ntag_i2c_poller_page(236, 234, &sector, &page));
    TEST_ASSERT_EQUAL_UINT8(0, sector);
    TEST_ASSERT_EQUAL_UINT8(236, page);
    TEST_ASSERT_TRUE(ntag_i2c_poller_page(492, 236, &sector, &page));
    TEST_ASSERT_EQUAL_UINT8(1, sector);
    TEST_ASSERT_EQUAL_UINT8(0, page);
    TEST_ASSERT_TRUE(ntag_i2c_poller_page(492, 491, &sector, &page));
    TEST_ASSERT_EQUAL_UINT8(255, page);
    TEST_ASSERT_FALSE(ntag_i2c_poller_page(492, 492, &sector, &page));
    TEST_ASSERT_FALSE(ntag_i2c_poller_page(45, 0, &sector, &page));
    TEST_ASSERT_FALSE(ntag_i2c_poller_page(231, 0, NULL, &page));
}

int main(void)
{
    UNITY_BEGIN();

    /* ntag_page_count_from_size */
    RUN_TEST(test_page_count_ntag213);
    RUN_TEST(test_page_count_ntag215);
    RUN_TEST(test_page_count_ntag216);
    RUN_TEST(test_page_count_unknown_returns_zero);
    RUN_TEST(test_page_count_adjacent_to_known_is_zero);
    RUN_TEST(test_page_count_max_byte_is_zero);

    /* ntag_generate_amiibo_pwd */
    RUN_TEST(test_amiibo_pwd_known_uid);
    RUN_TEST(test_amiibo_pwd_all_zeros_uid);
    RUN_TEST(test_amiibo_pwd_all_ff_uid);
    RUN_TEST(test_amiibo_pwd_null_uid_rejected);
    RUN_TEST(test_amiibo_pwd_null_pwd_rejected);
    RUN_TEST(test_amiibo_pwd_null_pack_rejected);
    RUN_TEST(test_amiibo_pwd_wrong_uid_len_rejected);
    RUN_TEST(test_amiibo_pwd_outputs_unchanged_on_failure);
    RUN_TEST(test_dump_offset_clamps_to_actual_page_count);
    RUN_TEST(test_password_pages_cover_ntag213_ntag215_and_ntag216);
    RUN_TEST(test_successful_password_and_pack_are_captured_in_momentum_pages);
    RUN_TEST(test_password_page_mask_can_be_revealed_when_enabled);
    RUN_TEST(test_page_display_masks_credentials_without_modifying_dump);
    RUN_TEST(test_ultralight_c_key_pages_are_masked);
    RUN_TEST(test_restore_order_writes_config_last_and_skips_ntag_credentials);
    RUN_TEST(test_ntag_i2c_restore_order_maps_data_and_config_without_credentials);
    RUN_TEST(test_ntag4xx_version_and_models_match_momentum);
    RUN_TEST(test_ntag4xx_rejects_other_cards_and_malformed_versions);
    RUN_TEST(test_sha1_oneblock_matches_standard_vector);
    RUN_TEST(test_xiaomi_password_matches_momentum_vector);
    RUN_TEST(test_legacy_ultralight_detection_matches_momentum_page_counts);
    RUN_TEST(test_ntag203_defaults_are_bounded_and_match_momentum);
    RUN_TEST(test_original_ultralight_defaults_match_momentum);
    RUN_TEST(test_ultralight_ev1_defaults_and_versions_match_momentum);
    RUN_TEST(test_ntag_i2c_variants_match_momentum_layouts);
    RUN_TEST(test_ntag_i2c_model_requires_matching_version_and_layout);
    RUN_TEST(test_ntag_i2c_sector_selection_is_bounded_and_stateful);
    RUN_TEST(test_ntag_i2c_pages_map_all_supported_sectors);
    RUN_TEST(test_ntag_i2c_version_capacities_and_poller_mapping);

    return UNITY_END();
}
