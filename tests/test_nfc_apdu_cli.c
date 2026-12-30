/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_apdu_cli.h"
#include "nfc_nfcv_raw.h"

#include <string.h>

static nfc_apdu_cli_request_t request;

void setUp(void)
{
    memset(&request, 0xA5, sizeof(request));
}

void tearDown(void) {}

void test_parse_single_apdu_with_autodetect(void)
{
    const uint8_t expected[] = {0x00, 0xA4, 0x04, 0x00, 0x00};

    TEST_ASSERT_TRUE(nfc_apdu_cli_parse("nfc apdu -d 00a4040000", &request));
    TEST_ASSERT_EQUAL(NFC_APDU_PROTOCOL_AUTO, request.protocol);
    TEST_ASSERT_EQUAL_UINT8(1U, request.count);
    TEST_ASSERT_EQUAL_UINT16(sizeof(expected), request.length[0]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, request.payload[0], sizeof(expected));
}

void test_parse_protocol_long_options_and_multiple_apdus(void)
{
    TEST_ASSERT_TRUE(nfc_apdu_cli_parse(
        "nfc apdu --protocol 4a --data 00A4 00B0 90FF", &request));
    TEST_ASSERT_EQUAL(NFC_APDU_PROTOCOL_4A, request.protocol);
    TEST_ASSERT_EQUAL_UINT8(3U, request.count);
    TEST_ASSERT_EQUAL_UINT16(2U, request.length[0]);
    TEST_ASSERT_EQUAL_UINT8(0xA4, request.payload[0][1]);
    TEST_ASSERT_EQUAL_UINT8(0xB0, request.payload[1][1]);
    TEST_ASSERT_EQUAL_UINT8(0x90, request.payload[2][0]);
    TEST_ASSERT_EQUAL_UINT8(0xFF, request.payload[2][1]);
}

void test_parse_protocol_4b_and_extra_spaces(void)
{
    TEST_ASSERT_TRUE(nfc_apdu_cli_parse("nfc apdu -p 4b -d  00", &request));
    TEST_ASSERT_EQUAL(NFC_APDU_PROTOCOL_4B, request.protocol);
    TEST_ASSERT_EQUAL_UINT8(1U, request.count);
    TEST_ASSERT_EQUAL_UINT16(1U, request.length[0]);
    TEST_ASSERT_EQUAL_UINT8(0U, request.payload[0][0]);
}

void test_parse_iso15693_protocol(void)
{
    TEST_ASSERT_TRUE(nfc_apdu_cli_parse("nfc apdu -p 15 -d 022B", &request));
    TEST_ASSERT_EQUAL(NFC_APDU_PROTOCOL_15, request.protocol);
    TEST_ASSERT_EQUAL_UINT8(1U, request.count);
    TEST_ASSERT_EQUAL_UINT8(0x02, request.payload[0][0]);
    TEST_ASSERT_EQUAL_UINT8(0x2B, request.payload[0][1]);
}

void test_parse_rejects_invalid_commands_and_hex(void)
{
    const char *invalid[] = {
        NULL, "", "nfc", "nfc apdu", "nfc apdu -d", "nfc apdu -p 4a",
        "nfc apdu -p 17 -d 00", "nfc apdu -p 4A -d 00",
        "nfc apdu -p 4a -d 0", "nfc apdu -d 0G", "nfc apdu -d 00 -p 4a",
        "nfc apdu --protocol 4a", "nfc apdu -x 4a -d 00",
        "nfc apdu -d 00 01 02 03 04",
    };

    for (size_t i = 0U; i < sizeof(invalid) / sizeof(invalid[0]); i++)
        TEST_ASSERT_FALSE_MESSAGE(nfc_apdu_cli_parse(invalid[i], &request),
                                  invalid[i] != NULL ? invalid[i] : "NULL");
    TEST_ASSERT_FALSE(nfc_apdu_cli_parse("nfc apdu -d 00", NULL));
}

void test_parse_rejects_oversized_payload(void)
{
    char command[12U + (NFC_APDU_CLI_PAYLOAD_MAX + 1U) * 2U + 1U];
    strcpy(command, "nfc apdu -d ");
    for (size_t i = strlen(command); i < sizeof(command) - 1U; i++)
        command[i] = '0';
    command[sizeof(command) - 1U] = '\0';

    TEST_ASSERT_FALSE(nfc_apdu_cli_parse(command, &request));
}

