/* See COPYING.txt for license details. */

#include "unity.h"
#include "lz4_block.h"
#include "esp_stubs.h"
#include "esp_stub_payload_crc32.h"

#include <stdlib.h>
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static uint32_t payload_crc32(const uint8_t *data, size_t size)
{
    uint32_t crc = UINT32_MAX;

    for (size_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (unsigned int bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1U)));
        }
    }
    return ~crc;
}

static void test_device_self_test_vector(void)
{
    TEST_ASSERT_TRUE(lz4_block_self_test());
}

static void test_literal_only_block(void)
{
    static const uint8_t compressed[] = {0x50, 'h', 'e', 'l', 'l', 'o'};
    uint8_t output[5];

    TEST_ASSERT_TRUE(lz4_block_decompress(compressed, sizeof(compressed), output, sizeof(output)));
    TEST_ASSERT_EQUAL_MEMORY("hello", output, sizeof(output));
}

static void test_overlapping_match(void)
{
    static const uint8_t compressed[] = {
        0x48, 'a', 'b', 'c', 'd', 0x04, 0x00, 0x20, 'X', 'Y'
    };
    uint8_t output[18];

    TEST_ASSERT_TRUE(lz4_block_decompress(compressed, sizeof(compressed), output, sizeof(output)));
    TEST_ASSERT_EQUAL_MEMORY("abcdabcdabcdabcdXY", output, sizeof(output));
}

static void test_extended_literal_and_match_lengths(void)
{
    static const uint8_t compressed[] = {
        0x4f, 'A', 'B', 'C', 'D', 0x04, 0x00, 255, 26,
        0x80, 'A', 'A', 'A', 'A', 'A', 'A', 'A', 'A'
    };
    uint8_t expected[312];
    uint8_t output[sizeof(expected)];

    for (size_t i = 0; i < 304; i++) {
        expected[i] = (uint8_t)('A' + i % 4);
    }
    memset(expected + 304, 'A', 8);

    TEST_ASSERT_TRUE(lz4_block_decompress(compressed, sizeof(compressed), output, sizeof(output)));
    TEST_ASSERT_EQUAL_MEMORY(expected, output, sizeof(expected));
}

static void test_empty_block(void)
{
    static const uint8_t compressed[] = {0x00};
    uint8_t output;

    TEST_ASSERT_TRUE(lz4_block_decompress(compressed, sizeof(compressed), &output, 0));
}

static void test_rejects_invalid_arguments_and_truncation(void)
{
    static const uint8_t literal[] = {0x50, 'h', 'e', 'l', 'l', 'o'};
    static const uint8_t extended[] = {0xf0, 1, 2};
    static const uint8_t offset[] = {0x10, 'x', 0x01};
    uint8_t output[8];

    TEST_ASSERT_FALSE(lz4_block_decompress(NULL, 1, output, sizeof(output)));
    TEST_ASSERT_FALSE(lz4_block_decompress(literal, sizeof(literal), NULL, sizeof(output)));
    TEST_ASSERT_FALSE(lz4_block_decompress(literal, 0, output, 0));
    TEST_ASSERT_FALSE(lz4_block_decompress(literal, sizeof(literal) - 1, output, sizeof(output)));
    TEST_ASSERT_FALSE(lz4_block_decompress(extended, sizeof(extended), output, sizeof(output)));
    TEST_ASSERT_FALSE(lz4_block_decompress(offset, sizeof(offset), output, sizeof(output)));
}

static void test_rejects_invalid_offsets(void)
{
    static const uint8_t zero_offset[] = {0x10, 'x', 0x00, 0x00};
    static const uint8_t large_offset[] = {0x10, 'x', 0x02, 0x00};
    uint8_t output[8];

    TEST_ASSERT_FALSE(lz4_block_decompress(zero_offset, sizeof(zero_offset), output, sizeof(output)));
    TEST_ASSERT_FALSE(lz4_block_decompress(large_offset, sizeof(large_offset), output, sizeof(output)));
}

