/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_desfire.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_desfire_version_maps_standard_28_byte_layout(void)
{
    uint8_t data[NFC_DESFIRE_VERSION_SIZE];
    for (size_t i = 0; i < sizeof(data); i++) data[i] = (uint8_t)i;
    nfc_desfire_version_info_t version;
    TEST_ASSERT_TRUE(nfc_desfire_version_parse(data, sizeof(data), &version));
    TEST_ASSERT_EQUAL_HEX8(3, version.hw_major);
    TEST_ASSERT_EQUAL_HEX8(4, version.hw_minor);
    TEST_ASSERT_EQUAL_HEX8(5, version.hw_storage);
    TEST_ASSERT_EQUAL_HEX8(10, version.sw_major);
    TEST_ASSERT_EQUAL_HEX8(11, version.sw_minor);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(data + 14, version.uid, 7);
    TEST_ASSERT_EQUAL_HEX8(26, version.prod_week);
    TEST_ASSERT_EQUAL_HEX8(27, version.prod_year);
    TEST_ASSERT_FALSE(nfc_desfire_version_parse(data, sizeof(data) - 1, &version));
    TEST_ASSERT_FALSE(nfc_desfire_version_parse(NULL, sizeof(data), &version));
}

void test_desfire_type_names_match_momentum_version_rules(void)
{
    struct {
        uint8_t major;
        uint8_t minor;
        uint8_t storage;
        const char *name;
    } cases[] = {
        {0x01, 0, 0x18, "EV1"},
        {0x12, 0, 0x1A, "EV2"},
        {0x22, 0, 0x1E, "EV2 XL"},
        {0x33, 0, 0x1C, "EV3"},
        {0x00, 0x02, 0xFF, "MF3ICD40"},
        {0x00, 0x02, 0x18, "Unknown"},
        {0x7F, 0, 0x18, "Unknown"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        nfc_desfire_version_info_t version = {
            .hw_major = cases[i].major,
            .hw_minor = cases[i].minor,
            .hw_storage = cases[i].storage,
        };
        TEST_ASSERT_EQUAL_STRING(cases[i].name, nfc_desfire_type_name(&version));
    }
    TEST_ASSERT_EQUAL_STRING("Unknown", nfc_desfire_type_name(NULL));
}

void test_desfire_application_ids_are_bounded_three_byte_records(void)
{
    const uint8_t data[] = {
        0x01, 0x02, 0x03,
        0xAA, 0xBB, 0xCC,
    };
    uint8_t ids[NFC_DESFIRE_APP_MAX][NFC_DESFIRE_APP_ID_SIZE];
    size_t count = 0;
    TEST_ASSERT_TRUE(nfc_desfire_app_ids_parse(data, sizeof(data), ids, &count));
    TEST_ASSERT_EQUAL_size_t(2, count);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(data, ids[0], 3);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(data + 3, ids[1], 3);
    TEST_ASSERT_TRUE(nfc_desfire_app_ids_parse(NULL, 0, ids, &count));
    TEST_ASSERT_EQUAL_size_t(0, count);
    TEST_ASSERT_FALSE(nfc_desfire_app_ids_parse(data, 4, ids, &count));
}

void test_desfire_application_ids_reject_overflow_and_null_outputs(void)
{
    uint8_t data[(NFC_DESFIRE_APP_MAX + 1U) * NFC_DESFIRE_APP_ID_SIZE] = {0};
    uint8_t ids[NFC_DESFIRE_APP_MAX][NFC_DESFIRE_APP_ID_SIZE];
    size_t count = 0;
    TEST_ASSERT_FALSE(nfc_desfire_app_ids_parse(data, sizeof(data), ids, &count));
    TEST_ASSERT_FALSE(nfc_desfire_app_ids_parse(data, 3, ids, NULL));
    TEST_ASSERT_FALSE(nfc_desfire_app_ids_parse(NULL, 3, ids, &count));
}

void test_desfire_file_ids_are_bounded(void)
{
    const uint8_t data[] = {0x00, 0x01, 0x7F, 0xFF};
    uint8_t ids[NFC_DESFIRE_FILE_MAX];
    size_t count = 0;
    TEST_ASSERT_TRUE(nfc_desfire_file_ids_parse(data, sizeof(data), ids, &count));
    TEST_ASSERT_EQUAL_size_t(4, count);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(data, ids, sizeof(data));
    TEST_ASSERT_TRUE(nfc_desfire_file_ids_parse(NULL, 0, ids, &count));
    TEST_ASSERT_EQUAL_size_t(0, count);
    TEST_ASSERT_FALSE(nfc_desfire_file_ids_parse(data, sizeof(data), ids, NULL));
    TEST_ASSERT_FALSE(nfc_desfire_file_ids_parse(NULL, 1, ids, &count));

    uint8_t overflow[NFC_DESFIRE_FILE_MAX + 1U] = {0};
    TEST_ASSERT_FALSE(nfc_desfire_file_ids_parse(overflow, sizeof(overflow), ids, &count));
}

void test_desfire_standard_and_backup_file_settings_parse(void)
{
    const uint8_t standard[] = {0x00, 0x03, 0x34, 0x12, 0x56, 0x34, 0x12};
    nfc_desfire_file_settings_info_t settings;
    TEST_ASSERT_TRUE(nfc_desfire_file_settings_parse(standard, sizeof(standard), &settings));
    TEST_ASSERT_EQUAL_HEX8(0, settings.type);
    TEST_ASSERT_EQUAL_HEX8(3, settings.comm);
    TEST_ASSERT_EQUAL_HEX16(0x1234, settings.access_rights);
    TEST_ASSERT_EQUAL_UINT32(0x123456, settings.size);

    const uint8_t backup[] = {0x01, 0x00, 0xEE, 0xE0, 0x00, 0x02, 0x00};
    TEST_ASSERT_TRUE(nfc_desfire_file_settings_parse(backup, sizeof(backup), &settings));
    TEST_ASSERT_EQUAL_HEX8(1, settings.type);
    TEST_ASSERT_EQUAL_UINT32(512, settings.size);
}

void test_desfire_value_file_settings_parse(void)
{
    const uint8_t value[] = {
        0x02, 0x01, 0xF0, 0x00,
        0x00, 0x00, 0x00, 0x80,
        0xFF, 0xFF, 0xFF, 0x7F,
        0x00, 0x00, 0x00, 0x00,
        0x00,
    };
    nfc_desfire_file_settings_info_t settings;
    TEST_ASSERT_TRUE(nfc_desfire_file_settings_parse(value, sizeof(value), &settings));
    TEST_ASSERT_EQUAL_HEX8(2, settings.type);
    TEST_ASSERT_EQUAL_HEX8(1, settings.comm);
    TEST_ASSERT_EQUAL_HEX16(0x00F0, settings.access_rights);
    TEST_ASSERT_EQUAL_UINT32(0x7FFFFFFF, settings.size);
}

void test_desfire_record_file_settings_parse(void)
{
    const uint8_t linear[] = {
        0x03, 0x00, 0xE0, 0x00,
        0x20, 0x00, 0x00,
        0x10, 0x00, 0x00,
        0x00, 0x00, 0x00,
    };
    nfc_desfire_file_settings_info_t settings;
    TEST_ASSERT_TRUE(nfc_desfire_file_settings_parse(linear, sizeof(linear), &settings));
    TEST_ASSERT_EQUAL_HEX8(3, settings.type);
    TEST_ASSERT_EQUAL_UINT32(32, settings.size);

    const uint8_t cyclic[] = {
        0x04, 0x03, 0xFF, 0xFF,
        0x40, 0x00, 0x00,
        0x08, 0x00, 0x00,
        0x00, 0x00, 0x00,
    };
    TEST_ASSERT_TRUE(nfc_desfire_file_settings_parse(cyclic, sizeof(cyclic), &settings));
    TEST_ASSERT_EQUAL_HEX8(4, settings.type);
    TEST_ASSERT_EQUAL_UINT32(64, settings.size);
}

void test_desfire_additional_access_rights_are_bounded_and_searchable(void)
{
    const uint8_t data[] = {
        0x00, 0x80, 0x00, 0x00, 0x10, 0x00, 0x00,
        0x01, 0x00, 0xE0,
    };
    nfc_desfire_file_settings_info_t settings;
    TEST_ASSERT_TRUE(nfc_desfire_file_settings_parse(data, sizeof(data), &settings));
    TEST_ASSERT_EQUAL_UINT8(2, settings.access_rights_count);
    TEST_ASSERT_EQUAL_HEX16(0xE000, settings.additional_access_rights[0]);
    TEST_ASSERT_TRUE(nfc_desfire_file_data_readable(&settings, false));
    settings.additional_access_rights[0] = 0;
    TEST_ASSERT_FALSE(nfc_desfire_file_data_readable(&settings, false));
    TEST_ASSERT_TRUE(nfc_desfire_file_data_readable(&settings, true));

    uint8_t malformed[44] = {0x00, 0x80, 0x00, 0x00, 0x10, 0x00, 0x00, 0x01};
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(malformed, 9, &settings));
    malformed[7] = NFC_DESFIRE_ACCESS_RIGHTS_MAX;
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(malformed, sizeof(malformed), &settings));
}

