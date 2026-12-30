/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_cli_parse.h"

void setUp(void) {}
void tearDown(void) {}

void test_defaults_match_momentum(void)
{
    SubGhzCliTxArgs args = {0};
    TEST_ASSERT_TRUE(subghz_cli_parse_tx("subghz tx", &args));
    TEST_ASSERT_EQUAL_HEX32(0x74BADE, args.key);
    TEST_ASSERT_EQUAL_UINT32(433920000, args.frequency);
    TEST_ASSERT_EQUAL_UINT32(403, args.te);
    TEST_ASSERT_EQUAL_UINT32(10, args.repeat);
}

void test_explicit_internal_device_and_zero_key(void)
{
    SubGhzCliTxArgs args = {0};
    TEST_ASSERT_TRUE(subghz_cli_parse_tx(
        "subghz tx 0 300000000 1 1 0", &args));
    TEST_ASSERT_EQUAL_UINT32(0, args.key);
    TEST_ASSERT_EQUAL_UINT32(300000000, args.frequency);
    TEST_ASSERT_EQUAL_UINT32(1, args.te);
    TEST_ASSERT_EQUAL_UINT32(1, args.repeat);
}

void test_omitted_device_and_hex_prefix(void)
{
    SubGhzCliTxArgs args = {0};
    TEST_ASSERT_TRUE(subghz_cli_parse_tx(
        "subghz tx 0xABCDEF 932000000 21845 255", &args));
    TEST_ASSERT_EQUAL_HEX32(0xABCDEF, args.key);
    TEST_ASSERT_EQUAL_UINT32(932000000, args.frequency);
    TEST_ASSERT_EQUAL_UINT32(21845, args.te);
    TEST_ASSERT_EQUAL_UINT32(255, args.repeat);
}

void test_rejects_missing_extra_and_external_device(void)
{
    SubGhzCliTxArgs args = {0};
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 433920000", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 433920000 403 2 extra", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 433920000 403 2 1", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 433920000 403 2 0 trailing", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 433920000 403 2 0 ", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("mtest 40 1 2 3 0", &args));
}

void test_rejects_out_of_range_values(void)
{
    SubGhzCliTxArgs args = {0};
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1000000 433920000 403 2", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 10000000000000000 433920000 403 2", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 299999999 403 2", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 932000001 403 2", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 433920000 0 2", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 433920000 21846 2", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 433920000 403 0", &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx 1 433920000 403 256", &args));
}

void test_null_and_failure_leave_output_unchanged(void)
{
    SubGhzCliTxArgs args = {1, 2, 3, 4};
    TEST_ASSERT_FALSE(subghz_cli_parse_tx(NULL, &args));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx", NULL));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx("subghz tx nope 433920000 403 2", &args));
    TEST_ASSERT_EQUAL_UINT32(1, args.key);
    TEST_ASSERT_EQUAL_UINT32(2, args.frequency);
    TEST_ASSERT_EQUAL_UINT32(3, args.te);
    TEST_ASSERT_EQUAL_UINT32(4, args.repeat);
}

void test_rx_defaults_and_explicit_internal_device(void)
{
    uint32_t frequency = 0;
    TEST_ASSERT_TRUE(subghz_cli_parse_rx("subghz rx", &frequency));
    TEST_ASSERT_EQUAL_UINT32(433920000, frequency);
    TEST_ASSERT_TRUE(subghz_cli_parse_rx("subghz rx 300000000 0", &frequency));
    TEST_ASSERT_EQUAL_UINT32(300000000, frequency);
    TEST_ASSERT_TRUE(subghz_cli_parse_rx("subghz rx 932000000", &frequency));
    TEST_ASSERT_EQUAL_UINT32(932000000, frequency);
}

