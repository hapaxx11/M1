/* See COPYING.txt for license details. */

#include "unity.h"
#include "ff.h"
#include "pager_history_format.h"
#include "pager_history_storage.h"

#include <stdio.h>
#include <string.h>

void setUp(void)
{
    (void)remove(PAGER_HISTORY_PATH);
    (void)remove(PAGER_HISTORY_TEMP_PATH);
    (void)remove(PAGER_HISTORY_BACKUP_PATH);
    ff_stub_close_result = FR_OK;
    ff_stub_rename_result = FR_OK;
}

void tearDown(void)
{
    ff_stub_close_result = FR_OK;
    ff_stub_rename_result = FR_OK;
    (void)remove(PAGER_HISTORY_PATH);
    (void)remove(PAGER_HISTORY_TEMP_PATH);
    (void)remove(PAGER_HISTORY_BACKUP_PATH);
}

static pager_message_t sample(uint32_t ric, const char *text)
{
    pager_message_t message = {
        .protocol = PAGER_PROTOCOL_FLEX,
        .ric = ric,
        .function = 5U,
        .baud = 6400U,
        .levels = 4U,
        .cycle = 7U,
        .frame = 91U,
        .phase = 'D',
        .partial = true,
        .content_hash = 0xDEADBEEFUL,
        .frequency_hz = 433920000UL,
        .repeat_count = 3U,
    };
    (void)snprintf(message.text, sizeof(message.text), "%s", text);
    return message;
}

void test_record_format_roundtrip_preserves_all_fields(void)
{
    const pager_message_t expected = sample(123456UL, "A\tB\nC");
    char line[PAGER_HISTORY_LINE_MAX];
    TEST_ASSERT_TRUE(pager_history_format_entry(&expected, line, sizeof(line)));
    pager_message_t actual;
    TEST_ASSERT_TRUE(pager_history_parse_entry(line, &actual));
    TEST_ASSERT_EQUAL_UINT8_ARRAY((const uint8_t *)&expected, (const uint8_t *)&actual,
                                  sizeof(expected));
}

void test_record_parser_rejects_malformed_content(void)
{
    char odd_hex[] = "E\t1\t2\t5\t6400\t4\t7\t91\tD\t1\t3735928559\t433920000\t3\tABC\n";
    char bad_header[] = "X\t1\n";
    pager_message_t message;
    TEST_ASSERT_FALSE(pager_history_parse_entry(odd_hex, &message));
    TEST_ASSERT_FALSE(pager_history_parse_entry(bad_header, &message));
    TEST_ASSERT_FALSE(pager_history_parse_entry(NULL, &message));
}

void test_record_parser_rejects_values_that_would_truncate(void)
{
    char protocol[] = "E\t257\t2\t5\t6400\t4\t7\t91\tD\t0\t0\t433920000\t1\t41\n";
    char function[] = "E\t1\t2\t261\t6400\t4\t7\t91\tD\t0\t0\t433920000\t1\t41\n";
    char baud[] = "E\t1\t2\t5\t71936\t4\t7\t91\tD\t0\t0\t433920000\t1\t41\n";
    pager_message_t message;
    TEST_ASSERT_FALSE(pager_history_parse_entry(protocol, &message));
    TEST_ASSERT_FALSE(pager_history_parse_entry(function, &message));
    TEST_ASSERT_FALSE(pager_history_parse_entry(baud, &message));
}

void test_storage_roundtrip_restores_bounded_history(void)
{
    pocsag_history_t history;
    pocsag_history_reset(&history);
    const pager_message_t first = sample(12345UL, "FIRST");
    const pager_message_t second = sample(23456UL, "SECOND\tVALUE");
    TEST_ASSERT_TRUE(pocsag_history_add(&history, &first, first.frequency_hz));
    TEST_ASSERT_TRUE(pocsag_history_add(&history, &second, second.frequency_hz));
    (void)pocsag_history_add(&history, &second, second.frequency_hz);
    (void)pocsag_history_add(&history, &second, second.frequency_hz);
    TEST_ASSERT_TRUE(pager_history_storage_save(&history));

    pocsag_history_reset(&history);
    TEST_ASSERT_TRUE(pager_history_storage_load(&history));
    TEST_ASSERT_EQUAL_UINT8(2U, history.count);
    const pocsag_message_t *newest = pocsag_history_get(&history, 0U);
    TEST_ASSERT_NOT_NULL(newest);
    TEST_ASSERT_EQUAL_UINT32(second.ric, newest->ric);
    TEST_ASSERT_EQUAL_STRING(second.text, newest->text);
    TEST_ASSERT_EQUAL_UINT32(second.content_hash, newest->content_hash);
    TEST_ASSERT_EQUAL_UINT8(second.phase, newest->phase);
    TEST_ASSERT_EQUAL_UINT8(3U, newest->repeat_count);
}

