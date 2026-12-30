/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_dump_cli.h"
#include "ff.h"
#include "nfc_ctx.h"

#include <stdio.h>
#include <string.h>

static nfc_dump_cli_request_t request;

void setUp(void) { memset(&request, 0xA5, sizeof(request)); }
void tearDown(void) {}

void test_dump_defaults_to_automatic_filename_and_timeout(void)
{
    TEST_ASSERT_TRUE(nfc_dump_cli_parse("nfc dump", &request));
    TEST_ASSERT_EQUAL_UINT32(NFC_DUMP_CLI_DEFAULT_TIMEOUT_MS, request.timeout_ms);
    TEST_ASSERT_EQUAL_CHAR('\0', request.path[0]);
}

void test_dump_accepts_filename_timeout_and_long_options(void)
{
    TEST_ASSERT_TRUE(nfc_dump_cli_parse(
        "nfc dump -t 250 -f 0:/NFC/test.nfc", &request));
    TEST_ASSERT_EQUAL_UINT32(250U, request.timeout_ms);
    TEST_ASSERT_EQUAL_STRING("0:/NFC/test.nfc", request.path);

    TEST_ASSERT_TRUE(nfc_dump_cli_parse(
        "nfc dump --file 0:/NFC/other.nfc --timeout 10000", &request));
    TEST_ASSERT_EQUAL_UINT32(10000U, request.timeout_ms);
    TEST_ASSERT_EQUAL_STRING("0:/NFC/other.nfc", request.path);
}

void test_dump_accepts_ntag_password_and_ulc_key(void)
{
    TEST_ASSERT_TRUE(nfc_dump_cli_parse(
        "nfc dump -k 0102aAff -t 100 -f 0:/NFC/key.nfc", &request));
    TEST_ASSERT_EQUAL_UINT8(4U, request.key_len);
    TEST_ASSERT_EQUAL_UINT8(0x01, request.key[0]);
    TEST_ASSERT_EQUAL_UINT8(0xFF, request.key[3]);

    TEST_ASSERT_TRUE(nfc_dump_cli_parse(
        "nfc dump --key 000102030405060708090A0B0C0D0E0F", &request));
    TEST_ASSERT_EQUAL_UINT8(16U, request.key_len);
    TEST_ASSERT_EQUAL_UINT8(0x0F, request.key[15]);
}

void test_dump_accepts_every_momentum_protocol_name(void)
{
    const char *names[] = {"14_3a", "14_3b", "14_4a", "14_4b", "15", "felica",
                           "mfu", "mfc", "mfp", "des", "slix", "st25", "ntag4", "t4t"};
    for (size_t i = 0U; i < sizeof(names) / sizeof(names[0]); i++) {
        char command[64];
        snprintf(command, sizeof(command), "nfc dump --protocol %s -t 100", names[i]);
        TEST_ASSERT_TRUE(nfc_dump_cli_parse(command, &request));
        TEST_ASSERT_EQUAL(i + 1U, request.protocol);
    }
    const bool nfca[] = {false, true, false, true, false, false, false,
                         true, true, true, true, false, false, true, true};
    for (size_t i = 0U; i < sizeof(nfca) / sizeof(nfca[0]); i++)
        TEST_ASSERT_EQUAL(nfca[i], nfc_dump_protocol_is_nfca((nfc_dump_protocol_t)i));
}

void test_dump_protocol_matching_distinguishes_card_families(void)
{
#define MATCHES(protocol, tech, family) \
    nfc_dump_protocol_matches(protocol, tech, family, 0U, 0U, false, NULL, 0U, NULL, 0U)
    TEST_ASSERT_TRUE(MATCHES(NFC_DUMP_PROTOCOL_AUTO, M1NFC_TECH_A, M1NFC_FAM_GENERIC));
    TEST_ASSERT_TRUE(MATCHES(NFC_DUMP_PROTOCOL_14_3A, M1NFC_TECH_A, M1NFC_FAM_GENERIC));
    TEST_ASSERT_FALSE(MATCHES(NFC_DUMP_PROTOCOL_14_3A, M1NFC_TECH_B, M1NFC_FAM_GENERIC));
    TEST_ASSERT_TRUE(MATCHES(NFC_DUMP_PROTOCOL_MFU, M1NFC_TECH_A, M1NFC_FAM_ULTRALIGHT));
    TEST_ASSERT_TRUE(MATCHES(NFC_DUMP_PROTOCOL_MFC, M1NFC_TECH_A, M1NFC_FAM_CLASSIC));
    TEST_ASSERT_TRUE(MATCHES(NFC_DUMP_PROTOCOL_DES, M1NFC_TECH_A, M1NFC_FAM_DESFIRE));
    TEST_ASSERT_TRUE(MATCHES(NFC_DUMP_PROTOCOL_NTAG4, M1NFC_TECH_A, M1NFC_FAM_NTAG4XX));
    TEST_ASSERT_TRUE(MATCHES(NFC_DUMP_PROTOCOL_T4T, M1NFC_TECH_A, M1NFC_FAM_T4T));
    TEST_ASSERT_TRUE(MATCHES(NFC_DUMP_PROTOCOL_15, M1NFC_TECH_V, M1NFC_FAM_15693));
    TEST_ASSERT_TRUE(MATCHES(NFC_DUMP_PROTOCOL_FELICA, M1NFC_TECH_F, M1NFC_FAM_FELICA));
    TEST_ASSERT_TRUE(MATCHES(NFC_DUMP_PROTOCOL_ST25, M1NFC_TECH_B, M1NFC_FAM_ST25TB));
    TEST_ASSERT_FALSE(MATCHES(NFC_DUMP_PROTOCOL_DES, M1NFC_TECH_A, M1NFC_FAM_T4T));
    TEST_ASSERT_TRUE(nfc_dump_protocol_matches(NFC_DUMP_PROTOCOL_14_4A, M1NFC_TECH_A,
        M1NFC_FAM_T4T, 0U, 0x20U, true, NULL, 0U, NULL, 0U));
    TEST_ASSERT_TRUE(nfc_dump_protocol_matches(NFC_DUMP_PROTOCOL_14_4B, M1NFC_TECH_B,
        M1NFC_FAM_T4T, 0U, 0U, true, NULL, 0U, NULL, 0U));
#undef MATCHES
}

