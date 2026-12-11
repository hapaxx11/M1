/* See COPYING.txt for license details. */

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "unity.h"
#include "subghz_hitag2_key_store.h"
#include "ff.h"

#define STORE_TMP_PATH "0:/SUBGHZ/assets/hitag2_keys.tmp"
#define STORE_BAK_PATH "0:/SUBGHZ/assets/hitag2_keys.bak"

static const char original[] = "12345678 010203040506 0 -\n";

static void write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "wb");
    TEST_ASSERT_NOT_NULL(file);
    TEST_ASSERT_EQUAL_size_t(strlen(text), fwrite(text, 1, strlen(text), file));
    TEST_ASSERT_EQUAL_INT(0, fclose(file));
}

static void expect_text(const char *path, const char *expected)
{
    char content[256] = {0};
    FILE *file = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL(file);
    const size_t count = fread(content, 1, sizeof(content) - 1, file);
    fclose(file);
    content[count] = '\0';
    TEST_ASSERT_EQUAL_STRING(expected, content);
}

void setUp(void)
{
    (void)mkdir("0:", 0777);
    (void)mkdir("0:/SUBGHZ", 0777);
    (void)mkdir("0:/SUBGHZ/assets", 0777);
    write_text(SUBGHZ_HITAG2_KEY_STORE_PATH, original);
    ff_stub_error_result = 0;
    ff_stub_rename_result = FR_OK;
}

void tearDown(void)
{
    ff_stub_error_result = 0;
    ff_stub_rename_result = FR_OK;
    (void)remove(SUBGHZ_HITAG2_KEY_STORE_PATH);
    (void)remove(STORE_BAK_PATH);
    (void)remove(STORE_TMP_PATH);
    (void)rmdir("0:/SUBGHZ/assets");
    (void)rmdir("0:/SUBGHZ");
    (void)rmdir("0:");
}

static void test_read_error_preserves_original_database(void)
{
    const uint8_t key[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    ff_stub_error_result = 1;
    TEST_ASSERT_FALSE(subghz_hitag2_key_store_save(
        0x12345678, key, 0, HITAG2_KEY_ORDER_STANDARD));
    expect_text(SUBGHZ_HITAG2_KEY_STORE_PATH, original);
    TEST_ASSERT_NULL(fopen(STORE_TMP_PATH, "rb"));
    TEST_ASSERT_NULL(fopen(STORE_BAK_PATH, "rb"));
}

static void test_successful_save_replaces_database(void)
{
    const uint8_t key[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    TEST_ASSERT_TRUE(subghz_hitag2_key_store_save(
        0x12345678, key, 0, HITAG2_KEY_ORDER_STANDARD));
    expect_text(SUBGHZ_HITAG2_KEY_STORE_PATH,
                "12345678 AABBCCDDEEFF 0 -\r\n");
    TEST_ASSERT_NULL(fopen(STORE_TMP_PATH, "rb"));
    TEST_ASSERT_NULL(fopen(STORE_BAK_PATH, "rb"));
}

static void test_interrupted_replacement_recovers_before_lookup_and_save(void)
{
    TEST_ASSERT_EQUAL_INT(0, rename(SUBGHZ_HITAG2_KEY_STORE_PATH, STORE_BAK_PATH));
    uint8_t key_out[6];
    uint32_t epoch;
    (void)subghz_hitag2_key_store_lookup("Fiat V2", 0x12345678, 0, 0, 0,
                                         key_out, &epoch);
    expect_text(SUBGHZ_HITAG2_KEY_STORE_PATH, original);

    TEST_ASSERT_EQUAL_INT(0, rename(SUBGHZ_HITAG2_KEY_STORE_PATH, STORE_BAK_PATH));
    const uint8_t key[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    TEST_ASSERT_TRUE(subghz_hitag2_key_store_save(
        0x87654321, key, 0, HITAG2_KEY_ORDER_STANDARD));
    expect_text(SUBGHZ_HITAG2_KEY_STORE_PATH,
                "12345678 010203040506 0 -\n87654321 AABBCCDDEEFF 0 -\r\n");
}

static void test_failed_backup_recovery_preserves_database(void)
{
    TEST_ASSERT_EQUAL_INT(0, rename(SUBGHZ_HITAG2_KEY_STORE_PATH, STORE_BAK_PATH));
    ff_stub_rename_result = FR_DISK_ERR;
    const uint8_t key[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    TEST_ASSERT_FALSE(subghz_hitag2_key_store_save(
        0x87654321, key, 0, HITAG2_KEY_ORDER_STANDARD));
    expect_text(STORE_BAK_PATH, original);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_read_error_preserves_original_database);
    RUN_TEST(test_successful_save_replaces_database);
    RUN_TEST(test_interrupted_replacement_recovers_before_lookup_and_save);
    RUN_TEST(test_failed_backup_recovery_preserves_database);
    return UNITY_END();
}