void test_parse_accepts_maximum_payload_and_count(void)
{
    char command[12U + NFC_APDU_CLI_PAYLOAD_MAX * 2U + 1U];
    strcpy(command, "nfc apdu -d ");
    for (size_t i = strlen(command); i < sizeof(command) - 1U; i++)
        command[i] = 'A';
    command[sizeof(command) - 1U] = '\0';

    TEST_ASSERT_TRUE(nfc_apdu_cli_parse(command, &request));
    TEST_ASSERT_EQUAL_UINT16(NFC_APDU_CLI_PAYLOAD_MAX, request.length[0]);
    TEST_ASSERT_EQUAL_UINT8(0xAA, request.payload[0][0]);
    TEST_ASSERT_EQUAL_UINT8(0xAA, request.payload[0][NFC_APDU_CLI_PAYLOAD_MAX - 1U]);
}

void test_raw_nfcv_parses_crc_select_timeout_and_data(void)
{
    TEST_ASSERT_TRUE(nfc_raw_cli_parse(
        "nfc raw -p 15 -c -s -k -t 4192 -d 022B", &request));
    TEST_ASSERT_TRUE(request.raw_mode);
    TEST_ASSERT_TRUE(request.append_crc);
    TEST_ASSERT_TRUE(request.select);
    TEST_ASSERT_TRUE(request.keep_field);
    TEST_ASSERT_EQUAL(NFC_APDU_PROTOCOL_15, request.protocol);
    TEST_ASSERT_EQUAL_UINT32(4192U, request.timeout);
    TEST_ASSERT_EQUAL_UINT8(1U, request.count);
    TEST_ASSERT_EQUAL_UINT16(2U, request.length[0]);
    TEST_ASSERT_EQUAL_UINT8(0x2B, request.payload[0][1]);

    TEST_ASSERT_TRUE(nfc_raw_cli_parse(
        "nfc raw --data 02AB --timeout 0 --crc --select --protocol 15", &request));
    TEST_ASSERT_TRUE(request.append_crc);
    TEST_ASSERT_TRUE(request.select);
    TEST_ASSERT_EQUAL_UINT32(0U, request.timeout);
    TEST_ASSERT_EQUAL_UINT8(0xAB, request.payload[0][1]);
}

void test_raw_nfca_accepts_both_protocol_names(void)
{
    const char *commands[] = {
        "nfc raw -p 14a -c -d 0300",
        "nfc raw --protocol iso14a --data 0300 --crc",
    };
    for (size_t i = 0U; i < sizeof(commands) / sizeof(commands[0]); i++) {
        TEST_ASSERT_TRUE(nfc_raw_cli_parse(commands[i], &request));
        TEST_ASSERT_TRUE(request.raw_mode);
        TEST_ASSERT_TRUE(request.append_crc);
        TEST_ASSERT_EQUAL(NFC_APDU_PROTOCOL_4A, request.protocol);
        TEST_ASSERT_EQUAL_UINT8(1U, request.count);
        TEST_ASSERT_EQUAL_UINT16(2U, request.length[0]);
        TEST_ASSERT_EQUAL_HEX8(0x03, request.payload[0][0]);
        TEST_ASSERT_EQUAL_HEX8(0x00, request.payload[0][1]);
    }
}

void test_raw_nfcb_accepts_both_protocol_names(void)
{
    const char *commands[] = {
        "nfc raw -p 14b -c -d 050000",
        "nfc raw --protocol iso14b --data 050000 --crc",
    };
    for (size_t i = 0U; i < sizeof(commands) / sizeof(commands[0]); i++) {
        TEST_ASSERT_TRUE(nfc_raw_cli_parse(commands[i], &request));
        TEST_ASSERT_TRUE(request.raw_mode);
        TEST_ASSERT_TRUE(request.append_crc);
        TEST_ASSERT_EQUAL(NFC_APDU_PROTOCOL_4B, request.protocol);
        TEST_ASSERT_EQUAL_UINT8(1U, request.count);
        TEST_ASSERT_EQUAL_UINT16(3U, request.length[0]);
        TEST_ASSERT_EQUAL_HEX8(0x05, request.payload[0][0]);
    }
}