void test_desfire_transaction_mac_settings_lengths(void)
{
    nfc_desfire_file_settings_info_t settings;
    const uint8_t basic[] = {0x05, 0x00, 0xE0, 0x00, 0x01, 0x02};
    TEST_ASSERT_TRUE(nfc_desfire_file_settings_parse(basic, sizeof(basic), &settings));
    TEST_ASSERT_EQUAL_HEX8(5, settings.type);
    TEST_ASSERT_EQUAL_UINT8(1, settings.access_rights_count);
    TEST_ASSERT_FALSE(nfc_desfire_file_data_readable(&settings, false));

    const uint8_t aes_counter[] = {
        0x05, 0x20, 0xE0, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00, 0x01,
    };
    TEST_ASSERT_TRUE(nfc_desfire_file_settings_parse(
        aes_counter, sizeof(aes_counter), &settings));
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(
        aes_counter, sizeof(aes_counter) - 1, &settings));

    uint8_t short_counter[8] = {0x05, 0x20, 0xE0, 0x00, 0x00, 0x03};
    TEST_ASSERT_TRUE(nfc_desfire_file_settings_parse(
        short_counter, sizeof(short_counter), &settings));
    short_counter[4] = 0x02;
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(
        short_counter, sizeof(short_counter), &settings));
}