void test_dump_protocol_matching_identifies_plus_and_slix(void)
{
    const uint8_t ats[] = {0x0C, 0x70, 0, 0, 0, 0xC1, 0x05, 0x2F, 0x2F, 0x01, 0xBC, 0xD6};
    TEST_ASSERT_TRUE(nfc_dump_protocol_matches(NFC_DUMP_PROTOCOL_MFP, M1NFC_TECH_A,
        M1NFC_FAM_CLASSIC, 0x04U, 0x08U, true, ats, sizeof(ats), NULL, 0U));
    TEST_ASSERT_FALSE(nfc_dump_protocol_matches(NFC_DUMP_PROTOCOL_MFC, M1NFC_TECH_A,
        M1NFC_FAM_CLASSIC, 0x04U, 0x08U, true, ats, sizeof(ats), NULL, 0U));
    TEST_ASSERT_TRUE(nfc_dump_protocol_matches(NFC_DUMP_PROTOCOL_MFP, M1NFC_TECH_A,
        M1NFC_FAM_CLASSIC, 0U, 0x10U, false, NULL, 0U, NULL, 0U));

    const uint8_t uid[] = {0xE0, 0x04, 0x01, 0x10, 0, 0, 0, 0};
    TEST_ASSERT_TRUE(nfc_dump_protocol_matches(NFC_DUMP_PROTOCOL_SLIX, M1NFC_TECH_V,
        M1NFC_FAM_15693, 0U, 0U, false, NULL, 0U, uid, sizeof(uid)));
    TEST_ASSERT_FALSE(nfc_dump_protocol_matches(NFC_DUMP_PROTOCOL_SLIX, M1NFC_TECH_V,
        M1NFC_FAM_15693, 0U, 0U, false, NULL, 0U, NULL, 0U));
}

void test_dump_rejects_invalid_or_duplicate_arguments(void)
{
    const char *invalid[] = {
        NULL, "nfc", "nfc dumps", "nfc dump -f", "nfc dump -t",
        "nfc dump -t 0", "nfc dump -t 10001", "nfc dump -t 1x",
        "nfc dump -t -1", "nfc dump -f 0:/NFC/a.nfc -f 0:/NFC/b.nfc",
        "nfc dump -t 10 -t 20", "nfc dump -p unknown", "nfc dump file.nfc",
        "nfc dump -k 00", "nfc dump -k 0001020304050607GG",
        "nfc dump -k 01020304 -k 05060708",
    };
    for (size_t i = 0U; i < sizeof(invalid) / sizeof(invalid[0]); i++)
        TEST_ASSERT_FALSE_MESSAGE(nfc_dump_cli_parse(invalid[i], &request),
                                  invalid[i] != NULL ? invalid[i] : "NULL");
    TEST_ASSERT_FALSE(nfc_dump_cli_parse("nfc dump", NULL));
}

void test_dump_rejects_empty_unterminated_and_oversized_paths(void)
{
    char command[160];
    TEST_ASSERT_FALSE(nfc_dump_cli_parse("nfc dump -f  ", &request));
    TEST_ASSERT_FALSE(nfc_dump_cli_parse("nfc dump -f 0:/NFC/a b.nfc", &request));

    strcpy(command, "nfc dump -f ");
    memset(command + strlen(command), 'A', NFC_DUMP_CLI_PATH_MAX);
    command[12U + NFC_DUMP_CLI_PATH_MAX] = '\0';
    TEST_ASSERT_FALSE(nfc_dump_cli_parse(command, &request));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_dump_defaults_to_automatic_filename_and_timeout);
    RUN_TEST(test_dump_accepts_filename_timeout_and_long_options);
    RUN_TEST(test_dump_accepts_ntag_password_and_ulc_key);
    RUN_TEST(test_dump_accepts_every_momentum_protocol_name);
    RUN_TEST(test_dump_protocol_matching_distinguishes_card_families);
    RUN_TEST(test_dump_protocol_matching_identifies_plus_and_slix);
    RUN_TEST(test_dump_rejects_invalid_or_duplicate_arguments);
    RUN_TEST(test_dump_rejects_empty_unterminated_and_oversized_paths);
    return UNITY_END();
}