void test_raw_felica_parses_protocol_and_crc_known_answer(void)
{
    TEST_ASSERT_TRUE(nfc_raw_cli_parse(
        "nfc raw --protocol felica --data 0600 --crc", &request));
    TEST_ASSERT_TRUE(request.raw_mode);
    TEST_ASSERT_TRUE(request.append_crc);
    TEST_ASSERT_EQUAL(NFC_APDU_PROTOCOL_FELICA, request.protocol);
    TEST_ASSERT_EQUAL_UINT16(2U, request.length[0]);

    uint8_t frame[11] = "123456789";
    TEST_ASSERT_EQUAL_UINT16(11U, nfc_felica_raw_append_crc(frame, 9U, sizeof(frame)));
    TEST_ASSERT_EQUAL_HEX8(0x31, frame[9]);
    TEST_ASSERT_EQUAL_HEX8(0xC3, frame[10]);
    TEST_ASSERT_TRUE(nfc_felica_raw_crc_valid(frame, sizeof(frame)));
    frame[0] ^= 1U;
    TEST_ASSERT_FALSE(nfc_felica_raw_crc_valid(frame, sizeof(frame)));
    TEST_ASSERT_FALSE(nfc_felica_raw_crc_valid(frame, 2U));
    TEST_ASSERT_FALSE(nfc_felica_raw_crc_valid(NULL, sizeof(frame)));
    TEST_ASSERT_EQUAL_UINT16(9U, nfc_felica_raw_append_crc(frame, 9U, 9U));
}

void test_raw_felica_activation_format_matches_momentum_and_bounds(void)
{
    const uint8_t idm[] = {0, 1, 2, 3, 4, 5, 6, 7};
    const uint8_t pmm[] = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17};
    char text[NFC_FELICA_RAW_ACTIVATION_MAX];
    TEST_ASSERT_TRUE(nfc_felica_raw_format_activation(text, sizeof(text), idm, pmm));
    TEST_ASSERT_EQUAL_STRING(
        "IDm: 00 01 02 03 04 05 06 07  PMm: 10 11 12 13 14 15 16 17 ", text);
    TEST_ASSERT_EQUAL_UINT(sizeof(text) - 1U, strlen(text));
    TEST_ASSERT_FALSE(nfc_felica_raw_format_activation(
        text, sizeof(text) - 1U, idm, pmm));
    TEST_ASSERT_EQUAL_CHAR('\0', text[0]);
    TEST_ASSERT_FALSE(nfc_felica_raw_format_activation(text, sizeof(text), NULL, pmm));
    TEST_ASSERT_FALSE(nfc_felica_raw_format_activation(text, sizeof(text), idm, NULL));
}

void test_mfu_read_write_parse_and_reject_bad_requests(void)
{
    TEST_ASSERT_TRUE(nfc_mfu_cli_parse("nfc mfu rdbl --block 42", &request));
    TEST_ASSERT_EQUAL(NFC_APDU_PROTOCOL_4A, request.protocol);
    TEST_ASSERT_EQUAL_UINT8(1U, request.mfu_mode);
    TEST_ASSERT_EQUAL_UINT32(42U, request.timeout);

    TEST_ASSERT_TRUE(nfc_mfu_cli_parse("nfc mfu wrbl -b 255 -d 0102aAff", &request));
    TEST_ASSERT_EQUAL_UINT8(2U, request.mfu_mode);
    TEST_ASSERT_EQUAL_UINT32(255U, request.timeout);
    TEST_ASSERT_EQUAL_UINT16(4U, request.length[0]);
    TEST_ASSERT_EQUAL_HEX8(0x01, request.payload[0][0]);
    TEST_ASSERT_EQUAL_HEX8(0xFF, request.payload[0][3]);

    TEST_ASSERT_TRUE(nfc_mfu_cli_parse("nfc mfu info", &request));
    TEST_ASSERT_EQUAL(NFC_APDU_PROTOCOL_4A, request.protocol);
    TEST_ASSERT_EQUAL_UINT8(3U, request.mfu_mode);

    const char *invalid[] = {
        NULL, "nfc mfu", "nfc mfu info -x", "nfc mfu rdbl", "nfc mfu rdbl -b",
        "nfc mfu rdbl -b 256", "nfc mfu rdbl -b -1", "nfc mfu rdbl -b 1 -d 00000000",
        "nfc mfu wrbl -b 1", "nfc mfu wrbl -d 00000000", "nfc mfu wrbl -b 1 -d 00",
        "nfc mfu wrbl -b 1 -d 0000000", "nfc mfu wrbl -b 1 -d 0000000G",
        "nfc mfu wrbl -b 1 -b 2 -d 00000000", "nfc mfu unknown -b 1",
    };
    for (size_t i = 0U; i < sizeof(invalid) / sizeof(invalid[0]); i++)
        TEST_ASSERT_FALSE_MESSAGE(nfc_mfu_cli_parse(invalid[i], &request),
                                  invalid[i] != NULL ? invalid[i] : "NULL");
    TEST_ASSERT_FALSE(nfc_mfu_cli_parse("nfc mfu rdbl -b 1", NULL));
}