void test_desfire_file_settings_reject_malformed_or_unsupported_data(void)
{
    nfc_desfire_file_settings_info_t settings;
    const uint8_t standard[] = {0x00, 0x00, 0x00, 0xE0, 0x10, 0x00, 0x00};
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(NULL, sizeof(standard), &settings));
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(standard, sizeof(standard), NULL));
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(standard, sizeof(standard) - 1, &settings));
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(standard, sizeof(standard) + 1, &settings));

    for (size_t length = 0; length <= 20; length++) {
        const uint8_t value[20] = {0x02};
        if (length != 17)
            TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(value, length, &settings));
        const uint8_t record[20] = {0x03};
        if (length != 13)
            TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(record, length, &settings));
    }

    const uint8_t transaction[16] = {0x05};
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(transaction, sizeof(transaction), &settings));
    const uint8_t unknown[7] = {0x7F};
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(unknown, sizeof(unknown), &settings));
    uint8_t additional_rights[7];
    memcpy(additional_rights, standard, sizeof(standard));
    additional_rights[1] = 0x80;
    TEST_ASSERT_FALSE(nfc_desfire_file_settings_parse(
        additional_rights, sizeof(additional_rights), &settings));
}

void test_desfire_free_memory_and_key_settings_parse(void)
{
    uint32_t bytes_free = 0;
    const uint8_t free_data[] = {0x56, 0x34, 0x12};
    TEST_ASSERT_TRUE(nfc_desfire_free_memory_parse(free_data, sizeof(free_data), &bytes_free));
    TEST_ASSERT_EQUAL_UINT32(0x123456, bytes_free);
    TEST_ASSERT_FALSE(nfc_desfire_free_memory_parse(free_data, 2, &bytes_free));

    uint8_t flags = 0, max_keys = 0, key_type = 0;
    const uint8_t settings[] = {0x0F, 0x8E};
    TEST_ASSERT_TRUE(nfc_desfire_key_settings_parse(
        settings, sizeof(settings), &flags, &max_keys, &key_type));
    TEST_ASSERT_EQUAL_HEX8(0x0F, flags);
    TEST_ASSERT_EQUAL_HEX8(0x0E, max_keys);
    TEST_ASSERT_EQUAL_HEX8(0x08, key_type);
    TEST_ASSERT_FALSE(nfc_desfire_key_settings_parse(
        settings, 1, &flags, &max_keys, &key_type));
}

