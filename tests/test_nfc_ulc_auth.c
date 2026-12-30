/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_ulc_auth.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static const uint8_t key[NFC_ULC_AUTH_KEY_SIZE] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
};
static const uint8_t rnd_a[NFC_ULC_AUTH_BLOCK_SIZE] = {
    0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
};
static const uint8_t encrypted_rnd_b[NFC_ULC_AUTH_BLOCK_SIZE] = {
    0x97, 0x0B, 0xB3, 0xC1, 0xA7, 0xB1, 0x0A, 0xE6,
};
static const uint8_t expected_request[NFC_ULC_AUTH_REQUEST_SIZE] = {
    0xBB, 0x8E, 0xCD, 0x36, 0x9C, 0x18, 0xCA, 0x88,
    0x67, 0x93, 0x4B, 0x1C, 0x45, 0x76, 0x93, 0x8D,
};
static const uint8_t encrypted_rnd_a[NFC_ULC_AUTH_BLOCK_SIZE] = {
    0xA3, 0x20, 0x83, 0x6D, 0xFF, 0x8B, 0x13, 0x21,
};

void test_ulc_auth_rotate_left_matches_momentum(void)
{
    const uint8_t input[8] = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17};
    const uint8_t expected[8] = {0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x10};
    uint8_t output[8];
    nfc_ulc_auth_rotate_left(input, output);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, output, sizeof(output));
}

void test_ulc_auth_request_matches_openssl_vector(void)
{
    nfc_ulc_auth_session_t session;
    uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE];
    nfc_ulc_auth_session_init(&session, rnd_a);

    TEST_ASSERT_TRUE(nfc_ulc_auth_request(&session, key, encrypted_rnd_b, request));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_request, request, sizeof(request));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_request + NFC_ULC_AUTH_BLOCK_SIZE,
                                  session.response_iv, sizeof(session.response_iv));
}

void test_ulc_auth_verifies_response_and_rejects_tampering(void)
{
    nfc_ulc_auth_session_t session;
    uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE];
    uint8_t modified[NFC_ULC_AUTH_BLOCK_SIZE];
    nfc_ulc_auth_session_init(&session, rnd_a);
    TEST_ASSERT_TRUE(nfc_ulc_auth_request(&session, key, encrypted_rnd_b, request));

    TEST_ASSERT_TRUE(nfc_ulc_auth_verify(&session, key, encrypted_rnd_a));
    memcpy(modified, encrypted_rnd_a, sizeof(modified));
    modified[3] ^= 0x01;
    TEST_ASSERT_FALSE(nfc_ulc_auth_verify(&session, key, modified));
}

void test_ulc_auth_rejects_wrong_key(void)
{
    nfc_ulc_auth_session_t session;
    uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE];
    uint8_t wrong_key[NFC_ULC_AUTH_KEY_SIZE];
    memcpy(wrong_key, key, sizeof(wrong_key));
    wrong_key[0] ^= 0x80;
    nfc_ulc_auth_session_init(&session, rnd_a);
    TEST_ASSERT_TRUE(nfc_ulc_auth_request(&session, key, encrypted_rnd_b, request));
    TEST_ASSERT_FALSE(nfc_ulc_auth_verify(&session, wrong_key, encrypted_rnd_a));
}

void test_ulc_listener_and_reader_interoperate_with_momentum_iv_chaining(void)
{
    const uint8_t rnd_b[8] = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17};
    nfc_ulc_listener_auth_t listener;
    nfc_ulc_auth_session_t reader;
    uint8_t tag_response[9];
    uint8_t reader_request[NFC_ULC_AUTH_REQUEST_SIZE];

    TEST_ASSERT_TRUE(nfc_ulc_listener_auth_start(&listener, key, rnd_b, tag_response));
    TEST_ASSERT_EQUAL_HEX8(0xAF, tag_response[0]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(encrypted_rnd_b, &tag_response[1], 8);
    nfc_ulc_auth_session_init(&reader, rnd_a);
    TEST_ASSERT_TRUE(nfc_ulc_auth_request(&reader, key, &tag_response[1], reader_request));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_request, reader_request, sizeof(reader_request));

    TEST_ASSERT_TRUE(nfc_ulc_listener_auth_finish(&listener, key, reader_request, tag_response));
    TEST_ASSERT_TRUE(listener.authenticated);
    TEST_ASSERT_EQUAL_HEX8(0x00, tag_response[0]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(encrypted_rnd_a, &tag_response[1], 8);
    TEST_ASSERT_TRUE(nfc_ulc_auth_verify(&reader, key, &tag_response[1]));
    TEST_ASSERT_FALSE(nfc_ulc_listener_auth_finish(&listener, key, reader_request, tag_response));
}

