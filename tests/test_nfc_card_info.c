/* See COPYING.txt for license details. */

/**
 * test_nfc_card_info.c
 *
 * Unit tests for the pure-logic helpers in nfc_card_info.h / nfc_card_info.c:
 *   nfc_manufacturer_name() — UID byte 0 → ISO/IEC 7816-6 manufacturer string
 *   nfc_sak_type_str()      — SAK + ATQA → NFC-A card-type string
 *   nfc_uid_fmt()           — raw UID bytes → "AA BB CC …" hex string
 *   nfc_uid_step()          — UID big-endian increment / decrement
 *
 * Build with the host-side CMake:
 *   cmake -B build-tests -S tests && cmake --build build-tests
 *   ctest --test-dir build-tests --output-on-failure
 */

#include "unity.h"
#include "nfc_card_info.h"
#include "nfc_mfu_info.h"
#include <string.h>
#include <stdint.h>

void setUp(void)    {}
void tearDown(void) {}

/* =========================================================================
 * nfc_manufacturer_name
 * =========================================================================*/

void test_mfr_nxp(void)
{
    TEST_ASSERT_EQUAL_STRING("NXP", nfc_manufacturer_name(0x04));
}

void test_mfr_stmicro(void)
{
    TEST_ASSERT_EQUAL_STRING("STMicro", nfc_manufacturer_name(0x02));
}

void test_mfr_motorola(void)
{
    TEST_ASSERT_EQUAL_STRING("Motorola", nfc_manufacturer_name(0x01));
}

void test_mfr_ti(void)
{
    TEST_ASSERT_EQUAL_STRING("TI", nfc_manufacturer_name(0x07));
}

void test_mfr_samsung(void)
{
    TEST_ASSERT_EQUAL_STRING("Samsung", nfc_manufacturer_name(0x0E));
}

void test_mfr_lg(void)
{
    TEST_ASSERT_EQUAL_STRING("LG", nfc_manufacturer_name(0x10));
}

void test_mfr_em_micro(void)
{
    TEST_ASSERT_EQUAL_STRING("EM Micro", nfc_manufacturer_name(0x16));
}

void test_mfr_siliconcraft(void)
{
    TEST_ASSERT_EQUAL_STRING("SiliconCraft", nfc_manufacturer_name(0x28));
}

void test_mfr_unknown_zero(void)
{
    TEST_ASSERT_EQUAL_STRING("Unknown", nfc_manufacturer_name(0x00));
}

void test_mfr_unknown_ff(void)
{
    TEST_ASSERT_EQUAL_STRING("Unknown", nfc_manufacturer_name(0xFF));
}

void test_mfr_unknown_mid_range(void)
{
    /* 0x11 is not in the table */
    TEST_ASSERT_EQUAL_STRING("Unknown", nfc_manufacturer_name(0x11));
}

void test_mfr_returns_nonnull(void)
{
    /* All possible byte values must return a non-NULL string */
    for (int b = 0; b <= 0xFF; b++) {
        const char *s = nfc_manufacturer_name((uint8_t)b);
        TEST_ASSERT_NOT_NULL(s);
        TEST_ASSERT_TRUE(s[0] != '\0');
    }
}

/* =========================================================================
 * nfc_sak_type_str
 * =========================================================================*/

void test_sak_classic_1k(void)
{
    const uint8_t atqa[2] = {0x04, 0x00};
    TEST_ASSERT_EQUAL_STRING("Classic 1K", nfc_sak_type_str(0x08, atqa));
}

void test_sak_classic_4k(void)
{
    const uint8_t atqa[2] = {0x02, 0x00};
    TEST_ASSERT_EQUAL_STRING("Classic 4K", nfc_sak_type_str(0x18, atqa));
}

void test_sak_classic_mini(void)
{
    const uint8_t atqa[2] = {0x04, 0x00};
    TEST_ASSERT_EQUAL_STRING("Classic Mini", nfc_sak_type_str(0x09, atqa));
}

void test_sak_classic_2k(void)
{
    const uint8_t atqa[2] = {0x04, 0x00};
    TEST_ASSERT_EQUAL_STRING("Classic 2K", nfc_sak_type_str(0x10, atqa));
}

void test_sak_classic_4k_plus(void)
{
    const uint8_t atqa[2] = {0x04, 0x00};
    TEST_ASSERT_EQUAL_STRING("Classic 4K (Plus)", nfc_sak_type_str(0x11, atqa));
}

