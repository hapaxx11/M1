/* See COPYING.txt for license details. */

#include "unity.h"
#include "pager_filter.h"

void setUp(void) { }
void tearDown(void) { }

static PagerKindFilter kind(uint8_t protocol, uint8_t function)
{
    const pager_message_t value = {
        .protocol = protocol,
        .function = function,
        .ric = 12345UL,
    };
    return pager_message_kind(&value);
}

void test_message_functions_map_to_display_kinds(void)
{
    TEST_ASSERT_EQUAL(PAGER_KIND_FILTER_NUMERIC, kind(PAGER_PROTOCOL_POCSAG, 0U));
    TEST_ASSERT_EQUAL(PAGER_KIND_FILTER_TONE, kind(PAGER_PROTOCOL_POCSAG, 1U));
    TEST_ASSERT_EQUAL(PAGER_KIND_FILTER_ALPHA, kind(PAGER_PROTOCOL_POCSAG, 2U));
    TEST_ASSERT_EQUAL(PAGER_KIND_FILTER_ALPHA, kind(PAGER_PROTOCOL_POCSAG, 3U));

    const PagerKindFilter expected[] = {
        PAGER_KIND_FILTER_ALPHA, PAGER_KIND_FILTER_TONE, PAGER_KIND_FILTER_TONE,
        PAGER_KIND_FILTER_NUMERIC, PAGER_KIND_FILTER_NUMERIC, PAGER_KIND_FILTER_ALPHA,
        PAGER_KIND_FILTER_BINARY, PAGER_KIND_FILTER_NUMERIC,
    };
    for (uint8_t function = 0; function < 8U; function++)
    {
        TEST_ASSERT_EQUAL(expected[function], kind(PAGER_PROTOCOL_FLEX, function));
    }
}

void test_exact_address_and_kind_filters_are_combined(void)
{
    const pager_message_t value = {
        .protocol = PAGER_PROTOCOL_FLEX, .function = 5U, .ric = 12345UL
    };
    TEST_ASSERT_TRUE(pager_filter_accepts(&value, false, 1U, PAGER_KIND_FILTER_ALL));
    TEST_ASSERT_TRUE(pager_filter_accepts(&value, true, value.ric, PAGER_KIND_FILTER_ALPHA));
    TEST_ASSERT_FALSE(pager_filter_accepts(&value, true, value.ric + 1U, PAGER_KIND_FILTER_ALL));
    TEST_ASSERT_FALSE(pager_filter_accepts(&value, false, 0U, PAGER_KIND_FILTER_NUMERIC));
    TEST_ASSERT_FALSE(pager_filter_accepts(&value, false, 0U, PAGER_KIND_FILTER_COUNT));
    TEST_ASSERT_FALSE(pager_filter_accepts(NULL, false, 0U, PAGER_KIND_FILTER_ALL));
}

void test_kind_names_and_address_zero_are_supported(void)
{
    const pager_message_t value = {.protocol = PAGER_PROTOCOL_POCSAG, .function = 0U, .ric = 0U};
    TEST_ASSERT_TRUE(pager_filter_accepts(&value, true, 0U, PAGER_KIND_FILTER_NUMERIC));
    for (uint8_t kind = 0; kind < PAGER_KIND_FILTER_COUNT; kind++)
        TEST_ASSERT_NOT_NULL(pager_kind_filter_name(kind));
    TEST_ASSERT_EQUAL_STRING("All", pager_kind_filter_name(PAGER_KIND_FILTER_COUNT));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_message_functions_map_to_display_kinds);
    RUN_TEST(test_exact_address_and_kind_filters_are_combined);
    RUN_TEST(test_kind_names_and_address_zero_are_supported);
    return UNITY_END();
}