void test_rx_rejects_invalid_input_without_changing_output(void)
{
    uint32_t frequency = 123;
    TEST_ASSERT_FALSE(subghz_cli_parse_rx(NULL, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx("subghz rx", NULL));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx("subghz rx nope", &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx("subghz rx 299999999", &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx("subghz rx 932000001", &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx("subghz rx 433920000 1", &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx("subghz rx 433920000 0 extra", &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx("subghz rx_raw", &frequency));
    TEST_ASSERT_EQUAL_UINT32(123, frequency);
}

void test_rx_raw_defaults_bounds_and_rejections(void)
{
    uint32_t frequency = 123;
    TEST_ASSERT_TRUE(subghz_cli_parse_rx_raw("subghz rx_raw", &frequency));
    TEST_ASSERT_EQUAL_UINT32(433920000, frequency);
    TEST_ASSERT_TRUE(subghz_cli_parse_rx_raw("subghz rx_raw 300000000", &frequency));
    TEST_ASSERT_EQUAL_UINT32(300000000, frequency);
    TEST_ASSERT_TRUE(subghz_cli_parse_rx_raw("subghz rx_raw 932000000", &frequency));
    TEST_ASSERT_EQUAL_UINT32(932000000, frequency);
    TEST_ASSERT_FALSE(subghz_cli_parse_rx_raw(NULL, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx_raw("subghz rx_raw", NULL));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx_raw("subghz rx_raw nope", &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx_raw("subghz rx_raw 299999999", &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx_raw("subghz rx_raw 932000001", &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx_raw("subghz rx_raw 433920000 0", &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_rx_raw("subghz rx", &frequency));
    TEST_ASSERT_EQUAL_UINT32(932000000, frequency);
}

void test_carrier_defaults_and_explicit_frequencies(void)
{
    uint32_t frequency = 0;
    TEST_ASSERT_TRUE(subghz_cli_parse_carrier("subghz tx_carrier", true, &frequency));
    TEST_ASSERT_EQUAL_UINT32(433920000, frequency);
    TEST_ASSERT_TRUE(subghz_cli_parse_carrier("subghz rx_carrier", false, &frequency));
    TEST_ASSERT_EQUAL_UINT32(433920000, frequency);
    TEST_ASSERT_TRUE(subghz_cli_parse_carrier("subghz tx_carrier 300000000", true, &frequency));
    TEST_ASSERT_EQUAL_UINT32(300000000, frequency);
    TEST_ASSERT_TRUE(subghz_cli_parse_carrier("subghz rx_carrier 932000000", false, &frequency));
    TEST_ASSERT_EQUAL_UINT32(932000000, frequency);
}

void test_carrier_rejects_invalid_input_without_changing_output(void)
{
    uint32_t frequency = 123;
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier(NULL, true, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz tx_carrier", true, NULL));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz tx_carrier nope", true, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz tx_carrier 299999999", true, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz rx_carrier 932000001", false, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz tx_carrier 433920000 junk", true, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz rx_carrier 433920000 0", false, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz tx", true, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz rx", false, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz tx_carrier_extra", true, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz rx_carrier", true, &frequency));
    TEST_ASSERT_FALSE(subghz_cli_parse_carrier("subghz tx_carrier", false, &frequency));
    TEST_ASSERT_EQUAL_UINT32(123, frequency);
}

void test_decode_raw_path_default_and_explicit(void)
{
    char path[64];
    TEST_ASSERT_TRUE(subghz_cli_parse_decode_raw("subghz decode_raw", path, sizeof(path)));
    TEST_ASSERT_EQUAL_STRING("0:/SUBGHZ/test.sub", path);
    TEST_ASSERT_TRUE(subghz_cli_parse_decode_raw(
        "subghz decode_raw 0:/tmp/capture.sub", path, sizeof(path)));
    TEST_ASSERT_EQUAL_STRING("0:/tmp/capture.sub", path);
}

void test_tx_from_file_defaults_and_explicit_arguments(void)
{
    char path[64];
    uint32_t repeat = 0;
    TEST_ASSERT_TRUE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file", path, sizeof(path), &repeat));
    TEST_ASSERT_EQUAL_STRING("0:/SUBGHZ/test.sub", path);
    TEST_ASSERT_EQUAL_UINT32(10, repeat);
    TEST_ASSERT_TRUE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file 0:/tmp/key.sub 1 0", path, sizeof(path), &repeat));
    TEST_ASSERT_EQUAL_STRING("0:/tmp/key.sub", path);
    TEST_ASSERT_EQUAL_UINT32(1, repeat);
    TEST_ASSERT_TRUE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file 0:/tmp/key.sub 255", path, sizeof(path), &repeat));
    TEST_ASSERT_EQUAL_UINT32(255, repeat);
}

void test_tx_from_file_rejects_invalid_input(void)
{
    char path[64] = "keep";
    uint32_t repeat = 7;
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(NULL, path, sizeof(path), &repeat));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file", path, sizeof(path), NULL));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file key.sub 0", path, sizeof(path), &repeat));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file key.sub 256", path, sizeof(path), &repeat));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file key.sub 1 1", path, sizeof(path), &repeat));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file key.sub 1 extra", path, sizeof(path), &repeat));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file key.sub nope", path, sizeof(path), &repeat));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file key.sub 1 nope", path, sizeof(path), &repeat));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file key.sub 1 0 trailing", path, sizeof(path), &repeat));
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file key.sub 1 0 ", path, sizeof(path), &repeat));
    TEST_ASSERT_EQUAL_UINT32(7, repeat);
    TEST_ASSERT_FALSE(subghz_cli_parse_tx_from_file(
        "subghz tx_from_file 0:/long.sub", path, 8, &repeat));
}

void test_decode_raw_path_rejects_invalid_input(void)
{
    char path[8] = "keep";
    TEST_ASSERT_FALSE(subghz_cli_parse_decode_raw(NULL, path, sizeof(path)));
    TEST_ASSERT_FALSE(subghz_cli_parse_decode_raw("subghz decode_raw", NULL, 8));
    TEST_ASSERT_FALSE(subghz_cli_parse_decode_raw("subghz decode_raw", path, 0));
    TEST_ASSERT_FALSE(subghz_cli_parse_decode_raw("subghz decode", path, sizeof(path)));
    TEST_ASSERT_FALSE(subghz_cli_parse_decode_raw(
        "subghz decode_raw one.sub two.sub", path, sizeof(path)));
    TEST_ASSERT_EQUAL_STRING("keep", path);
    TEST_ASSERT_FALSE(subghz_cli_parse_decode_raw(
        "subghz decode_raw 0:/long.sub", path, sizeof(path)));
}

