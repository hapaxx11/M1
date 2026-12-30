/* See COPYING.txt for license details. */

#define _GNU_SOURCE

#include "unity.h"
#include "m1_ota_assets.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern uint32_t espnow_ft_crc32(uint32_t crc, const uint8_t *data, size_t len);
extern int ff_stub_rename_fail_call;
extern int ff_stub_rename_call_count;

void m1_wdt_reset(void) {}

#define ZIP_CAPACITY 4096U
#define ENTRY_CAPACITY 4U

typedef struct {
    const char *path;
    const char *text;
} fixture_entry_t;

typedef struct {
    uint8_t data[ZIP_CAPACITY];
    size_t size;
} fixture_zip_t;

static char s_root[256];
static char s_cwd[256];
static char s_temp[256];

void setUp(void)
{
    char directory[] = "/tmp/m1-ota-test-XXXXXX";
    TEST_ASSERT_NOT_NULL(getcwd(s_cwd, sizeof(s_cwd)));
    TEST_ASSERT_NOT_NULL(mkdtemp(directory));
    snprintf(s_temp, sizeof(s_temp), "%s", directory);
    TEST_ASSERT_EQUAL_INT(0, chdir(directory));
    snprintf(s_root, sizeof(s_root), "0:/");
    ff_stub_rename_fail_call = 0;
    ff_stub_rename_call_count = 0;
    TEST_ASSERT_EQUAL_INT(0, mkdir("0:", 0700));
    const char *directories[] = {
        "apps", "apps/Games", "NFC", "NFC/assets", "IR", "IR/Universal",
        "SubGHz", "SubGHz/models_db", "SOURCES",
    };
    for (size_t i = 0; i < sizeof(directories) / sizeof(directories[0]); i++) {
        char path[320];
        snprintf(path, sizeof(path), "%s%s", s_root, directories[i]);
        TEST_ASSERT_EQUAL_INT(0, mkdir(path, 0700));
    }
}

void tearDown(void)
{
    const char *files[] = {
        "archive.zip", "t", "b", "apps/Games/test.m1app", "NFC/assets/test.nfc",
        "IR/Universal/tv.ir", "SubGHz/models_db/models.txt", "SOURCES/COPYING.txt",
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        char path[320];
        snprintf(path, sizeof(path), "%s%s", s_root, files[i]);
        remove(path);
    }
    const char *directories[] = {
        "apps/Games", "apps", "NFC/assets", "NFC", "IR/Universal", "IR",
        "SubGHz/models_db", "SubGHz", "SOURCES",
    };
    for (size_t i = 0; i < sizeof(directories) / sizeof(directories[0]); i++) {
        char path[320];
        snprintf(path, sizeof(path), "%s%s", s_root, directories[i]);
        rmdir(path);
    }
    char path[320];
    snprintf(path, sizeof(path), "%s", s_root);
    path[strlen(path) - 1] = '\0';
    rmdir(path);
    TEST_ASSERT_EQUAL_INT(0, chdir(s_cwd));
    rmdir(s_temp);
}

static void append(fixture_zip_t *zip, const void *data, size_t size)
{
    TEST_ASSERT_LESS_OR_EQUAL_size_t(ZIP_CAPACITY, zip->size + size);
    memcpy(zip->data + zip->size, data, size);
    zip->size += size;
}

static void append16(fixture_zip_t *zip, uint16_t value)
{
    uint8_t data[] = { value & 0xFFU, value >> 8 };
    append(zip, data, sizeof(data));
}

static void append32(fixture_zip_t *zip, uint32_t value)
{
    uint8_t data[] = { value, value >> 8, value >> 16, value >> 24 };
    append(zip, data, sizeof(data));
}

