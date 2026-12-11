/* See COPYING.txt for license details. */

#include "unity.h"
#include "pager_time_sync.h"

#include <string.h>

static clock_time_t current;
static FlexFrameTiming timing;

void setUp(void)
{
    current = (clock_time_t){
        .year = 2026U, .month = 12U, .day = 10U,
        .hour = 0U, .minute = 0U, .second = 0U, .weekday = 4U,
    };
    timing = (FlexFrameTiming){
        .cycle = 0U, .frame = 0U, .hour = 5U, .tick_ms = 1000U,
        .sequence = 1U, .clock_valid = true, .standard_time = true,
    };
}

void tearDown(void) { }

void test_partial_sync_preserves_small_adjustments_and_date_carry(void)
{
    clock_time_t target;
    TEST_ASSERT_TRUE(pager_time_sync_adjust(PAGER_TIME_SYNC_PARTIAL, &timing, 1000U,
                                            &current, &target));
    TEST_ASSERT_EQUAL_UINT16(2026U, target.year);
    TEST_ASSERT_EQUAL_UINT8(12U, target.month);
    TEST_ASSERT_EQUAL_UINT8(9U, target.day);
    TEST_ASSERT_EQUAL_UINT8(3U, target.weekday);
    TEST_ASSERT_EQUAL_UINT8(23U, target.hour);
    TEST_ASSERT_EQUAL_UINT8(59U, target.minute);
    TEST_ASSERT_EQUAL_UINT8(42U, target.second);

    current = (clock_time_t){.year = 2026U, .hour = 0U, .minute = 0U, .second = 30U};
    timing.frame = 32U;
    TEST_ASSERT_TRUE(pager_time_sync_adjust(PAGER_TIME_SYNC_PARTIAL, &timing, 1000U,
                                            &current, &target));
    TEST_ASSERT_EQUAL_UINT8(0U, target.hour);
    TEST_ASSERT_EQUAL_UINT8(0U, target.minute);
    TEST_ASSERT_EQUAL_UINT8(42U, target.second);
}

void test_full_sync_applies_hour_and_standard_time_flag(void)
{
    clock_time_t target;
    TEST_ASSERT_TRUE(pager_time_sync_adjust(PAGER_TIME_SYNC_FULL, &timing, 1000U,
                                            &current, &target));
    TEST_ASSERT_EQUAL_UINT8(3U, target.hour);
    TEST_ASSERT_EQUAL_UINT8(59U, target.minute);
    TEST_ASSERT_EQUAL_UINT8(42U, target.second);
    TEST_ASSERT_EQUAL_UINT8(10U, target.day);

    timing.standard_time = false;
    TEST_ASSERT_TRUE(pager_time_sync_adjust(PAGER_TIME_SYNC_FULL, &timing, 1000U,
                                            &current, &target));
    TEST_ASSERT_EQUAL_UINT8(4U, target.hour);
}

void test_sync_rejects_stale_chased_and_small_adjustments(void)
{
    clock_time_t target;
    TEST_ASSERT_FALSE(pager_time_sync_adjust(PAGER_TIME_SYNC_OFF, &timing, 1000U,
                                             &current, &target));
    TEST_ASSERT_FALSE(pager_time_sync_adjust(PAGER_TIME_SYNC_PARTIAL, &timing, 6001U,
                                             &current, &target));
    timing.chase = true;
    TEST_ASSERT_FALSE(pager_time_sync_adjust(PAGER_TIME_SYNC_PARTIAL, &timing, 1000U,
                                             &current, &target));
    timing.chase = false;
    current.minute = 59U;
    current.second = 42U;
    TEST_ASSERT_FALSE(pager_time_sync_adjust(PAGER_TIME_SYNC_PARTIAL, &timing, 1000U,
                                             &current, &target));
}

void test_full_sync_requires_clock_metadata_but_partial_does_not(void)
{
    clock_time_t target;
    timing.clock_valid = false;
    TEST_ASSERT_FALSE(pager_time_sync_adjust(PAGER_TIME_SYNC_FULL, &timing, 1000U,
                                             &current, &target));
    TEST_ASSERT_TRUE(pager_time_sync_adjust(PAGER_TIME_SYNC_PARTIAL, &timing, 1000U,
                                            &current, &target));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_partial_sync_preserves_small_adjustments_and_date_carry);
    RUN_TEST(test_full_sync_applies_hour_and_standard_time_flag);
    RUN_TEST(test_sync_rejects_stale_chased_and_small_adjustments);
    RUN_TEST(test_full_sync_requires_clock_metadata_but_partial_does_not);
    return UNITY_END();
}