void test_ulc_listener_rejects_tampered_reader_request(void)
{
    const uint8_t rnd_b[8] = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17};
    nfc_ulc_listener_auth_t listener;
    uint8_t response[9];
    uint8_t modified[NFC_ULC_AUTH_REQUEST_SIZE];
    TEST_ASSERT_TRUE(nfc_ulc_listener_auth_start(&listener, key, rnd_b, response));
    memcpy(modified, expected_request, sizeof(modified));
    modified[12] ^= 1;
    TEST_ASSERT_FALSE(nfc_ulc_listener_auth_finish(&listener, key, modified, response));
    TEST_ASSERT_FALSE(listener.authenticated);
    TEST_ASSERT_FALSE(listener.awaiting_reader);
}

void test_ulc_listener_access_honors_auth0_auth1_and_key_pages(void)
{
    TEST_ASSERT_TRUE(nfc_ulc_listener_page_access(20, false, 21, 0, false));
    TEST_ASSERT_TRUE(nfc_ulc_listener_page_access(20, true, 21, 0, false));
    TEST_ASSERT_FALSE(nfc_ulc_listener_page_access(20, false, 20, 0, false));
    TEST_ASSERT_FALSE(nfc_ulc_listener_page_access(20, true, 20, 0, false));
    TEST_ASSERT_TRUE(nfc_ulc_listener_page_access(20, false, 20, 1, false));
    TEST_ASSERT_FALSE(nfc_ulc_listener_page_access(20, true, 20, 1, false));
    TEST_ASSERT_TRUE(nfc_ulc_listener_page_access(20, true, 20, 1, true));
    TEST_ASSERT_TRUE(nfc_ulc_listener_page_access(44, true, 3, 0, false));
    TEST_ASSERT_FALSE(nfc_ulc_listener_page_access(48, false, 3, 0, true));
    for (uint16_t page = 4; page < 8; page++) {
        TEST_ASSERT_EQUAL(page < 5,
                          nfc_ulc_listener_page_access(page, false, 5, 0, false));
    }
}

void test_ulc_key_line_parser_accepts_dictionary_and_spaced_forms(void)
{
    uint8_t parsed[NFC_ULC_AUTH_KEY_SIZE];
    TEST_ASSERT_TRUE(nfc_ulc_parse_key_line(
        "000102030405060708090A0B0C0D0E0F", parsed));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(key, parsed, sizeof(key));

    TEST_ASSERT_TRUE(nfc_ulc_parse_key_line(
        "  00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f\r\n", parsed));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(key, parsed, sizeof(key));
}

