/* See COPYING.txt for license details. */

#include "unity.h"
#include "rfid_cli_parse.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_rfid_read_modes_match_momentum_aliases(void)
{
    lfrfid_read_mode_t mode = LFRFID_READ_MODE_ASK_125_ONLY;
    TEST_ASSERT_TRUE(rfid_cli_parse_read("rfid read", &mode));
    TEST_ASSERT_EQUAL(LFRFID_READ_MODE_AUTO, mode);
    TEST_ASSERT_TRUE(rfid_cli_parse_read("rfid read normal", &mode));
    TEST_ASSERT_EQUAL(LFRFID_READ_MODE_ASK_ONLY, mode);
    TEST_ASSERT_TRUE(rfid_cli_parse_read("rfid read ask", &mode));
    TEST_ASSERT_EQUAL(LFRFID_READ_MODE_ASK_ONLY, mode);
    TEST_ASSERT_TRUE(rfid_cli_parse_read("rfid read indala", &mode));
    TEST_ASSERT_EQUAL(LFRFID_READ_MODE_PSK_ONLY, mode);
    TEST_ASSERT_TRUE(rfid_cli_parse_read("rfid read psk", &mode));
    TEST_ASSERT_EQUAL(LFRFID_READ_MODE_PSK_ONLY, mode);
}

void test_rfid_read_rejects_unknown_and_trailing_arguments(void)
{
    lfrfid_read_mode_t mode;
    TEST_ASSERT_FALSE(rfid_cli_parse_read("rfid", &mode));
    TEST_ASSERT_FALSE(rfid_cli_parse_read("rfid read auto", &mode));
    TEST_ASSERT_FALSE(rfid_cli_parse_read("rfid read ask extra", &mode));
    TEST_ASSERT_FALSE(rfid_cli_parse_read(NULL, &mode));
    TEST_ASSERT_FALSE(rfid_cli_parse_read("rfid read", NULL));
}

void test_rfid_typed_key_parser_is_bounded(void)
{
    char protocol[RFID_CLI_PROTOCOL_MAX];
    uint8_t data[RFID_CLI_DATA_MAX];
    uint8_t data_len = 0;
    const uint8_t expected[] = {0x01, 0x23, 0xAB, 0xCD, 0xEF};
    TEST_ASSERT_TRUE(rfid_cli_parse_key_args("EM4100 0123ABcdEF", protocol,
        sizeof(protocol), data, sizeof(data), &data_len));
    TEST_ASSERT_EQUAL_STRING("EM4100", protocol);
    TEST_ASSERT_EQUAL_UINT8(sizeof(expected), data_len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, data, sizeof(expected));

    TEST_ASSERT_FALSE(rfid_cli_parse_key_args("EM4100 123", protocol,
        sizeof(protocol), data, sizeof(data), &data_len));
    TEST_ASSERT_FALSE(rfid_cli_parse_key_args("EM4100", protocol,
        sizeof(protocol), data, sizeof(data), &data_len));
    TEST_ASSERT_FALSE(rfid_cli_parse_key_args("EM4100 00 extra", protocol,
        sizeof(protocol), data, sizeof(data), &data_len));
    TEST_ASSERT_FALSE(rfid_cli_parse_key_args("EM4100 0000", protocol,
        sizeof(protocol), data, 1, &data_len));
    TEST_ASSERT_FALSE(rfid_cli_parse_key_args("", protocol,
        sizeof(protocol), data, sizeof(data), &data_len));
}

void test_rfid_raw_path_requires_exactly_one_bounded_token(void)
{
    char path[RFID_CLI_PATH_MAX];
    TEST_ASSERT_TRUE(rfid_cli_parse_path_args("0:/RFID/synthetic.ask.rfid",
        path, sizeof(path)));
    TEST_ASSERT_EQUAL_STRING("0:/RFID/synthetic.ask.rfid", path);
    TEST_ASSERT_FALSE(rfid_cli_parse_path_args("", path, sizeof(path)));
    TEST_ASSERT_FALSE(rfid_cli_parse_path_args("one two", path, sizeof(path)));
    TEST_ASSERT_FALSE(rfid_cli_parse_path_args("0:/RFID/synthetic.ask.rfid", path, 8));
}

void test_rfid_raw_read_requires_mode_and_path(void)
{
    bool psk = false;
    char path[RFID_CLI_PATH_MAX];
    TEST_ASSERT_TRUE(rfid_cli_parse_raw_read_args("ask 0:/RFID/synthetic.rfid",
        &psk, path, sizeof(path)));
    TEST_ASSERT_FALSE(psk);
    TEST_ASSERT_EQUAL_STRING("0:/RFID/synthetic.rfid", path);
    TEST_ASSERT_TRUE(rfid_cli_parse_raw_read_args("normal 0:/RFID/synthetic.rfid",
        &psk, path, sizeof(path)));
    TEST_ASSERT_FALSE(psk);
    TEST_ASSERT_TRUE(rfid_cli_parse_raw_read_args("indala 0:/RFID/synthetic.rfid",
        &psk, path, sizeof(path)));
    TEST_ASSERT_TRUE(psk);
    TEST_ASSERT_TRUE(rfid_cli_parse_raw_read_args("psk 0:/RFID/synthetic.rfid",
        &psk, path, sizeof(path)));
    TEST_ASSERT_TRUE(psk);
    TEST_ASSERT_FALSE(rfid_cli_parse_raw_read_args("auto 0:/RFID/synthetic.rfid",
        &psk, path, sizeof(path)));
    TEST_ASSERT_FALSE(rfid_cli_parse_raw_read_args("ask", &psk, path, sizeof(path)));
    TEST_ASSERT_FALSE(rfid_cli_parse_raw_read_args("ask one two", &psk, path, sizeof(path)));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_rfid_read_modes_match_momentum_aliases);
    RUN_TEST(test_rfid_read_rejects_unknown_and_trailing_arguments);
    RUN_TEST(test_rfid_typed_key_parser_is_bounded);
    RUN_TEST(test_rfid_raw_path_requires_exactly_one_bounded_token);
    RUN_TEST(test_rfid_raw_read_requires_mode_and_path);
    return UNITY_END();
}