void test_sak_ultralight_ntag(void)
{
    /* SAK 0x00 + ATQA[0]==0x44 → Ultralight/NTAG */
    const uint8_t atqa[2] = {0x44, 0x00};
    TEST_ASSERT_EQUAL_STRING("Ultralight/NTAG", nfc_sak_type_str(0x00, atqa));
}

void test_sak_ultralight_wrong_atqa(void)
{
    /* SAK 0x00 but ATQA does NOT match UL — falls through to Other */
    const uint8_t atqa[2] = {0x04, 0x00};
    TEST_ASSERT_EQUAL_STRING("Other", nfc_sak_type_str(0x00, atqa));
}

void test_sak_desfire_iso_dep(void)
{
    const uint8_t atqa[2] = {0x04, 0x03};
    TEST_ASSERT_EQUAL_STRING("DESFire/ISO-DEP", nfc_sak_type_str(0x20, atqa));
}

void test_sak_classic_iso_dep(void)
{
    const uint8_t atqa[2] = {0x04, 0x00};
    TEST_ASSERT_EQUAL_STRING("Classic+ISO-DEP", nfc_sak_type_str(0x28, atqa));
}

void test_sak_classic_desfire(void)
{
    const uint8_t atqa[2] = {0x04, 0x00};
    TEST_ASSERT_EQUAL_STRING("Classic+DESFire", nfc_sak_type_str(0x60, atqa));
}

void test_sak_other(void)
{
    /* Unmapped SAK */
    const uint8_t atqa[2] = {0x00, 0x00};
    TEST_ASSERT_EQUAL_STRING("Other", nfc_sak_type_str(0xFF, atqa));
}

void test_sak_returns_nonnull(void)
{
    /* All 256 SAK values must return a non-NULL, non-empty string */
    const uint8_t atqa[2] = {0x44, 0x00};
    for (int s = 0; s <= 0xFF; s++) {
        const char *str = nfc_sak_type_str((uint8_t)s, atqa);
        TEST_ASSERT_NOT_NULL(str);
        TEST_ASSERT_TRUE(str[0] != '\0');
    }
}

/* =========================================================================
 * nfc_uid_fmt
 * =========================================================================*/