static void build_zip(fixture_zip_t *zip, const fixture_entry_t *entries, size_t count)
{
    uint32_t offsets[ENTRY_CAPACITY];
    uint32_t crcs[ENTRY_CAPACITY];
    memset(zip, 0, sizeof(*zip));
    TEST_ASSERT_LESS_OR_EQUAL_size_t(ENTRY_CAPACITY, count);

    for (size_t i = 0; i < count; i++) {
        size_t path_size = strlen(entries[i].path);
        size_t text_size = strlen(entries[i].text);
        offsets[i] = zip->size;
        crcs[i] = espnow_ft_crc32(0, (const uint8_t *)entries[i].text, text_size);
        append32(zip, 0x04034B50UL);
        append16(zip, 20);
        append16(zip, 0);
        append16(zip, 0);
        append32(zip, 0);
        append32(zip, crcs[i]);
        append32(zip, text_size);
        append32(zip, text_size);
        append16(zip, path_size);
        append16(zip, 0);
        append(zip, entries[i].path, path_size);
        append(zip, entries[i].text, text_size);
    }

    uint32_t central = zip->size;
    for (size_t i = 0; i < count; i++) {
        size_t path_size = strlen(entries[i].path);
        size_t text_size = strlen(entries[i].text);
        append32(zip, 0x02014B50UL);
        append16(zip, 20);
        append16(zip, 20);
        append16(zip, 0);
        append16(zip, 0);
        append32(zip, 0);
        append32(zip, crcs[i]);
        append32(zip, text_size);
        append32(zip, text_size);
        append16(zip, path_size);
        append16(zip, 0);
        append16(zip, 0);
        append16(zip, 0);
        append16(zip, 0);
        append32(zip, 0);
        append32(zip, offsets[i]);
        append(zip, entries[i].path, path_size);
    }
    uint32_t central_size = zip->size - central;
    append32(zip, 0x06054B50UL);
    append16(zip, 0);
    append16(zip, 0);
    append16(zip, count);
    append16(zip, count);
    append32(zip, central_size);
    append32(zip, central);
    append16(zip, 0);
}

static bool install_zip(fixture_zip_t *zip, size_t reported_size)
{
    char path[320];
    snprintf(path, sizeof(path), "%sarchive.zip", s_root);
    FILE *file = fopen(path, "wb");
    TEST_ASSERT_NOT_NULL(file);
    TEST_ASSERT_EQUAL_size_t(zip->size, fwrite(zip->data, 1, zip->size, file));
    TEST_ASSERT_EQUAL_INT(0, fclose(file));
    if (reported_size != zip->size)
        TEST_ASSERT_EQUAL_INT(0, truncate(path, reported_size));
    return m1_ota_assets_install(path);
}

static void assert_file(const char *name, const char *expected)
{
    char path[320];
    snprintf(path, sizeof(path), "%s%s", s_root, name);
    FILE *file = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL(file);
    char contents[64] = {0};
    size_t size = fread(contents, 1, sizeof(contents) - 1, file);
    fclose(file);
    contents[size] = '\0';
    TEST_ASSERT_EQUAL_STRING(expected, contents);
}

static void assert_no_file(const char *name)
{
    char path[320];
    snprintf(path, sizeof(path), "%s%s", s_root, name);
    FILE *file = fopen(path, "rb");
    TEST_ASSERT_NULL(file);
}

static void test_essential_url_replaces_only_firmware_filename(void)
{
    char output[128];
    TEST_ASSERT_TRUE(m1_ota_assets_essential_url(
        "https://example.invalid/releases/download/v1/fw_wCRC.bin", output, sizeof(output)));
    TEST_ASSERT_EQUAL_STRING(
        "https://example.invalid/releases/download/v1/m1-assets-essential.zip", output);
    TEST_ASSERT_FALSE(m1_ota_assets_essential_url("fw.bin", output, sizeof(output)));
    TEST_ASSERT_FALSE(m1_ota_assets_essential_url(
        "https://example.invalid/fw.bin", output, 20));
}