void test_ulc_key_line_parser_rejects_malformed_input(void)
{
    uint8_t parsed[NFC_ULC_AUTH_KEY_SIZE];
    const char *invalid[] = {
        NULL, "", "# comment", "00", "000102030405060708090A0B0C0D0E0F00",
        "000102030405060708090A0B0C0D0E0G", "0001020304050607 08090A0B0C0D0E0Fjunk",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
        TEST_ASSERT_FALSE(nfc_ulc_parse_key_line(invalid[i], parsed));
    TEST_ASSERT_FALSE(nfc_ulc_parse_key_line("000102030405060708090A0B0C0D0E0F", NULL));
}

void test_ulc_key_formatter_round_trips_canonical_uppercase(void)
{
    char text[33];
    uint8_t parsed[NFC_ULC_AUTH_KEY_SIZE];
    nfc_ulc_format_key_line(key, text);
    TEST_ASSERT_EQUAL_STRING("000102030405060708090A0B0C0D0E0F", text);
    TEST_ASSERT_TRUE(nfc_ulc_parse_key_line(text, parsed));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(key, parsed, sizeof(key));
    nfc_ulc_format_key_line(NULL, text);
    TEST_ASSERT_EQUAL_STRING("", text);
}

void test_ulc_ndef_write_range_stays_within_user_pages(void)
{
    TEST_ASSERT_TRUE(nfc_ulc_ndef_write_range_valid(4, 36));
    TEST_ASSERT_TRUE(nfc_ulc_ndef_write_range_valid(5, 35));
    TEST_ASSERT_FALSE(nfc_ulc_ndef_write_range_valid(4, 37));
    TEST_ASSERT_FALSE(nfc_ulc_ndef_write_range_valid(5, 36));
    TEST_ASSERT_FALSE(nfc_ulc_ndef_write_range_valid(3, 1));
    TEST_ASSERT_FALSE(nfc_ulc_ndef_write_range_valid(4, UINT16_MAX));
}

void test_ulc_repeated_key_halves_match_single_des_openssl_cbc(void)
{
    const uint8_t repeated[16] = {1, 2, 3, 4, 5, 6, 7, 8, 1, 2, 3, 4, 5, 6, 7, 8};
    const uint8_t encrypted_b[8] = {0x76, 0xE6, 0x90, 0xBE, 0xE8, 0x2E, 0x54, 0x7B};
    const uint8_t expected[16] = {
        0x51, 0xBD, 0x4A, 0x24, 0x24, 0x73, 0x10, 0x3E,
        0xE5, 0xE3, 0x1B, 0xCB, 0x81, 0x2A, 0x35, 0xB3,
    };
    nfc_ulc_auth_session_t session;
    uint8_t actual[16];
    nfc_ulc_auth_session_init(&session, rnd_a);
    TEST_ASSERT_TRUE(nfc_ulc_auth_request(&session, repeated, encrypted_b, actual));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, actual, sizeof(expected));
}

void test_desfire_3key_auth_matches_openssl_and_rejects_tampering(void)
{
    const uint8_t key_3key[NFC_ULC_AUTH_KEY_SIZE_3KEY] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
        0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
        0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
    };
    const uint8_t random_a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    const uint8_t encrypted_b[8] = {
        0x65, 0xAB, 0xD6, 0xAE, 0x1A, 0xD5, 0x85, 0x20,
    };
    const uint8_t expected[16] = {
        0x83, 0x83, 0x87, 0xAC, 0x08, 0x8E, 0x47, 0x36,
        0x6E, 0x17, 0x96, 0xF5, 0x2D, 0x72, 0xD3, 0x00,
    };
    const uint8_t encrypted_a[8] = {
        0xFA, 0xD3, 0x17, 0x72, 0x09, 0x95, 0xAE, 0xF2,
    };
    nfc_ulc_auth_session_t session;
    uint8_t request[16];
    nfc_ulc_auth_session_init(&session, random_a);
    TEST_ASSERT_TRUE(nfc_ulc_auth_request_ex(
        &session, key_3key, sizeof(key_3key), encrypted_b, request));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, request, sizeof(expected));
    TEST_ASSERT_TRUE(nfc_ulc_auth_verify_ex(
        &session, key_3key, sizeof(key_3key), encrypted_a));
    request[2] ^= 1U;
    TEST_ASSERT_FALSE(nfc_ulc_auth_request_ex(
        &session, key_3key, NFC_ULC_AUTH_KEY_SIZE - 1U, encrypted_b, request));
    TEST_ASSERT_FALSE(nfc_ulc_auth_verify_ex(
        &session, key_3key, NFC_ULC_AUTH_KEY_SIZE_3KEY + 1U, encrypted_a));
}