void test_interrupted_replacement_recovers_history_before_load_and_save(void)
{
    pocsag_history_t history;
    pocsag_history_reset(&history);
    const pager_message_t existing = sample(34567UL, "RECOVER");
    TEST_ASSERT_TRUE(pocsag_history_add(&history, &existing, existing.frequency_hz));
    TEST_ASSERT_TRUE(pager_history_storage_save(&history));
    TEST_ASSERT_EQUAL_INT(0, rename(PAGER_HISTORY_PATH, PAGER_HISTORY_BACKUP_PATH));
    pocsag_history_reset(&history);
    TEST_ASSERT_TRUE(pager_history_storage_load(&history));
    TEST_ASSERT_EQUAL_STRING("RECOVER", pocsag_history_get(&history, 0U)->text);

    TEST_ASSERT_EQUAL_INT(0, rename(PAGER_HISTORY_PATH, PAGER_HISTORY_BACKUP_PATH));
    TEST_ASSERT_TRUE(pager_history_storage_save(&history));
    pocsag_history_reset(&history);
    TEST_ASSERT_TRUE(pager_history_storage_load(&history));
    TEST_ASSERT_EQUAL_STRING("RECOVER", pocsag_history_get(&history, 0U)->text);
}

void test_invalid_backup_is_not_deleted_by_save(void)
{
    FILE *file = fopen(PAGER_HISTORY_BACKUP_PATH, "wb");
    TEST_ASSERT_NOT_NULL(file);
    (void)fputs("invalid\n", file);
    TEST_ASSERT_EQUAL_INT(0, fclose(file));
    pocsag_history_t history;
    pocsag_history_reset(&history);
    TEST_ASSERT_FALSE(pager_history_storage_save(&history));
    file = fopen(PAGER_HISTORY_BACKUP_PATH, "rb");
    TEST_ASSERT_NOT_NULL(file);
    (void)fclose(file);
}

void test_failed_backup_recovery_preserves_history(void)
{
    pocsag_history_t history;
    pocsag_history_reset(&history);
    TEST_ASSERT_TRUE(pager_history_storage_save(&history));
    TEST_ASSERT_EQUAL_INT(0, rename(PAGER_HISTORY_PATH, PAGER_HISTORY_BACKUP_PATH));
    ff_stub_rename_result = FR_DISK_ERR;
    TEST_ASSERT_FALSE(pager_history_storage_save(&history));
    FILE *file = fopen(PAGER_HISTORY_BACKUP_PATH, "rb");
    TEST_ASSERT_NOT_NULL(file);
    (void)fclose(file);
}

void test_malformed_load_preserves_existing_history(void)
{
    FILE *file = fopen(PAGER_HISTORY_PATH, "wb");
    TEST_ASSERT_NOT_NULL(file);
    (void)fputs(PAGER_HISTORY_HEADER "E\tbad\n", file);
    TEST_ASSERT_EQUAL(0, fclose(file));

    pocsag_history_t history;
    pocsag_history_reset(&history);
    const pager_message_t existing = sample(45678UL, "KEEP");
    TEST_ASSERT_TRUE(pocsag_history_add(&history, &existing, existing.frequency_hz));
    TEST_ASSERT_FALSE(pager_history_storage_load(&history));
    TEST_ASSERT_EQUAL_UINT8(1U, history.count);
    TEST_ASSERT_EQUAL_STRING("KEEP", pocsag_history_get(&history, 0U)->text);
}

void test_close_failure_does_not_replace_valid_history(void)
{
    pocsag_history_t history;
    pocsag_history_reset(&history);
    const pager_message_t existing = sample(34567UL, "VALID");
    TEST_ASSERT_TRUE(pocsag_history_add(&history, &existing, existing.frequency_hz));
    TEST_ASSERT_TRUE(pager_history_storage_save(&history));

    ff_stub_close_result = FR_DISK_ERR;
    TEST_ASSERT_FALSE(pager_history_storage_save(&history));
    ff_stub_close_result = FR_OK;
    pocsag_history_reset(&history);
    TEST_ASSERT_TRUE(pager_history_storage_load(&history));
    TEST_ASSERT_EQUAL_STRING("VALID", pocsag_history_get(&history, 0U)->text);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_record_format_roundtrip_preserves_all_fields);
    RUN_TEST(test_record_parser_rejects_malformed_content);
    RUN_TEST(test_record_parser_rejects_values_that_would_truncate);
    RUN_TEST(test_storage_roundtrip_restores_bounded_history);
    RUN_TEST(test_interrupted_replacement_recovers_history_before_load_and_save);
    RUN_TEST(test_invalid_backup_is_not_deleted_by_save);
    RUN_TEST(test_failed_backup_recovery_preserves_history);
    RUN_TEST(test_malformed_load_preserves_existing_history);
    RUN_TEST(test_close_failure_does_not_replace_valid_history);
    return UNITY_END();
}