static void test_installs_stored_essentials_and_skips_sources(void)
{
    const fixture_entry_t entries[] = {
        { "apps/Games/test.m1app", "abcd" },
        { "NFC/assets/test.nfc", "resource" },
        { "IR/Universal/tv.ir", "remote" },
        { "SubGHz/models_db/models.txt", "models" },
    };
    fixture_zip_t zip;
    build_zip(&zip, entries, 4);
    TEST_ASSERT_TRUE(install_zip(&zip, zip.size));
    assert_file("apps/Games/test.m1app", "abcd");
    assert_file("NFC/assets/test.nfc", "resource");
    assert_file("IR/Universal/tv.ir", "remote");
    assert_file("SubGHz/models_db/models.txt", "models");
    assert_no_file("archive.zip");
    assert_no_file("t");
}

static void test_skips_source_notices(void)
{
    const fixture_entry_t entries[] = {
        { "SOURCES/COPYING.txt", "license" },
        { "apps/Games/test.m1app", "abcd" },
    };
    fixture_zip_t zip;
    build_zip(&zip, entries, 2);
    TEST_ASSERT_TRUE(install_zip(&zip, zip.size));
    assert_no_file("SOURCES/COPYING.txt");
    assert_file("apps/Games/test.m1app", "abcd");
}

static void assert_rejected_entry(const char *path)
{
    const fixture_entry_t entry = { path, "data" };
    fixture_zip_t zip;
    build_zip(&zip, &entry, 1);
    TEST_ASSERT_FALSE(install_zip(&zip, zip.size));
    assert_no_file("t");
}

static void test_rejects_unsafe_or_unapproved_destinations(void)
{
    assert_rejected_entry("../escape");
    assert_rejected_entry("apps/../escape");
    assert_rejected_entry("SubGHz/Doorbells/random.sub");
    assert_rejected_entry("/absolute/path");
}

static void test_rejects_compressed_or_truncated_archives(void)
{
    const fixture_entry_t entry = { "apps/Games/test.m1app", "abcd" };
    fixture_zip_t zip;
    build_zip(&zip, &entry, 1);
    zip.data[8] = 8;
    TEST_ASSERT_FALSE(install_zip(&zip, zip.size));

    build_zip(&zip, &entry, 1);
    size_t truncated = 30 + strlen(entry.path) + strlen(entry.text) - 1;
    TEST_ASSERT_FALSE(install_zip(&zip, truncated));
}

static void test_crc_mismatch_aborts_without_committing(void)
{
    const fixture_entry_t entry = { "apps/Games/test.m1app", "abcd" };
    fixture_zip_t zip;
    build_zip(&zip, &entry, 1);
    zip.data[14] = 0x78;
    zip.data[15] = 0x56;
    zip.data[16] = 0x34;
    zip.data[17] = 0x12;
    TEST_ASSERT_FALSE(install_zip(&zip, zip.size));
    assert_no_file("apps/Games/test.m1app");
    assert_no_file("t");
}

static void test_rename_failure_restores_existing_asset(void)
{
    const char *original = "old";
    FILE *file = fopen("0:/apps/Games/test.m1app", "wb");
    TEST_ASSERT_NOT_NULL(file);
    TEST_ASSERT_EQUAL_size_t(strlen(original), fwrite(original, 1, strlen(original), file));
    TEST_ASSERT_EQUAL_INT(0, fclose(file));

    const fixture_entry_t entry = { "apps/Games/test.m1app", "abcd" };
    fixture_zip_t zip;
    build_zip(&zip, &entry, 1);
    ff_stub_rename_fail_call = 2;
    TEST_ASSERT_FALSE(install_zip(&zip, zip.size));
    assert_file("apps/Games/test.m1app", original);
    assert_no_file("t");
    assert_no_file("b");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_essential_url_replaces_only_firmware_filename);
    RUN_TEST(test_installs_stored_essentials_and_skips_sources);
    RUN_TEST(test_skips_source_notices);
    RUN_TEST(test_rejects_unsafe_or_unapproved_destinations);
    RUN_TEST(test_rejects_compressed_or_truncated_archives);
    RUN_TEST(test_crc_mismatch_aborts_without_committing);
    RUN_TEST(test_rename_failure_restores_existing_asset);
    return UNITY_END();
}