static void test_rejects_output_overrun_without_writing_past_bound(void)
{
    static const uint8_t literal_overrun[] = {0x90, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    static const uint8_t match_overrun[] = {0x4f, 'A', 'B', 'C', 'D', 0x04, 0x00, 0};
    uint8_t guarded[10];

    memset(guarded, 0xa5, sizeof(guarded));
    TEST_ASSERT_FALSE(lz4_block_decompress(literal_overrun, sizeof(literal_overrun), guarded, 8));
    TEST_ASSERT_EQUAL_HEX8(0xa5, guarded[8]);
    TEST_ASSERT_EQUAL_HEX8(0xa5, guarded[9]);

    memset(guarded, 0xa5, sizeof(guarded));
    TEST_ASSERT_FALSE(lz4_block_decompress(match_overrun, sizeof(match_overrun), guarded, 8));
    TEST_ASSERT_EQUAL_HEX8(0xa5, guarded[8]);
    TEST_ASSERT_EQUAL_HEX8(0xa5, guarded[9]);
}

static void test_requires_exact_output_and_input_consumption(void)
{
    static const uint8_t compressed[] = {0x50, 'h', 'e', 'l', 'l', 'o'};
    static const uint8_t trailing[] = {0x50, 'h', 'e', 'l', 'l', 'o', 0x10, '!'};
    uint8_t output[6];

    TEST_ASSERT_FALSE(lz4_block_decompress(compressed, sizeof(compressed), output, sizeof(output)));
    TEST_ASSERT_FALSE(lz4_block_decompress(trailing, sizeof(trailing), output, 5));
}

static void test_only_c6_stub_is_embedded(void)
{
    for (size_t target = 0; target < ESP_MAX_CHIP; target++) {
        for (size_t index = 0; index < 2; index++) {
            const esp_loader_bin_segment_t *segment = &esp_stub[target].segments[index];
            if (target == ESP32C6_CHIP) {
                TEST_ASSERT_NOT_EQUAL(0, segment->size);
                TEST_ASSERT_NOT_NULL(segment->data);
            } else {
                TEST_ASSERT_EQUAL(0, segment->size);
                TEST_ASSERT_EQUAL(0, segment->stored_size);
                TEST_ASSERT_NULL(segment->data);
            }
        }
    }
}

static void test_all_generated_stub_payloads_match_original_crc32(void)
{
    size_t compressed_segments = 0;
    size_t original_total = 0;
    size_t stored_total = 0;
    size_t expected_index = 0;

    for (size_t target = 0; target < ESP_MAX_CHIP; target++) {
        for (size_t index = 0; index < 2; index++) {
            const esp_loader_bin_segment_t *segment = &esp_stub[target].segments[index];
            const uint8_t *payload = segment->data;
            uint8_t *decoded = NULL;

            if (segment->size == 0) {
                continue;
            }
            TEST_ASSERT_NOT_NULL(payload);
            original_total += segment->size;
            stored_total += segment->stored_size == 0 ? segment->size : segment->stored_size;

            if (segment->stored_size != 0) {
                TEST_ASSERT_LESS_THAN_UINT32(segment->size, segment->stored_size);
                decoded = malloc(segment->size);
                TEST_ASSERT_NOT_NULL(decoded);
                TEST_ASSERT_TRUE(lz4_block_decompress(
                    segment->data, segment->stored_size, decoded, segment->size));
                payload = decoded;
                compressed_segments++;
            }

            TEST_ASSERT_TRUE(expected_index < sizeof(esp_stub_expected_crc32) / sizeof(esp_stub_expected_crc32[0]));
            TEST_ASSERT_EQUAL_HEX32(
                esp_stub_expected_crc32[expected_index], payload_crc32(payload, segment->size));
            expected_index++;
            free(decoded);
        }
    }

    TEST_ASSERT_EQUAL(sizeof(esp_stub_expected_crc32) / sizeof(esp_stub_expected_crc32[0]), expected_index);
    TEST_ASSERT_TRUE(compressed_segments > 0);
    TEST_ASSERT_EQUAL(4472, original_total - stored_total);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_device_self_test_vector);
    RUN_TEST(test_literal_only_block);
    RUN_TEST(test_overlapping_match);
    RUN_TEST(test_extended_literal_and_match_lengths);
    RUN_TEST(test_empty_block);
    RUN_TEST(test_rejects_invalid_arguments_and_truncation);
    RUN_TEST(test_rejects_invalid_offsets);
    RUN_TEST(test_rejects_output_overrun_without_writing_past_bound);
    RUN_TEST(test_requires_exact_output_and_input_consumption);
    RUN_TEST(test_only_c6_stub_is_embedded);
    RUN_TEST(test_all_generated_stub_payloads_match_original_crc32);
    return UNITY_END();
}
