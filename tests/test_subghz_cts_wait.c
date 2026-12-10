/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_cts_wait.h"

static uint32_t s_calls;
static uint32_t s_ready_after;

static bool ready_after(void *context)
{
    (void)context;
    s_calls++;
    return s_calls >= s_ready_after;
}

void setUp(void)
{
    s_calls = 0;
    s_ready_after = 0;
}

void tearDown(void) {}

void test_cts_ready_immediately_stops_after_one_poll(void)
{
    s_ready_after = 1;
    TEST_ASSERT_EQUAL_UINT32(1, subghz_cts_wait(ready_after, 0));
    TEST_ASSERT_EQUAL_UINT32(1, s_calls);
}

void test_cts_ready_after_delay_stops_at_that_poll(void)
{
    s_ready_after = 17;
    TEST_ASSERT_EQUAL_UINT32(17, subghz_cts_wait(ready_after, 0));
    TEST_ASSERT_EQUAL_UINT32(17, s_calls);
}

void test_stuck_cts_returns_after_bounded_poll_count(void)
{
    s_ready_after = SUBGHZ_CTS_WAIT_MAX_POLLS + 1U;
    TEST_ASSERT_EQUAL_UINT32(SUBGHZ_CTS_WAIT_MAX_POLLS,
                             subghz_cts_wait(ready_after, 0));
    TEST_ASSERT_EQUAL_UINT32(SUBGHZ_CTS_WAIT_MAX_POLLS, s_calls);
}

void test_cts_ready_on_last_allowed_poll_is_detected(void)
{
    s_ready_after = SUBGHZ_CTS_WAIT_MAX_POLLS;
    TEST_ASSERT_EQUAL_UINT32(SUBGHZ_CTS_WAIT_MAX_POLLS,
                             subghz_cts_wait(ready_after, 0));
    TEST_ASSERT_EQUAL_UINT32(SUBGHZ_CTS_WAIT_MAX_POLLS, s_calls);
}

void test_missing_callback_does_not_poll(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, subghz_cts_wait(0, 0));
    TEST_ASSERT_EQUAL_UINT32(0, s_calls);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_cts_ready_immediately_stops_after_one_poll);
    RUN_TEST(test_cts_ready_after_delay_stops_at_that_poll);
    RUN_TEST(test_stuck_cts_returns_after_bounded_poll_count);
    RUN_TEST(test_cts_ready_on_last_allowed_poll_is_detected);
    RUN_TEST(test_missing_callback_does_not_poll);
    return UNITY_END();
}
