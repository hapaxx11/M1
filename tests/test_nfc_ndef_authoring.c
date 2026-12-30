#include "unity.h"

#include <string.h>

#include "nfc_ndef_authoring.h"
#include "nfc_ndef_encode.h"

void setUp(void) {}
void tearDown(void) {}

static uint8_t output[256];

void test_authoring_uri_encodes_automatically_compressed_url(void)
{
    size_t size = nfc_ndef_authoring_encode(
        NFC_NDEF_AUTHOR_URI, "https://example.com", NULL, output, sizeof(output));

    TEST_ASSERT_TRUE(size > 0);
    TEST_ASSERT_EQUAL_HEX8(0x03, output[0]);
    TEST_ASSERT_EQUAL_HEX8(0x04, output[6]);
}

void test_authoring_text_and_phone_records(void)
{
    size_t size = nfc_ndef_authoring_encode(
        NFC_NDEF_AUTHOR_TEXT, "Hello", NULL, output, sizeof(output));
    TEST_ASSERT_TRUE(size > 0);
    TEST_ASSERT_EQUAL_HEX8('T', output[5]);

    size = nfc_ndef_authoring_encode(
        NFC_NDEF_AUTHOR_PHONE, "+123456789", NULL, output, sizeof(output));
    TEST_ASSERT_TRUE(size > 0);
    TEST_ASSERT_EQUAL_HEX8('U', output[5]);
    TEST_ASSERT_EQUAL_HEX8(NDEF_URI_TEL, output[6]);
}

void test_authoring_wifi_handles_password_and_open_network(void)
{
    size_t secured_size = nfc_ndef_authoring_encode(
        NFC_NDEF_AUTHOR_WIFI, "M1-net", "secret", output, sizeof(output));
    TEST_ASSERT_TRUE(secured_size > 0);

    size_t open_size = nfc_ndef_authoring_encode(
        NFC_NDEF_AUTHOR_WIFI, "M1-net", "", output, sizeof(output));
    TEST_ASSERT_TRUE(open_size > 0);
    TEST_ASSERT_TRUE(open_size < secured_size);
}

void test_authoring_rejects_invalid_inputs_and_small_output(void)
{
    TEST_ASSERT_EQUAL_UINT(
        0, nfc_ndef_authoring_encode(NFC_NDEF_AUTHOR_URI, "", NULL, output, sizeof(output)));
    TEST_ASSERT_EQUAL_UINT(
        0, nfc_ndef_authoring_encode(NFC_NDEF_AUTHOR_URI, "https://x", NULL, NULL, sizeof(output)));
    TEST_ASSERT_EQUAL_UINT(
        0, nfc_ndef_authoring_encode(NFC_NDEF_AUTHOR_URI, "https://x", NULL, output, 1));
    TEST_ASSERT_EQUAL_UINT(
        0, nfc_ndef_authoring_encode((nfc_ndef_authoring_type_t)99, "x", NULL, output, sizeof(output)));
}

void test_authoring_capacity_uses_type2_cc_user_pages(void)
{
    const uint8_t cc[4] = {0xE1u, 0x10u, 0x04u, 0x00u};

    TEST_ASSERT_TRUE(nfc_ndef_authoring_fits_capacity(32u, cc));
    TEST_ASSERT_FALSE(nfc_ndef_authoring_fits_capacity(36u, cc));
}

void test_authoring_capacity_rejects_invalid_or_missing_cc(void)
{
    const uint8_t valid_cc[4] = {0xE1u, 0x10u, 0x12u, 0x00u};
    const uint8_t invalid_cc[4] = {0x00u, 0x10u, 0x12u, 0x00u};
    const uint8_t unsupported_version[4] = {0xE1u, 0x20u, 0x12u, 0x00u};
    const uint8_t zero_capacity[4] = {0xE1u, 0x10u, 0x00u, 0x00u};

    TEST_ASSERT_TRUE(nfc_ndef_authoring_fits_capacity(144u, valid_cc));
    TEST_ASSERT_FALSE(nfc_ndef_authoring_fits_capacity(148u, valid_cc));
    TEST_ASSERT_FALSE(nfc_ndef_authoring_fits_capacity(4u, invalid_cc));
    TEST_ASSERT_FALSE(nfc_ndef_authoring_fits_capacity(4u, unsupported_version));
    TEST_ASSERT_FALSE(nfc_ndef_authoring_fits_capacity(4u, zero_capacity));
    TEST_ASSERT_FALSE(nfc_ndef_authoring_fits_capacity(0u, valid_cc));
    TEST_ASSERT_FALSE(nfc_ndef_authoring_fits_capacity(4u, NULL));
}