void test_desfire_single_des_uses_eight_byte_openssl_schedule(void)
{
    const uint8_t key_single[NFC_ULC_AUTH_KEY_SIZE_SINGLE] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    };
    const uint8_t random_a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    const uint8_t encrypted_b[8] = {
        0x13, 0x7F, 0x1B, 0xD9, 0x82, 0x24, 0x01, 0x53,
    };
    const uint8_t expected[16] = {
        0xA9, 0x84, 0x91, 0x76, 0x1B, 0x46, 0x4B, 0x88,
        0x99, 0x3A, 0x8E, 0xD4, 0x41, 0x7E, 0x5F, 0xDA,
    };
    const uint8_t encrypted_a[8] = {
        0x8E, 0x1E, 0xBC, 0x7A, 0x96, 0xA1, 0x9E, 0x7C,
    };
    nfc_ulc_auth_session_t session;
    uint8_t request[16];
    nfc_ulc_auth_session_init(&session, random_a);
    TEST_ASSERT_TRUE(nfc_ulc_auth_request_ex(
        &session, key_single, sizeof(key_single), encrypted_b, request));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, request, sizeof(expected));
    TEST_ASSERT_TRUE(nfc_ulc_auth_verify_ex(
        &session, key_single, sizeof(key_single), encrypted_a));
    request[0] ^= 1U;
    TEST_ASSERT_FALSE(nfc_ulc_auth_request_ex(
        &session, key_single, NFC_ULC_AUTH_KEY_SIZE_SINGLE + 1U, encrypted_b, request));
}

void test_desfire_sized_key_parser_accepts_16_and_24_bytes(void)
{
    uint8_t parsed[NFC_ULC_AUTH_KEY_SIZE_3KEY];
    uint8_t size = 0;
    TEST_ASSERT_TRUE(nfc_ulc_parse_key_sized(
        "000102030405060708090A0B0C0D0E0F", parsed, sizeof(parsed), &size));
    TEST_ASSERT_EQUAL_UINT8(NFC_ULC_AUTH_KEY_SIZE, size);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(key, parsed, NFC_ULC_AUTH_KEY_SIZE);
    TEST_ASSERT_TRUE(nfc_ulc_parse_key_sized(
        "00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F "
        "10 11 12 13 14 15 16 17\r\n", parsed, sizeof(parsed), &size));
    TEST_ASSERT_EQUAL_UINT8(NFC_ULC_AUTH_KEY_SIZE_3KEY, size);
    TEST_ASSERT_EQUAL_HEX8(0x17, parsed[NFC_ULC_AUTH_KEY_SIZE_3KEY - 1U]);
    TEST_ASSERT_FALSE(nfc_ulc_parse_key_sized(
        "000102030405060708090A0B0C0D0E0F10", parsed, sizeof(parsed), &size));
    TEST_ASSERT_FALSE(nfc_ulc_parse_key_sized(
        "000102030405060708090A0B0C0D0E0F", NULL, NFC_ULC_AUTH_KEY_SIZE, &size));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ulc_auth_rotate_left_matches_momentum);
    RUN_TEST(test_ulc_auth_request_matches_openssl_vector);
    RUN_TEST(test_ulc_auth_verifies_response_and_rejects_tampering);
    RUN_TEST(test_ulc_auth_rejects_wrong_key);
    RUN_TEST(test_ulc_repeated_key_halves_match_single_des_openssl_cbc);
    RUN_TEST(test_ulc_listener_and_reader_interoperate_with_momentum_iv_chaining);
    RUN_TEST(test_ulc_listener_rejects_tampered_reader_request);
    RUN_TEST(test_ulc_listener_access_honors_auth0_auth1_and_key_pages);
    RUN_TEST(test_ulc_key_line_parser_accepts_dictionary_and_spaced_forms);
    RUN_TEST(test_ulc_key_line_parser_rejects_malformed_input);
    RUN_TEST(test_ulc_key_formatter_round_trips_canonical_uppercase);
    RUN_TEST(test_ulc_ndef_write_range_stays_within_user_pages);
    RUN_TEST(test_desfire_3key_auth_matches_openssl_and_rejects_tampering);
    RUN_TEST(test_desfire_single_des_uses_eight_byte_openssl_schedule);
    RUN_TEST(test_desfire_sized_key_parser_accepts_16_and_24_bytes);
    return UNITY_END();
}