void test_chat_defaults_device_and_optional_message(void)
{
    uint32_t frequency = 0;
    const char *message = NULL;
    TEST_ASSERT_TRUE(subghz_cli_parse_chat("subghz chat", &frequency, &message));
    TEST_ASSERT_EQUAL_UINT32(433920000, frequency);
    TEST_ASSERT_EQUAL_STRING("", message);
    TEST_ASSERT_TRUE(subghz_cli_parse_chat("subghz chat 433920000 0 Synthetic", &frequency, &message));
    TEST_ASSERT_EQUAL_STRING("Synthetic", message);
    TEST_ASSERT_FALSE(subghz_cli_parse_chat("subghz chat 299999999", &frequency, &message));
    TEST_ASSERT_FALSE(subghz_cli_parse_chat("subghz chat 433920000 1", &frequency, &message));
    TEST_ASSERT_FALSE(subghz_cli_parse_chat("subghz chat nope", &frequency, &message));
}

void test_encrypt_commands_parse_paths_and_iv(void)
{
    char source[64];
    char destination[64];
    uint8_t iv[16];
    TEST_ASSERT_TRUE(subghz_cli_parse_encrypt(
        "subghz encrypt_keeloq 0:/plain.keys 0:/encrypted.keys 000102030405060708090A0B0C0D0E0F",
        source, sizeof(source), destination, sizeof(destination), iv));
    TEST_ASSERT_EQUAL_STRING("0:/plain.keys", source);
    TEST_ASSERT_EQUAL_STRING("0:/encrypted.keys", destination);
    for (uint8_t i = 0; i < 16; i++) TEST_ASSERT_EQUAL_UINT8(i, iv[i]);

    TEST_ASSERT_TRUE(subghz_cli_parse_encrypt(
        "subghz encrypt_raw plain.raw encrypted.raw FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF",
        source, sizeof(source), destination, sizeof(destination), iv));
    TEST_ASSERT_EQUAL_STRING("plain.raw", source);
    TEST_ASSERT_EQUAL_STRING("encrypted.raw", destination);
    TEST_ASSERT_EQUAL_HEX8(0xFF, iv[15]);
}

void test_encrypt_commands_reject_invalid_input(void)
{
    char source[64];
    char destination[64];
    uint8_t iv[16];
    TEST_ASSERT_FALSE(subghz_cli_parse_encrypt(
        "subghz encrypt_keeloq plain encrypted 00", source, sizeof(source),
        destination, sizeof(destination), iv));
    TEST_ASSERT_FALSE(subghz_cli_parse_encrypt(
        "subghz encrypt_raw plain encrypted 000102030405060708090A0B0C0D0E0G",
        source, sizeof(source), destination, sizeof(destination), iv));
    TEST_ASSERT_FALSE(subghz_cli_parse_encrypt(
        "subghz encrypt_raw plain encrypted 000102030405060708090A0B0C0D0E0F extra",
        source, sizeof(source), destination, sizeof(destination), iv));
    TEST_ASSERT_FALSE(subghz_cli_parse_encrypt(
        "subghz encrypt_raw plain", source, sizeof(source),
        destination, sizeof(destination), iv));
    TEST_ASSERT_FALSE(subghz_cli_parse_encrypt(
        "subghz encrypt_other plain encrypted 000102030405060708090A0B0C0D0E0F",
        source, sizeof(source), destination, sizeof(destination), iv));
    TEST_ASSERT_FALSE(subghz_cli_parse_encrypt(
        NULL, source, sizeof(source), destination, sizeof(destination), iv));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_defaults_match_momentum);
    RUN_TEST(test_explicit_internal_device_and_zero_key);
    RUN_TEST(test_omitted_device_and_hex_prefix);
    RUN_TEST(test_rejects_missing_extra_and_external_device);
    RUN_TEST(test_rejects_out_of_range_values);
    RUN_TEST(test_null_and_failure_leave_output_unchanged);
    RUN_TEST(test_rx_defaults_and_explicit_internal_device);
    RUN_TEST(test_rx_rejects_invalid_input_without_changing_output);
    RUN_TEST(test_rx_raw_defaults_bounds_and_rejections);
    RUN_TEST(test_carrier_defaults_and_explicit_frequencies);
    RUN_TEST(test_carrier_rejects_invalid_input_without_changing_output);
    RUN_TEST(test_tx_from_file_defaults_and_explicit_arguments);
    RUN_TEST(test_tx_from_file_rejects_invalid_input);
    RUN_TEST(test_decode_raw_path_default_and_explicit);
    RUN_TEST(test_decode_raw_path_rejects_invalid_input);
    RUN_TEST(test_chat_defaults_device_and_optional_message);
    RUN_TEST(test_encrypt_commands_parse_paths_and_iv);
    RUN_TEST(test_encrypt_commands_reject_invalid_input);
    return UNITY_END();
}