void test_desfire_plaintext_free_access_is_required_for_file_data(void)
{
    nfc_desfire_file_settings_info_t settings = {
        .type = 0, .comm = 0, .access_rights = 0xE000,
    };
    TEST_ASSERT_TRUE(nfc_desfire_file_data_readable(&settings, false));
    settings.access_rights = 0x00E0;
    TEST_ASSERT_TRUE(nfc_desfire_file_data_readable(&settings, false));
    settings.access_rights = 0x0000;
    TEST_ASSERT_FALSE(nfc_desfire_file_data_readable(&settings, false));
    TEST_ASSERT_TRUE(nfc_desfire_file_data_readable(&settings, true));
    settings.access_rights = 0xE000;
    settings.comm = 1;
    TEST_ASSERT_FALSE(nfc_desfire_file_data_readable(&settings, false));
    settings.comm = 3;
    TEST_ASSERT_FALSE(nfc_desfire_file_data_readable(&settings, false));
    settings.comm = 0;
    settings.type = 2;
    TEST_ASSERT_TRUE(nfc_desfire_file_data_readable(&settings, false));
    settings.type = 3;
    TEST_ASSERT_TRUE(nfc_desfire_file_data_readable(&settings, false));
    settings.type = 4;
    TEST_ASSERT_TRUE(nfc_desfire_file_data_readable(&settings, false));
    settings.type = 5;
    TEST_ASSERT_FALSE(nfc_desfire_file_data_readable(&settings, false));
    TEST_ASSERT_FALSE(nfc_desfire_file_data_readable(NULL, false));
}

void test_desfire_file_data_sizes_are_complete_and_bounded(void)
{
    nfc_desfire_file_settings_info_t settings = {.type = 0, .size = 64};
    TEST_ASSERT_TRUE(nfc_desfire_file_data_size_valid(&settings, 1, 64));
    TEST_ASSERT_TRUE(nfc_desfire_file_data_size_valid(&settings, 64, 64));
    TEST_ASSERT_FALSE(nfc_desfire_file_data_size_valid(&settings, 0, 64));
    TEST_ASSERT_FALSE(nfc_desfire_file_data_size_valid(&settings, 65, 128));
    TEST_ASSERT_FALSE(nfc_desfire_file_data_size_valid(&settings, 64, 63));
    TEST_ASSERT_FALSE(nfc_desfire_file_data_size_valid(NULL, 1, 64));

    settings.type = 2;
    TEST_ASSERT_TRUE(nfc_desfire_file_data_size_valid(&settings, 4, 64));
    TEST_ASSERT_FALSE(nfc_desfire_file_data_size_valid(&settings, 3, 64));

    settings.type = 3;
    settings.size = 32;
    settings.record_count = 2;
    TEST_ASSERT_TRUE(nfc_desfire_file_data_size_valid(&settings, 32, 64));
    TEST_ASSERT_TRUE(nfc_desfire_file_data_size_valid(&settings, 64, 64));
    TEST_ASSERT_FALSE(nfc_desfire_file_data_size_valid(&settings, 1, 64));
    TEST_ASSERT_FALSE(nfc_desfire_file_data_size_valid(&settings, 33, 64));
    TEST_ASSERT_FALSE(nfc_desfire_file_data_size_valid(&settings, 96, 96));
    settings.size = 0;
    TEST_ASSERT_FALSE(nfc_desfire_file_data_size_valid(&settings, 32, 64));
    settings.type = 5;
    TEST_ASSERT_FALSE(nfc_desfire_file_data_size_valid(&settings, 32, 64));
}

void test_desfire_read_data_request_is_little_endian_and_bounded(void)
{
    uint8_t request[7];
    TEST_ASSERT_TRUE(nfc_desfire_read_data_request(0x7F, 0x123456, 48, request));
    const uint8_t expected[] = {0x7F, 0x56, 0x34, 0x12, 0x30, 0x00, 0x00};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, request, sizeof(expected));
    const uint8_t record_expected[] = {0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00};
    TEST_ASSERT_TRUE(nfc_desfire_read_data_request(2, 0, 1, request));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(record_expected, request, sizeof(record_expected));
    TEST_ASSERT_FALSE(nfc_desfire_read_data_request(0, 0, 0, request));
    TEST_ASSERT_FALSE(nfc_desfire_read_data_request(0, 0, 49, request));
    TEST_ASSERT_FALSE(nfc_desfire_read_data_request(0, 0x1000000, 1, request));
    TEST_ASSERT_FALSE(nfc_desfire_read_data_request(0, 0, 1, NULL));
}

