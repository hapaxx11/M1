/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_aic.h"
#include <stdio.h>

#ifndef M1_ROOT
#error "M1_ROOT must be defined by CMake"
#endif

static FILE *tables;

static bool read_table(void *context, uint32_t offset, uint8_t *value)
{
    FILE *file = context;
    return value && offset < NFC_AIC_TABLES_SIZE &&
           fseek(file, (long)offset, SEEK_SET) == 0 && fread(value, 1, 1, file) == 1;
}

static bool read_failure(void *context, uint32_t offset, uint8_t *value)
{
    (void)context;
    (void)offset;
    (void)value;
    return false;
}

void setUp(void)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/NFC/assets/aic_tables.bin", M1_ROOT);
    tables = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL(tables);
}

void tearDown(void)
{
    if (tables) fclose(tables);
    tables = NULL;
}

void test_aic_asset_size_and_spad_known_answer(void)
{
    TEST_ASSERT_EQUAL_UINT32(7404, NFC_AIC_TABLES_SIZE);
    TEST_ASSERT_EQUAL_INT(0, fseek(tables, 0, SEEK_END));
    TEST_ASSERT_EQUAL_INT(NFC_AIC_TABLES_SIZE, ftell(tables));
    uint8_t encrypted[16];
    for (uint8_t i = 0; i < 16U; i++) encrypted[i] = i;
    const uint8_t expected[16] = {
        0xA2, 0x2C, 0xFA, 0x2A, 0x60, 0x84, 0xD6, 0x52,
        0x93, 0x5A, 0x7B, 0xC5, 0x50, 0xF8, 0xC8, 0xED,
    };
    uint8_t decrypted[16];
    TEST_ASSERT_TRUE(nfc_aic_decrypt_spad(encrypted, decrypted, read_table, tables));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, decrypted, sizeof(expected));
}

void test_aic_access_code_decodes_serial_and_validates_crc(void)
{
    const uint8_t access[20] = {5, 0, 0, 1, 7, 4, 9, 7, 5, 8,
                                7, 9, 8, 0, 3, 4, 5, 2, 8, 3};
    const uint8_t expected[6] = {0, 23, 45, 67, 89, 0};
    uint8_t serial[6];
    bool crc_valid = false;
    TEST_ASSERT_TRUE(nfc_aic_decode_access(access, serial, &crc_valid, read_table, tables));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, serial, sizeof(expected));
    TEST_ASSERT_TRUE(crc_valid);
}

void test_aic_access_rejects_invalid_digits_preamble_and_read_failures(void)
{
    uint8_t access[20] = {5, 0, 0, 1, 7, 4, 9, 7, 5, 8,
                          7, 9, 8, 0, 3, 4, 5, 2, 8, 3};
    uint8_t serial[6];
    uint8_t decrypted[16];
    bool crc_valid = false;
    access[0] = 4;
    TEST_ASSERT_FALSE(nfc_aic_decode_access(access, serial, &crc_valid, read_table, tables));
    access[0] = 5;
    access[3] = 10;
    TEST_ASSERT_FALSE(nfc_aic_decode_access(access, serial, &crc_valid, read_table, tables));
    access[3] = 1;
    access[19] = 6;
    TEST_ASSERT_TRUE(nfc_aic_decode_access(access, serial, &crc_valid, read_table, tables));
    TEST_ASSERT_FALSE(crc_valid);
    TEST_ASSERT_FALSE(nfc_aic_decode_access(access, serial, &crc_valid, read_failure, NULL));
    TEST_ASSERT_FALSE(nfc_aic_decrypt_spad(access, decrypted, read_failure, NULL));
    TEST_ASSERT_FALSE(nfc_aic_decrypt_spad(NULL, decrypted, read_table, tables));
    TEST_ASSERT_FALSE(nfc_aic_decode_access(access, NULL, &crc_valid, read_table, tables));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_aic_asset_size_and_spad_known_answer);
    RUN_TEST(test_aic_access_code_decodes_serial_and_validates_crc);
    RUN_TEST(test_aic_access_rejects_invalid_digits_preamble_and_read_failures);
    return UNITY_END();
}