void test_t4t_capacity_requires_writable_ndef_file_and_bounded_message(void)
{
    const uint8_t cc[15] = {
        0x00, 0x0F, 0x20, 0x00, 0x3B, 0x00, 0x34,
        0x04, 0x06, 0xE1, 0x04, 0x01, 0x00, 0x00, 0x00,
    };
    TEST_ASSERT_TRUE(nfc_ndef_t4t_write_capacity(cc, sizeof(cc), 256));
    TEST_ASSERT_FALSE(nfc_ndef_t4t_write_capacity(cc, sizeof(cc), 257));
    TEST_ASSERT_FALSE(nfc_ndef_t4t_write_capacity(cc, sizeof(cc), 0));
    TEST_ASSERT_FALSE(nfc_ndef_t4t_write_capacity(cc, 14, 1));
    TEST_ASSERT_FALSE(nfc_ndef_t4t_write_capacity(NULL, sizeof(cc), 1));
}

void test_t4t_capacity_rejects_bad_length_tlv_and_write_access(void)
{
    uint8_t cc[15] = {
        0x00, 0x0F, 0x20, 0x00, 0x3B, 0x00, 0x34,
        0x04, 0x06, 0xE1, 0x04, 0x00, 0x20, 0x00, 0x00,
    };
    TEST_ASSERT_TRUE(nfc_ndef_t4t_write_capacity(cc, sizeof(cc), 32));
    const uint8_t offsets[] = {0, 2, 7, 8, 9, 10, 14};
    const uint8_t values[] = {1, 0, 0, 0, 0, 0, 0xFF};
    for (size_t i = 0; i < sizeof(offsets); i++) {
        uint8_t invalid[15];
        memcpy(invalid, cc, sizeof(invalid));
        invalid[offsets[i]] = values[i];
        TEST_ASSERT_FALSE(nfc_ndef_t4t_write_capacity(invalid, sizeof(invalid), 32));
    }
}

void test_ndef_key_parse_infers_ntag_password_and_ulc_key(void)
{
    nfc_ndef_key_t key;
    TEST_ASSERT_TRUE(nfc_ndef_key_parse("DEADBEEF", &key));
    TEST_ASSERT_EQUAL(NFC_NDEF_KEY_NTAG_PWD, key.type);
    const uint8_t pwd[4] = {0xDE, 0xAD, 0xBE, 0xEF};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(pwd, key.data.pwd, sizeof(pwd));

    TEST_ASSERT_TRUE(nfc_ndef_key_parse(
        "00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\r\n", &key));
    TEST_ASSERT_EQUAL(NFC_NDEF_KEY_ULC_3DES, key.type);
    for (uint8_t i = 0; i < 16; i++) TEST_ASSERT_EQUAL_UINT8(i, key.data.ulc[i]);
}

void test_ndef_key_parse_rejects_other_lengths_and_malformed_text(void)
{
    nfc_ndef_key_t key;
    const char *invalid[] = {
        NULL, "", "# comment", "00", "001122", "0011223344",
        "000102030405060708090A0B0C0D0E", "000102030405060708090A0B0C0D0E0F00",
        "DEADBEEG", "DEADBEEFjunk",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
        TEST_ASSERT_FALSE(nfc_ndef_key_parse(invalid[i], &key));
    TEST_ASSERT_FALSE(nfc_ndef_key_parse("DEADBEEF", NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_authoring_uri_encodes_automatically_compressed_url);
    RUN_TEST(test_authoring_text_and_phone_records);
    RUN_TEST(test_authoring_wifi_handles_password_and_open_network);
    RUN_TEST(test_authoring_rejects_invalid_inputs_and_small_output);
    RUN_TEST(test_authoring_capacity_uses_type2_cc_user_pages);
    RUN_TEST(test_authoring_capacity_rejects_invalid_or_missing_cc);
    RUN_TEST(test_t4t_capacity_requires_writable_ndef_file_and_bounded_message);
    RUN_TEST(test_t4t_capacity_rejects_bad_length_tlv_and_write_access);
    RUN_TEST(test_ndef_key_parse_infers_ntag_password_and_ulc_key);
    RUN_TEST(test_ndef_key_parse_rejects_other_lengths_and_malformed_text);
    return UNITY_END();
}