void test_desfire_hex_line_format_preserves_grouping_and_bounds(void)
{
    const uint8_t data[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06};
    char line[64];
    char raw[6];
    TEST_ASSERT_TRUE(nfc_desfire_format_hex(raw, sizeof(raw), data, 2, 1));
    TEST_ASSERT_EQUAL_STRING("01 02", raw);
    TEST_ASSERT_FALSE(nfc_desfire_format_hex(raw, sizeof(raw) - 1U, data, 2, 1));
    TEST_ASSERT_FALSE(nfc_desfire_format_hex(raw, 0, NULL, 0, 1));
    TEST_ASSERT_TRUE(nfc_desfire_format_hex_line(
        line, sizeof(line), "App IDs", data, sizeof(data), 3));
    TEST_ASSERT_EQUAL_STRING("App IDs: 010203 040506\r\n", line);
    TEST_ASSERT_TRUE(nfc_desfire_format_hex_line(line, sizeof(line), "Data", data, 2, 1));
    TEST_ASSERT_EQUAL_STRING("Data: 01 02\r\n", line);
    TEST_ASSERT_TRUE(nfc_desfire_format_hex_line(line, sizeof(line), "Empty", NULL, 0, 1));
    TEST_ASSERT_EQUAL_STRING("Empty: \r\n", line);
    TEST_ASSERT_FALSE(nfc_desfire_format_hex_line(line, 8, "Data", data, 2, 1));
    TEST_ASSERT_FALSE(nfc_desfire_format_hex_line(line, sizeof(line), NULL, data, 2, 1));
    TEST_ASSERT_FALSE(nfc_desfire_format_hex_line(line, sizeof(line), "Data", NULL, 1, 1));
    TEST_ASSERT_FALSE(nfc_desfire_format_hex_line(line, sizeof(line), "Data", data, 1, 0));
}

void test_desfire_key_version_is_one_byte(void)
{
    uint8_t version = 0;
    const uint8_t data[] = {0xA5};
    TEST_ASSERT_TRUE(nfc_desfire_key_version_parse(data, sizeof(data), &version));
    TEST_ASSERT_EQUAL_HEX8(0xA5, version);
    TEST_ASSERT_FALSE(nfc_desfire_key_version_parse(data, 0, &version));
    TEST_ASSERT_FALSE(nfc_desfire_key_version_parse(data, 2, &version));
    TEST_ASSERT_FALSE(nfc_desfire_key_version_parse(NULL, 1, &version));
    TEST_ASSERT_FALSE(nfc_desfire_key_version_parse(data, 1, NULL));
}

void test_desfire_record_chunks_respect_rf_and_capacity_limits(void)
{
    uint8_t raw[13] = {0x03, 0x00, 0xE0, 0x00,
                       0x10, 0x00, 0x00, 0x08, 0x00, 0x00, 0x06, 0x00, 0x00};
    nfc_desfire_file_settings_info_t settings;
    TEST_ASSERT_TRUE(nfc_desfire_file_settings_parse(raw, sizeof(raw), &settings));
    TEST_ASSERT_EQUAL_UINT32(16, settings.size);
    TEST_ASSERT_EQUAL_UINT32(6, settings.record_count);

    uint16_t records = 0;
    TEST_ASSERT_EQUAL_UINT16(48, nfc_desfire_record_chunk(&settings, 0, 256, &records));
    TEST_ASSERT_EQUAL_UINT16(3, records);
    TEST_ASSERT_EQUAL_UINT16(48, nfc_desfire_record_chunk(&settings, 3, 256, &records));
    TEST_ASSERT_EQUAL_UINT16(3, records);
    TEST_ASSERT_EQUAL_UINT16(16, nfc_desfire_record_chunk(&settings, 0, 16, &records));
    TEST_ASSERT_EQUAL_UINT16(1, records);
    TEST_ASSERT_EQUAL_UINT16(0, nfc_desfire_record_chunk(&settings, 6, 256, &records));
    TEST_ASSERT_EQUAL_UINT16(48, nfc_desfire_record_chunk(&settings, 0, 512, &records));
    TEST_ASSERT_EQUAL_UINT16(3, records);
    TEST_ASSERT_EQUAL_UINT16(0, nfc_desfire_record_chunk(&settings, 0, 15, &records));
    TEST_ASSERT_EQUAL_UINT16(0, nfc_desfire_record_chunk(NULL, 0, 256, &records));
    TEST_ASSERT_EQUAL_UINT16(0, nfc_desfire_record_chunk(&settings, 0, 256, NULL));
}