void test_raw_rejects_unsupported_protocols_keep_field_and_bad_values(void)
{
    const char *invalid[] = {
        NULL, "nfc raw", "nfc raw -d 022B", "nfc raw -p 15",
        "nfc raw -p unknown -d 0300", "nfc raw -p 15 -d 0",
        "nfc raw -p 15 -d 02GG", "nfc raw -p 15 -x -d 022B",
        "nfc raw -p 14a -k -k -d 0300", "nfc raw -p 14b -k -k -d 050000",
        "nfc raw -p 15 -t -1 -d 022B",
        "nfc raw -p 15 -t 1x -d 022B", "nfc raw -p 15 -t 4294967296 -d 022B",
        "nfc raw -p 15 -d 022B -d 022C", "nfc raw -p 14a -d",
    };
    for (size_t i = 0U; i < sizeof(invalid) / sizeof(invalid[0]); i++)
        TEST_ASSERT_FALSE_MESSAGE(nfc_raw_cli_parse(invalid[i], &request),
                                  invalid[i] != NULL ? invalid[i] : "NULL");
    TEST_ASSERT_FALSE(nfc_raw_cli_parse("nfc raw -p 15 -d 022B", NULL));
}

void test_raw_nfca_activation_format_matches_momentum_and_bounds(void)
{
    const uint8_t uid[] = {0x04, 0xA1, 0xB2, 0xC3};
    char text[NFC_NFCA_RAW_ACTIVATION_MAX];
    TEST_ASSERT_TRUE(nfc_nfca_raw_format_activation(
        text, sizeof(text), uid, sizeof(uid), 0x44, 0x00, 0x08));
    TEST_ASSERT_EQUAL_STRING("UID: 04 A1 B2 C3  ATQA: 4400 SAK: 08", text);

    const uint8_t max_uid[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    TEST_ASSERT_TRUE(nfc_nfca_raw_format_activation(
        text, sizeof(text), max_uid, sizeof(max_uid), 0x44, 0x00, 0x08));
    TEST_ASSERT_EQUAL_UINT(sizeof(text) - 1U, strlen(text));
    TEST_ASSERT_FALSE(nfc_nfca_raw_format_activation(
        text, sizeof(text) - 1U, max_uid, sizeof(max_uid), 0x44, 0x00, 0x08));
    TEST_ASSERT_EQUAL_CHAR('\0', text[0]);

    char short_text[8];
    TEST_ASSERT_FALSE(nfc_nfca_raw_format_activation(
        short_text, sizeof(short_text), uid, sizeof(uid), 0x44, 0x00, 0x08));
    TEST_ASSERT_EQUAL_CHAR('\0', short_text[0]);
    TEST_ASSERT_FALSE(nfc_nfca_raw_format_activation(
        text, sizeof(text), uid, 0U, 0x44, 0x00, 0x08));
    TEST_ASSERT_FALSE(nfc_nfca_raw_format_activation(
        text, sizeof(text), uid, 11U, 0x44, 0x00, 0x08));
    TEST_ASSERT_FALSE(nfc_nfca_raw_format_activation(
        text, sizeof(text), NULL, sizeof(uid), 0x44, 0x00, 0x08));
    TEST_ASSERT_FALSE(nfc_nfca_raw_format_activation(
        NULL, sizeof(text), uid, sizeof(uid), 0x44, 0x00, 0x08));
}

void test_raw_nfcb_activation_format_and_fwt_match_momentum(void)
{
    const uint8_t uid[] = {0x10, 0x20, 0x30, 0x40};
    char text[NFC_NFCB_RAW_ACTIVATION_MAX];
    TEST_ASSERT_TRUE(nfc_nfcb_raw_format_activation(
        text, sizeof(text), uid, 0x73, 0x81, 0x49));
    TEST_ASSERT_EQUAL_STRING(
        "UID: 10 20 30 40  BitRate: 115, Protocol: 1, Max Frame Size: 8, Fo: 1, Adc: 2, Fwi: 4",
        text);
    TEST_ASSERT_EQUAL_UINT32(4096U, nfc_nfcb_raw_fwt(0x00));
    TEST_ASSERT_EQUAL_UINT32(65536U, nfc_nfcb_raw_fwt(0x40));
    TEST_ASSERT_EQUAL_UINT32(67108864UL, nfc_nfcb_raw_fwt(0xE0));
    TEST_ASSERT_EQUAL_UINT32(NFC_NFCB_RAW_FDT_POLL_FC, nfc_nfcb_raw_fwt(0xF0));

    const uint8_t max_uid[] = {0xFF, 0xFF, 0xFF, 0xFF};
    TEST_ASSERT_TRUE(nfc_nfcb_raw_format_activation(
        text, sizeof(text), max_uid, 0xFF, 0xFF, 0xFF));
    TEST_ASSERT_EQUAL_UINT(sizeof(text) - 1U, strlen(text));
    TEST_ASSERT_FALSE(nfc_nfcb_raw_format_activation(
        text, sizeof(text) - 1U, max_uid, 0xFF, 0xFF, 0xFF));
    TEST_ASSERT_EQUAL_CHAR('\0', text[0]);
    TEST_ASSERT_FALSE(nfc_nfcb_raw_format_activation(
        NULL, sizeof(text), uid, 0x73, 0x81, 0x49));
}

void test_raw_nfcv_crc_known_answer_and_capacity(void)
{
    uint8_t frame[4] = {0x02, 0x2B, 0, 0};
    TEST_ASSERT_EQUAL_UINT16(4U, nfc_nfcv_raw_append_crc(frame, 2U, sizeof(frame)));
    TEST_ASSERT_EQUAL_UINT8(0x26, frame[2]);
    TEST_ASSERT_EQUAL_UINT8(0xA3, frame[3]);
    TEST_ASSERT_EQUAL_UINT16(3U, nfc_nfcv_raw_append_crc(frame, 3U, sizeof(frame)));
    TEST_ASSERT_EQUAL_UINT16(2U, nfc_nfcv_raw_append_crc(NULL, 2U, sizeof(frame)));

    uint8_t nfca[4] = {0x03, 0x00, 0, 0};
    TEST_ASSERT_EQUAL_UINT16(4U, nfc_nfca_raw_append_crc(nfca, 2U, sizeof(nfca)));
    TEST_ASSERT_EQUAL_UINT8(0xC8, nfca[2]);
    TEST_ASSERT_EQUAL_UINT8(0x34, nfca[3]);
}

void test_emulate_file_options_match_momentum(void)
{
    const char *commands[] = {
        "nfc emulate 0:/NFC/a.nfc",
        "nfc emulate -f 0:/NFC/a.nfc",
        "nfc emulate --file 0:/NFC/a.nfc",
    };
    char path[16];

    for (size_t i = 0U; i < sizeof(commands) / sizeof(commands[0]); i++) {
        memset(path, 0xA5, sizeof(path));
        TEST_ASSERT_TRUE(nfc_emulate_cli_parse(commands[i], path, sizeof(path)));
        TEST_ASSERT_EQUAL_STRING("0:/NFC/a.nfc", path);
    }

    const char *invalid[] = {
        NULL, "nfc emulate", "nfc emulate -f", "nfc emulate --file",
        "nfc emulate -x 0:/NFC/a.nfc", "nfc emulate 0:/NFC/a.nfc extra",
        "nfc emulate -f 0:/NFC/a.nfc -f 0:/NFC/b.nfc",
    };
    for (size_t i = 0U; i < sizeof(invalid) / sizeof(invalid[0]); i++)
        TEST_ASSERT_FALSE(nfc_emulate_cli_parse(invalid[i], path, sizeof(path)));
    TEST_ASSERT_FALSE(nfc_emulate_cli_parse(commands[0], NULL, sizeof(path)));
    TEST_ASSERT_FALSE(nfc_emulate_cli_parse(commands[0], path, 4U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_single_apdu_with_autodetect);
    RUN_TEST(test_parse_protocol_long_options_and_multiple_apdus);
    RUN_TEST(test_parse_protocol_4b_and_extra_spaces);
    RUN_TEST(test_parse_iso15693_protocol);
    RUN_TEST(test_parse_rejects_invalid_commands_and_hex);
    RUN_TEST(test_parse_rejects_oversized_payload);
    RUN_TEST(test_parse_accepts_maximum_payload_and_count);
    RUN_TEST(test_raw_nfcv_parses_crc_select_timeout_and_data);
    RUN_TEST(test_raw_nfca_accepts_both_protocol_names);
    RUN_TEST(test_raw_nfcb_accepts_both_protocol_names);
    RUN_TEST(test_raw_felica_parses_protocol_and_crc_known_answer);
    RUN_TEST(test_raw_felica_activation_format_matches_momentum_and_bounds);
    RUN_TEST(test_mfu_read_write_parse_and_reject_bad_requests);
    RUN_TEST(test_raw_rejects_unsupported_protocols_keep_field_and_bad_values);
    RUN_TEST(test_raw_nfca_activation_format_matches_momentum_and_bounds);
    RUN_TEST(test_raw_nfcb_activation_format_and_fwt_match_momentum);
    RUN_TEST(test_raw_nfcv_crc_known_answer_and_capacity);
    RUN_TEST(test_emulate_file_options_match_momentum);
    return UNITY_END();
}