void test_uid_fmt_single_byte(void)
{
    const uint8_t uid[1] = {0xAB};
    char buf[32];
    nfc_uid_fmt(uid, 1, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("AB", buf);
}

void test_uid_fmt_four_bytes(void)
{
    const uint8_t uid[4] = {0x04, 0xB7, 0x28, 0x13};
    char buf[32];
    nfc_uid_fmt(uid, 4, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("04 B7 28 13", buf);
}

void test_uid_fmt_seven_bytes(void)
{
    const uint8_t uid[7] = {0x04, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
    char buf[32];
    nfc_uid_fmt(uid, 7, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("04 01 02 03 04 05 06", buf);
}

void test_uid_fmt_ten_bytes(void)
{
    const uint8_t uid[10] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99};
    char buf[40];
    nfc_uid_fmt(uid, 10, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("00 11 22 33 44 55 66 77 88 99", buf);
}

void test_uid_fmt_zero_len(void)
{
    const uint8_t uid[4] = {0x01, 0x02, 0x03, 0x04};
    char buf[32];
    buf[0] = 'X';
    nfc_uid_fmt(uid, 0, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_uid_fmt_null_uid(void)
{
    char buf[32];
    buf[0] = 'X';
    nfc_uid_fmt(NULL, 4, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_uid_fmt_null_out_no_crash(void)
{
    const uint8_t uid[4] = {0x01, 0x02, 0x03, 0x04};
    /* Must not crash */
    nfc_uid_fmt(uid, 4, NULL, 0);
}

void test_uid_fmt_zero_out_size_no_crash(void)
{
    const uint8_t uid[4] = {0x01, 0x02, 0x03, 0x04};
    char buf[1];
    /* Must not crash; with size 1 there's no room for any digit */
    nfc_uid_fmt(uid, 4, buf, 0);
}

void test_uid_fmt_all_zeros(void)
{
    const uint8_t uid[4] = {0x00, 0x00, 0x00, 0x00};
    char buf[32];
    nfc_uid_fmt(uid, 4, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("00 00 00 00", buf);
}

void test_uid_fmt_all_ff(void)
{
    const uint8_t uid[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    char buf[32];
    nfc_uid_fmt(uid, 4, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("FF FF FF FF", buf);
}

/* =========================================================================
 * nfc_uid_step — increment
 * =========================================================================*/

void test_uid_step_increment_basic(void)
{
    uint8_t uid[4] = {0x00, 0x00, 0x00, 0x01};
    nfc_uid_step(uid, 4, +1);
    const uint8_t expected[4] = {0x00, 0x00, 0x00, 0x02};
    TEST_ASSERT_EQUAL_MEMORY(expected, uid, 4);
}

void test_uid_step_increment_carry(void)
{
    /* Last byte wraps → carry to next */
    uint8_t uid[4] = {0x00, 0x00, 0x00, 0xFF};
    nfc_uid_step(uid, 4, +1);
    const uint8_t expected[4] = {0x00, 0x00, 0x01, 0x00};
    TEST_ASSERT_EQUAL_MEMORY(expected, uid, 4);
}

void test_uid_step_increment_multi_carry(void)
{
    uint8_t uid[4] = {0x00, 0x00, 0xFF, 0xFF};
    nfc_uid_step(uid, 4, +1);
    const uint8_t expected[4] = {0x00, 0x01, 0x00, 0x00};
    TEST_ASSERT_EQUAL_MEMORY(expected, uid, 4);
}

void test_uid_step_increment_full_wrap(void)
{
    /* All-FF wraps to all-00 */
    uint8_t uid[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    nfc_uid_step(uid, 4, +1);
    const uint8_t expected[4] = {0x00, 0x00, 0x00, 0x00};
    TEST_ASSERT_EQUAL_MEMORY(expected, uid, 4);
}

/* =========================================================================
 * nfc_uid_step — decrement
 * =========================================================================*/

void test_uid_step_decrement_basic(void)
{
    uint8_t uid[4] = {0x00, 0x00, 0x00, 0x02};
    nfc_uid_step(uid, 4, -1);
    const uint8_t expected[4] = {0x00, 0x00, 0x00, 0x01};
    TEST_ASSERT_EQUAL_MEMORY(expected, uid, 4);
}

void test_uid_step_decrement_borrow(void)
{
    /* Last byte is 0 → borrow from previous */
    uint8_t uid[4] = {0x00, 0x00, 0x01, 0x00};
    nfc_uid_step(uid, 4, -1);
    const uint8_t expected[4] = {0x00, 0x00, 0x00, 0xFF};
    TEST_ASSERT_EQUAL_MEMORY(expected, uid, 4);
}

void test_uid_step_decrement_multi_borrow(void)
{
    uint8_t uid[4] = {0x00, 0x01, 0x00, 0x00};
    nfc_uid_step(uid, 4, -1);
    const uint8_t expected[4] = {0x00, 0x00, 0xFF, 0xFF};
    TEST_ASSERT_EQUAL_MEMORY(expected, uid, 4);
}

void test_uid_step_decrement_full_wrap(void)
{
    /* All-00 wraps to all-FF */
    uint8_t uid[4] = {0x00, 0x00, 0x00, 0x00};
    nfc_uid_step(uid, 4, -1);
    const uint8_t expected[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    TEST_ASSERT_EQUAL_MEMORY(expected, uid, 4);
}

/* =========================================================================
 * nfc_uid_step — null / zero guards
 * =========================================================================*/

void test_uid_step_null_uid_no_crash(void)
{
    nfc_uid_step(NULL, 4, +1);
}

void test_uid_step_zero_len_no_change(void)
{
    uint8_t uid[4] = {0x01, 0x02, 0x03, 0x04};
    nfc_uid_step(uid, 0, +1);
    const uint8_t expected[4] = {0x01, 0x02, 0x03, 0x04};
    TEST_ASSERT_EQUAL_MEMORY(expected, uid, 4);
}

void test_uid_step_zero_dir_no_change(void)
{
    uint8_t uid[4] = {0xAA, 0xBB, 0xCC, 0xDD};
    nfc_uid_step(uid, 4, 0);
    const uint8_t expected[4] = {0xAA, 0xBB, 0xCC, 0xDD};
    TEST_ASSERT_EQUAL_MEMORY(expected, uid, 4);
}

void test_uid_step_single_byte_increment(void)
{
    uint8_t uid[1] = {0x0A};
    nfc_uid_step(uid, 1, +1);
    TEST_ASSERT_EQUAL_UINT8(0x0B, uid[0]);
}

void test_uid_step_single_byte_wrap(void)
{
    uint8_t uid[1] = {0xFF};
    nfc_uid_step(uid, 1, +1);
    TEST_ASSERT_EQUAL_UINT8(0x00, uid[0]);
}

/* =========================================================================
 * main
 * =========================================================================*/

void test_mfu_info_formats_common_ndef_and_version_fields(void)
{
    uint8_t pages[16] = {0};
    pages[3] = 0x55;
    pages[8] = 0xAA;
    pages[12] = 0xE1;
    pages[13] = 0x12;
    pages[14] = 0x10;
    pages[15] = 0xF0;
    const uint8_t uid[7] = {0x04, 1, 2, 3, 4, 5, 6};
    const uint8_t version[8] = {0x00, 0x04, 0x01, 0x01, 0x01, 0x00, 0x0F, 0x03};
    nfc_mfu_info_t info = {
        .type = "NTAG test", .uid = uid, .uid_len = sizeof(uid),
        .pages = pages, .pages_len = sizeof(pages),
        .version = version, .version_len = sizeof(version),
    };
    uint8_t counters[3][3] = {{1, 2, 3}, {4, 5, 6}, {7, 8, 9}};
    uint8_t tearing[3] = {0xBD, 0xBD, 0x00};
    uint8_t signature[32];
    for (uint8_t i = 0; i < sizeof(signature); i++) signature[i] = i;
    info.counters = &counters[0][0];
    info.counter_count = 3;
    info.tearing = tearing;
    info.signature = signature;
    info.signature_len = sizeof(signature);
    char output[1280];
    TEST_ASSERT_TRUE(nfc_mfu_info_format(&info, output, sizeof(output)));
    TEST_ASSERT_NOT_NULL(strstr(output, "Type: NTAG test"));
    TEST_ASSERT_NOT_NULL(strstr(output, "UID: 04 01 02 03 04 05 06"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Vendor ID: 04, NXP"));
    TEST_ASSERT_NOT_NULL(strstr(output, "BCC0: 55\r\nBCC1: AA"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Version 1.2"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Size: [10] - 128 bytes"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Access read: [0F] - RFU"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Access write: [00] - access fully granted"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Protocol type: 03, ISO14443-3 Compliant"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Size: [0F], (128 <-> 256 bytes)"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Counter [0]: 010203 Value: 197121"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Tearing [2]: [00]"));
    TEST_ASSERT_NOT_NULL(strstr(output, "ECC signature: 0001020304050607"));
}

void test_mfu_version_capabilities_match_reference_models(void)
{
    uint8_t version[8] = {0x00, 0x04, 0x01, 0x00, 0x01, 0x00, 0x0F, 0x03};
    nfc_mfu_caps_t caps;
    TEST_ASSERT_TRUE(nfc_mfu_version_capabilities(version, sizeof(version), &caps));
    TEST_ASSERT_EQUAL_STRING("NTAG213", caps.type);
    TEST_ASSERT_EQUAL_UINT8(2, caps.counter_first);
    TEST_ASSERT_EQUAL_UINT8(1, caps.counter_count);
    TEST_ASSERT_TRUE(caps.tearing);
    TEST_ASSERT_TRUE(caps.signature);
    TEST_ASSERT_TRUE(caps.password_auth);

    version[6] = 0x0B;
    nfc_mfu_version_capabilities(version, sizeof(version), &caps);
    TEST_ASSERT_EQUAL_STRING("Mifare Ultralight 11", caps.type);
    TEST_ASSERT_EQUAL_UINT8(3, caps.counter_count);
    TEST_ASSERT_TRUE(caps.password_auth);
    version[6] = 0x13;
    nfc_mfu_version_capabilities(version, sizeof(version), &caps);
    TEST_ASSERT_EQUAL_STRING("NTAG216", caps.type);
    TEST_ASSERT_EQUAL_UINT8(1, caps.counter_count);

    version[3] = 5;
    version[4] = 2;
    version[5] = 2;
    version[6] = 0x15;
    nfc_mfu_version_capabilities(version, sizeof(version), &caps);
    TEST_ASSERT_EQUAL_STRING("NTAG I2C Plus 2K", caps.type);
    TEST_ASSERT_EQUAL_UINT8(0, caps.counter_count);
    TEST_ASSERT_TRUE(caps.signature);
    TEST_ASSERT_TRUE(caps.password_auth);
    version[5] = 1;
    nfc_mfu_version_capabilities(version, sizeof(version), &caps);
    TEST_ASSERT_EQUAL_STRING("NTAG I2C 2K", caps.type);
    TEST_ASSERT_FALSE(caps.signature);
    TEST_ASSERT_FALSE(caps.password_auth);
    TEST_ASSERT_FALSE(nfc_mfu_version_capabilities(version, 7, &caps));
    TEST_ASSERT_FALSE(nfc_mfu_version_capabilities(NULL, 8, &caps));
}

void test_mfu_info_rejects_invalid_inputs_and_overflow(void)
{
    uint8_t pages[16] = {0};
    const uint8_t uid[4] = {4, 1, 2, 3};
    nfc_mfu_info_t info = {
        .uid = uid, .uid_len = sizeof(uid), .pages = pages, .pages_len = sizeof(pages),
    };
    char output[32];
    TEST_ASSERT_FALSE(nfc_mfu_info_format(&info, output, sizeof(output)));
    TEST_ASSERT_FALSE(nfc_mfu_info_format(NULL, output, sizeof(output)));
    info.pages_len = 15;
    TEST_ASSERT_FALSE(nfc_mfu_info_format(&info, output, sizeof(output)));
    info.pages_len = sizeof(pages);
    uint8_t version[8] = {0};
    version[6] = 0x20;
    info.version = version;
    info.version_len = sizeof(version);
    TEST_ASSERT_FALSE(nfc_mfu_info_format(&info, output, sizeof(output)));
}

void test_mfu_counter_add_enforces_24_bit_limits(void)
{
    uint32_t counter = 0x00010203U;
    const uint8_t increment[4] = {0x01, 0x00, 0x01, 0x00};
    TEST_ASSERT_TRUE(nfc_mfu_counter_add(&counter, increment));
    TEST_ASSERT_EQUAL_UINT32(0x00020204U, counter);

    const uint8_t zero[4] = {0};
    TEST_ASSERT_TRUE(nfc_mfu_counter_add(&counter, zero));
    TEST_ASSERT_EQUAL_UINT32(0x00020204U, counter);

    counter = 0x00FFFFFFU;
    TEST_ASSERT_TRUE(nfc_mfu_counter_add(&counter, zero));
    TEST_ASSERT_EQUAL_UINT32(0x00FFFFFFU, counter);
    TEST_ASSERT_TRUE(nfc_mfu_counter_add(&counter, increment));
    TEST_ASSERT_EQUAL_UINT32(0x00FFFFFFU, counter);

    counter = 0x00FFFFFEU;
    const uint8_t two[4] = {2, 0, 0, 0};
    TEST_ASSERT_FALSE(nfc_mfu_counter_add(&counter, two));
    TEST_ASSERT_EQUAL_UINT32(0x00FFFFFEU, counter);

    counter = 0x01000000U;
    TEST_ASSERT_FALSE(nfc_mfu_counter_add(&counter, zero));
    TEST_ASSERT_FALSE(nfc_mfu_counter_add(NULL, zero));
    TEST_ASSERT_FALSE(nfc_mfu_counter_add(&counter, NULL));
}

void test_mfu_password_auth_tracks_limits_and_success(void)
{
    const uint8_t expected[4] = {1, 2, 3, 4};
    const uint8_t wrong[4] = {0};
    uint32_t attempts = 0;
    bool authenticated = false;

    TEST_ASSERT_EQUAL(NFC_MFU_AUTH_NAK,
        nfc_mfu_authenticate(expected, wrong, 2, false, &attempts, &authenticated));
    TEST_ASSERT_EQUAL_UINT32(1, attempts);
    TEST_ASSERT_EQUAL(NFC_MFU_AUTH_LIMIT,
        nfc_mfu_authenticate(expected, wrong, 2, false, &attempts, &authenticated));
    TEST_ASSERT_EQUAL(NFC_MFU_AUTH_LIMIT,
        nfc_mfu_authenticate(expected, expected, 2, false, &attempts, &authenticated));
    TEST_ASSERT_FALSE(authenticated);

    attempts = 0;
    TEST_ASSERT_EQUAL(NFC_MFU_AUTH_SUCCESS,
        nfc_mfu_authenticate(expected, expected, 2, false, &attempts, &authenticated));
    TEST_ASSERT_TRUE(authenticated);
    TEST_ASSERT_EQUAL_UINT32(0, attempts);

    attempts = 5;
    TEST_ASSERT_EQUAL(NFC_MFU_AUTH_NAK,
        nfc_mfu_authenticate(expected, wrong, 0, false, &attempts, &authenticated));
    TEST_ASSERT_EQUAL_UINT32(5, attempts);
    TEST_ASSERT_EQUAL(NFC_MFU_AUTH_SUCCESS,
        nfc_mfu_authenticate(expected, expected, 0, false, &attempts, &authenticated));
    TEST_ASSERT_EQUAL_UINT32(5, attempts);

    attempts = 0;
    TEST_ASSERT_EQUAL(NFC_MFU_AUTH_NAK,
        nfc_mfu_authenticate(expected, wrong, 1, true, &attempts, &authenticated));
    TEST_ASSERT_EQUAL(NFC_MFU_AUTH_LIMIT,
        nfc_mfu_authenticate(expected, wrong, 1, true, &attempts, &authenticated));
    TEST_ASSERT_EQUAL(NFC_MFU_AUTH_NAK,
        nfc_mfu_authenticate(NULL, wrong, 0, false, NULL, &authenticated));
}

void test_mfu_page_access_enforces_auth0_prot_and_cfglck(void)
{
    nfc_mfu_access_t state = {
        .config_page = 41, .auth0 = 4, .access = 0, .enabled = true,
    };
    TEST_ASSERT_TRUE(nfc_mfu_page_access(&state, 3, false));
    TEST_ASSERT_TRUE(nfc_mfu_page_access(&state, 4, false));
    TEST_ASSERT_FALSE(nfc_mfu_page_access(&state, 4, true));
    state.authenticated = true;
    TEST_ASSERT_TRUE(nfc_mfu_page_access(&state, 4, true));

    state.authenticated = false;
    state.access = 0x80;
    TEST_ASSERT_FALSE(nfc_mfu_page_access(&state, 4, false));
    state.authenticated = true;
    TEST_ASSERT_TRUE(nfc_mfu_page_access(&state, 4, false));

    state.access |= 0x40;
    TEST_ASSERT_FALSE(nfc_mfu_page_access(&state, 41, true));
    TEST_ASSERT_FALSE(nfc_mfu_page_access(&state, 42, true));
    TEST_ASSERT_TRUE(nfc_mfu_page_access(&state, 43, true));
    state.enabled = false;
    TEST_ASSERT_TRUE(nfc_mfu_page_access(&state, 41, true));
    TEST_ASSERT_FALSE(nfc_mfu_page_access(NULL, 0, false));
}

void test_mfu_write_rejects_uid_and_locked_pages(void)
{
    nfc_mfu_access_t state = {0};
    uint8_t static_page[4] = {0};
    uint8_t dynamic_page[4] = {0};
    const uint8_t input[4] = {1, 2, 3, 4};
    uint8_t output[4];

    TEST_ASSERT_FALSE(nfc_mfu_prepare_write(&state, 45, 0, 1,
        static_page, dynamic_page, NULL, input, output));
    static_page[2] = 0x10;
    TEST_ASSERT_FALSE(nfc_mfu_prepare_write(&state, 45, 0, 4,
        static_page, dynamic_page, NULL, input, output));
    static_page[2] = 0;
    TEST_ASSERT_TRUE(nfc_mfu_prepare_write(&state, 45, 0, 4,
        static_page, dynamic_page, NULL, input, output));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(input, output, 4);

    TEST_ASSERT_EQUAL_UINT16(40, nfc_mfu_dynamic_lock_page(45, 41));
    TEST_ASSERT_EQUAL_UINT16(36, nfc_mfu_dynamic_lock_page(41, 37));
    TEST_ASSERT_EQUAL_UINT16(226, nfc_mfu_dynamic_lock_page(231, 227));
    TEST_ASSERT_EQUAL_UINT16(480, nfc_mfu_dynamic_lock_page(485, 481));
    TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, nfc_mfu_dynamic_lock_page(20, 16));

    dynamic_page[0] = 0x01;
    TEST_ASSERT_FALSE(nfc_mfu_prepare_write(&state, 45, 0, 16,
        static_page, dynamic_page, NULL, input, output));
    TEST_ASSERT_FALSE(nfc_mfu_prepare_write(NULL, 45, 0, 4,
        static_page, dynamic_page, NULL, input, output));
}

void test_mfu_lock_and_capability_writes_are_one_way(void)
{
    nfc_mfu_access_t state = {0};
    uint8_t static_page[4] = {0x10, 0x20, 0x00, 0x00};
    uint8_t dynamic_page[4] = {0x00, 0x00, 0x01, 0xAA};
    uint8_t current[4] = {0xE1, 0x10, 0x12, 0x00};
    const uint8_t input[4] = {1, 1, 1, 1};
    uint8_t output[4];

    TEST_ASSERT_TRUE(nfc_mfu_prepare_write(&state, 45, 0, 3,
        static_page, dynamic_page, current, input, output));
    const uint8_t cc_expected[4] = {0xE1, 0x11, 0x13, 0x01};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(cc_expected, output, 4);

    static_page[2] = 0x08;
    TEST_ASSERT_TRUE(nfc_mfu_prepare_write(&state, 45, 0, 2,
        static_page, dynamic_page, static_page, input, output));
    TEST_ASSERT_EQUAL_HEX8(0x10, output[0]);
    TEST_ASSERT_EQUAL_HEX8(0x20, output[1]);
    TEST_ASSERT_EQUAL_HEX8(0x09, output[2]);

    TEST_ASSERT_TRUE(nfc_mfu_prepare_write(&state, 45, 0, 40,
        static_page, dynamic_page, dynamic_page, input, output));
    TEST_ASSERT_EQUAL_HEX8(0x00, output[0]);
    TEST_ASSERT_EQUAL_HEX8(0x01, output[1]);
    TEST_ASSERT_EQUAL_HEX8(0x01, output[2]);
    TEST_ASSERT_EQUAL_HEX8(0xAA, output[3]);
}

void test_mfu_single_counter_increments_once_per_activation(void)
{
    nfc_mfu_access_t state = {.access = 0x10};
    uint32_t counter = 41;
    nfc_mfu_single_counter_read(&state, 2, &counter);
    TEST_ASSERT_EQUAL_UINT32(42, counter);
    nfc_mfu_single_counter_read(&state, 2, &counter);
    TEST_ASSERT_EQUAL_UINT32(42, counter);

    state.counter_read = false;
    counter = 0x00FFFFFFU;
    nfc_mfu_single_counter_read(&state, 2, &counter);
    TEST_ASSERT_EQUAL_UINT32(0x00FFFFFFU, counter);
    TEST_ASSERT_TRUE(state.counter_read);

    state.counter_read = false;
    state.access = 0;
    nfc_mfu_single_counter_read(&state, 2, &counter);
    TEST_ASSERT_EQUAL_UINT32(0x00FFFFFFU, counter);
    TEST_ASSERT_FALSE(state.counter_read);
    nfc_mfu_single_counter_read(&state, 0, &counter);
    nfc_mfu_single_counter_read(NULL, 2, &counter);
    nfc_mfu_single_counter_read(&state, 2, NULL);
}

void test_mfu_mirror_supports_uid_counter_and_protection(void)
{
    const uint8_t uid[7] = {0, 1, 2, 3, 4, 5, 6};
    nfc_mfu_access_t state = {
        .config_page = 41, .mirror_page = 4, .mirror_config = 0x40,
        .access = 0x10,
    };
    uint8_t page[4] = {0xAA, 0xAA, 0xAA, 0xAA};
    nfc_mfu_mirror_start(&state, 2, uid, sizeof(uid), 4, 0x010203);
    TEST_ASSERT_TRUE(state.mirror_enabled);
    TEST_ASSERT_EQUAL_STRING("00010203040506x010203", state.mirror_data);
    nfc_mfu_mirror_page(&state, 4, page);
    const uint8_t first[4] = {'0', '0', '0', '1'};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(first, page, 4);
    nfc_mfu_mirror_page(&state, 5, page);
    const uint8_t second[4] = {'0', '2', '0', '3'};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(second, page, 4);

    state.mirror_config = 0x80;
    nfc_mfu_mirror_start(&state, 2, uid, sizeof(uid), 4, 0x010203);
    nfc_mfu_mirror_page(&state, 4, page);
    const uint8_t counter[4] = {'0', '1', '0', '2'};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(counter, page, 4);

    state.mirror_config = 0xC0;
    state.access = 0x18;
    state.authenticated = false;
    nfc_mfu_mirror_start(&state, 2, uid, sizeof(uid), 4, 0x010203);
    nfc_mfu_mirror_page(&state, 4, page);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(first, page, 4);
    state.mirror_config = 0x80;
    nfc_mfu_mirror_start(&state, 2, uid, sizeof(uid), 4, 0x010203);
    TEST_ASSERT_FALSE(state.mirror_enabled);
    state.authenticated = true;
    nfc_mfu_mirror_start(&state, 2, uid, sizeof(uid), 4, 0x010203);
    TEST_ASSERT_TRUE(state.mirror_enabled);

    state.mirror_page = 3;
    nfc_mfu_mirror_start(&state, 2, uid, sizeof(uid), 4, 0x010203);
    TEST_ASSERT_FALSE(state.mirror_enabled);
    nfc_mfu_mirror_start(&state, 0, uid, sizeof(uid), 4, 0x010203);
    TEST_ASSERT_FALSE(state.mirror_enabled);
}

int main(void)
{
    UNITY_BEGIN();

    /* nfc_manufacturer_name */
    RUN_TEST(test_mfr_nxp);
    RUN_TEST(test_mfr_stmicro);
    RUN_TEST(test_mfr_motorola);
    RUN_TEST(test_mfr_ti);
    RUN_TEST(test_mfr_samsung);
    RUN_TEST(test_mfr_lg);
    RUN_TEST(test_mfr_em_micro);
    RUN_TEST(test_mfr_siliconcraft);
    RUN_TEST(test_mfr_unknown_zero);
    RUN_TEST(test_mfr_unknown_ff);
    RUN_TEST(test_mfr_unknown_mid_range);
    RUN_TEST(test_mfr_returns_nonnull);

    /* nfc_sak_type_str */
    RUN_TEST(test_sak_classic_1k);
    RUN_TEST(test_sak_classic_4k);
    RUN_TEST(test_sak_classic_mini);
    RUN_TEST(test_sak_classic_2k);
    RUN_TEST(test_sak_classic_4k_plus);
    RUN_TEST(test_sak_ultralight_ntag);
    RUN_TEST(test_sak_ultralight_wrong_atqa);
    RUN_TEST(test_sak_desfire_iso_dep);
    RUN_TEST(test_sak_classic_iso_dep);
    RUN_TEST(test_sak_classic_desfire);
    RUN_TEST(test_sak_other);
    RUN_TEST(test_sak_returns_nonnull);

    /* nfc_uid_fmt */
    RUN_TEST(test_uid_fmt_single_byte);
    RUN_TEST(test_uid_fmt_four_bytes);
    RUN_TEST(test_uid_fmt_seven_bytes);
    RUN_TEST(test_uid_fmt_ten_bytes);
    RUN_TEST(test_uid_fmt_zero_len);
    RUN_TEST(test_uid_fmt_null_uid);
    RUN_TEST(test_uid_fmt_null_out_no_crash);
    RUN_TEST(test_uid_fmt_zero_out_size_no_crash);
    RUN_TEST(test_uid_fmt_all_zeros);
    RUN_TEST(test_uid_fmt_all_ff);

    /* nfc_uid_step — increment */
    RUN_TEST(test_uid_step_increment_basic);
    RUN_TEST(test_uid_step_increment_carry);
    RUN_TEST(test_uid_step_increment_multi_carry);
    RUN_TEST(test_uid_step_increment_full_wrap);

    /* nfc_uid_step — decrement */
    RUN_TEST(test_uid_step_decrement_basic);
    RUN_TEST(test_uid_step_decrement_borrow);
    RUN_TEST(test_uid_step_decrement_multi_borrow);
    RUN_TEST(test_uid_step_decrement_full_wrap);

    /* nfc_uid_step — guards */
    RUN_TEST(test_uid_step_null_uid_no_crash);
    RUN_TEST(test_uid_step_zero_len_no_change);
    RUN_TEST(test_uid_step_zero_dir_no_change);
    RUN_TEST(test_uid_step_single_byte_increment);
    RUN_TEST(test_uid_step_single_byte_wrap);

    RUN_TEST(test_mfu_info_formats_common_ndef_and_version_fields);
    RUN_TEST(test_mfu_version_capabilities_match_reference_models);
    RUN_TEST(test_mfu_info_rejects_invalid_inputs_and_overflow);
    RUN_TEST(test_mfu_counter_add_enforces_24_bit_limits);
    RUN_TEST(test_mfu_password_auth_tracks_limits_and_success);
    RUN_TEST(test_mfu_page_access_enforces_auth0_prot_and_cfglck);
    RUN_TEST(test_mfu_write_rejects_uid_and_locked_pages);
    RUN_TEST(test_mfu_lock_and_capability_writes_are_one_way);
    RUN_TEST(test_mfu_single_counter_increments_once_per_activation);
    RUN_TEST(test_mfu_mirror_supports_uid_counter_and_protection);
    return UNITY_END();
}