void test_desfire_aes_auth_matches_openssl_and_rejects_tampering(void)
{
    const uint8_t key[NFC_DESFIRE_AES_KEY_SIZE] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
        0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
    };
    const uint8_t encrypted_b[NFC_DESFIRE_AES_BLOCK_SIZE] = {
        0x07, 0xFE, 0xEF, 0x74, 0xE1, 0xD5, 0x03, 0x6E,
        0x90, 0x0E, 0xEE, 0x11, 0x8E, 0x94, 0x92, 0x93,
    };
    const uint8_t expected[NFC_DESFIRE_AES_REQUEST_SIZE] = {
        0x16, 0xF5, 0x8D, 0xAF, 0xDF, 0xCA, 0x5B, 0x9F,
        0x4D, 0xBE, 0x14, 0xC2, 0xAB, 0x06, 0x96, 0xE8,
        0x11, 0x5B, 0x56, 0xEF, 0x5A, 0xA8, 0x0D, 0x51,
        0xC1, 0x76, 0x3B, 0xE7, 0xD4, 0x23, 0xD0, 0x5F,
    };
    const uint8_t encrypted_a[NFC_DESFIRE_AES_BLOCK_SIZE] = {
        0xD9, 0x08, 0x67, 0x83, 0x4E, 0x88, 0x24, 0x14,
        0x7E, 0xB5, 0x07, 0x86, 0x3E, 0x52, 0x70, 0x95,
    };
    uint8_t random_a[NFC_DESFIRE_AES_BLOCK_SIZE];
    for (uint8_t i = 0; i < sizeof(random_a); i++) random_a[i] = i + 1U;
    nfc_desfire_aes_session_t session;
    uint8_t request[NFC_DESFIRE_AES_REQUEST_SIZE];
    nfc_desfire_aes_session_init(&session, random_a);
    TEST_ASSERT_TRUE(nfc_desfire_aes_request(&session, key, encrypted_b, request));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, request, sizeof(expected));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected + NFC_DESFIRE_AES_BLOCK_SIZE,
                                  session.response_iv, sizeof(session.response_iv));
    TEST_ASSERT_TRUE(nfc_desfire_aes_verify(&session, key, encrypted_a));

    uint8_t modified[NFC_DESFIRE_AES_BLOCK_SIZE];
    memcpy(modified, encrypted_a, sizeof(modified));
    modified[4] ^= 1U;
    TEST_ASSERT_FALSE(nfc_desfire_aes_verify(&session, key, modified));
    TEST_ASSERT_FALSE(nfc_desfire_aes_request(&session, key, encrypted_b, NULL));
    TEST_ASSERT_FALSE(nfc_desfire_aes_verify(&session, NULL, encrypted_a));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_desfire_version_maps_standard_28_byte_layout);
    RUN_TEST(test_desfire_type_names_match_momentum_version_rules);
    RUN_TEST(test_desfire_application_ids_are_bounded_three_byte_records);
    RUN_TEST(test_desfire_application_ids_reject_overflow_and_null_outputs);
    RUN_TEST(test_desfire_file_ids_are_bounded);
    RUN_TEST(test_desfire_standard_and_backup_file_settings_parse);
    RUN_TEST(test_desfire_value_file_settings_parse);
    RUN_TEST(test_desfire_record_file_settings_parse);
    RUN_TEST(test_desfire_additional_access_rights_are_bounded_and_searchable);
    RUN_TEST(test_desfire_transaction_mac_settings_lengths);
    RUN_TEST(test_desfire_file_settings_reject_malformed_or_unsupported_data);
    RUN_TEST(test_desfire_free_memory_and_key_settings_parse);
    RUN_TEST(test_desfire_plaintext_free_access_is_required_for_file_data);
    RUN_TEST(test_desfire_file_data_sizes_are_complete_and_bounded);
    RUN_TEST(test_desfire_read_data_request_is_little_endian_and_bounded);
    RUN_TEST(test_desfire_hex_line_format_preserves_grouping_and_bounds);
    RUN_TEST(test_desfire_key_version_is_one_byte);
    RUN_TEST(test_desfire_record_chunks_respect_rf_and_capacity_limits);
    RUN_TEST(test_desfire_aes_auth_matches_openssl_and_rejects_tampering);
    return UNITY_END();
}
