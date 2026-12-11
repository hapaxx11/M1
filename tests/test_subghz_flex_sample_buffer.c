/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_flex_sample_buffer.h"
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

static SubGhzFlexSampleBuffer buffer;

void setUp(void)
{
    memset(&buffer, 0xA5, sizeof(buffer));
    subghz_flex_sample_buffer_reset(&buffer);
}

void tearDown(void) { }

static void push_byte(uint8_t value)
{
    for (int8_t bit = 7; bit >= 0; bit--)
        subghz_flex_sample_buffer_push_bit(&buffer, (value & (1U << bit)) != 0U);
}

void test_bits_pack_msb_first_and_bytes_pop_in_order(void)
{
    uint8_t out = 0;
    push_byte(0xA6);
    push_byte(0x39);
    TEST_ASSERT_TRUE(subghz_flex_sample_buffer_pop_byte(&buffer, &out));
    TEST_ASSERT_EQUAL_HEX8(0xA6, out);
    TEST_ASSERT_TRUE(subghz_flex_sample_buffer_pop_byte(&buffer, &out));
    TEST_ASSERT_EQUAL_HEX8(0x39, out);
    TEST_ASSERT_FALSE(subghz_flex_sample_buffer_pop_byte(&buffer, &out));
}

void test_partial_byte_is_not_emitted_and_reset_discards_it(void)
{
    uint8_t out = 0;
    for (uint8_t i = 0; i < 7; i++)
        subghz_flex_sample_buffer_push_bit(&buffer, true);
    TEST_ASSERT_FALSE(subghz_flex_sample_buffer_pop_byte(&buffer, &out));
    subghz_flex_sample_buffer_reset(&buffer);
    subghz_flex_sample_buffer_push_bit(&buffer, false);
    TEST_ASSERT_FALSE(subghz_flex_sample_buffer_pop_byte(&buffer, &out));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_flex_sample_buffer_take_dropped_bits(&buffer));
}

void test_full_ring_preserves_order_and_reports_dropped_complete_bytes(void)
{
    uint8_t out = 0;
    for (uint16_t i = 0; i < SUBGHZ_FLEX_SAMPLE_CAPACITY; i++)
        push_byte((uint8_t)i);
    TEST_ASSERT_EQUAL_UINT32(8, buffer.dropped_bits);
    TEST_ASSERT_EQUAL_UINT32(8, subghz_flex_sample_buffer_take_dropped_bits(&buffer));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_flex_sample_buffer_take_dropped_bits(&buffer));

    for (uint8_t i = 0; i < UINT8_MAX; i++)
    {
        TEST_ASSERT_TRUE(subghz_flex_sample_buffer_pop_byte(&buffer, &out));
        TEST_ASSERT_EQUAL_UINT8(i, out);
    }
    TEST_ASSERT_FALSE(subghz_flex_sample_buffer_pop_byte(&buffer, &out));
}

void test_wraparound_reuses_capacity_without_growth(void)
{
    uint8_t out = 0;
    for (uint16_t i = 0; i < SUBGHZ_FLEX_SAMPLE_CAPACITY * 3U; i++)
    {
        push_byte((uint8_t)i);
        TEST_ASSERT_TRUE(subghz_flex_sample_buffer_pop_byte(&buffer, &out));
        TEST_ASSERT_EQUAL_UINT8(i, out);
    }
    TEST_ASSERT_EQUAL_UINT32(0, buffer.dropped_bits);
    TEST_ASSERT_EQUAL_UINT16(0, buffer.head);
    TEST_ASSERT_EQUAL_UINT16(0, buffer.tail);
}

void test_null_arguments_are_safe(void)
{
    uint8_t out = 0;
    subghz_flex_sample_buffer_reset(NULL);
    subghz_flex_sample_buffer_push_bit(NULL, true);
    TEST_ASSERT_FALSE(subghz_flex_sample_buffer_pop_byte(NULL, &out));
    TEST_ASSERT_FALSE(subghz_flex_sample_buffer_pop_byte(&buffer, NULL));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_flex_sample_buffer_take_dropped_bits(NULL));
}

static atomic_bool producer_done;

static void *overflow_producer(void *unused)
{
    (void)unused;
    for (unsigned i = 0; i < 100000U; i++)
        push_byte(0xAA);
    atomic_store(&producer_done, true);
    return NULL;
}

void test_concurrent_overflow_snapshot_does_not_lose_samples(void)
{
    for (unsigned i = 0; i < SUBGHZ_FLEX_SAMPLE_CAPACITY - 1U; i++)
        push_byte(0);
    atomic_store(&producer_done, false);
    pthread_t producer;
    TEST_ASSERT_EQUAL_INT(0, pthread_create(&producer, NULL, overflow_producer, NULL));
    uint32_t dropped = 0;
    while (!atomic_load(&producer_done))
        dropped += subghz_flex_sample_buffer_take_dropped_bits(&buffer);
    TEST_ASSERT_EQUAL_INT(0, pthread_join(producer, NULL));
    dropped += subghz_flex_sample_buffer_take_dropped_bits(&buffer);
    TEST_ASSERT_EQUAL_UINT32(800000U, dropped);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bits_pack_msb_first_and_bytes_pop_in_order);
    RUN_TEST(test_partial_byte_is_not_emitted_and_reset_discards_it);
    RUN_TEST(test_full_ring_preserves_order_and_reports_dropped_complete_bytes);
    RUN_TEST(test_wraparound_reuses_capacity_without_growth);
    RUN_TEST(test_null_arguments_are_safe);
    RUN_TEST(test_concurrent_overflow_snapshot_does_not_lose_samples);
    return UNITY_END();
}
