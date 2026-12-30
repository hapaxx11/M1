/* See COPYING.txt for license details. */

#include "unity.h"
#include "cli_abort.h"

void setUp(void) { cli_abort_clear(); }
void tearDown(void) { cli_abort_clear(); }

void test_only_etx_requests_abort(void)
{
    cli_abort_set_from_isr('x');
    TEST_ASSERT_FALSE(cli_abort_take());
    cli_abort_set_from_isr(0x03);
    TEST_ASSERT_TRUE(cli_abort_take());
    TEST_ASSERT_FALSE(cli_abort_take());
}

void test_clear_removes_stale_abort(void)
{
    cli_abort_set_from_isr(0x03);
    cli_abort_clear();
    TEST_ASSERT_FALSE(cli_abort_take());
}

void test_input_preserves_typed_line_and_excludes_etx(void)
{
    const uint8_t input[] = {'H', 'i', '\r', 0x03};
    cli_abort_input_from_isr(input, sizeof(input), false);
    TEST_ASSERT_EQUAL_INT('H', cli_abort_read());
    TEST_ASSERT_EQUAL_INT('i', cli_abort_read());
    TEST_ASSERT_EQUAL_INT('\r', cli_abort_read());
    TEST_ASSERT_EQUAL_INT(-1, cli_abort_read());
    TEST_ASSERT_TRUE(cli_abort_take());
}

void test_clear_discards_stale_input(void)
{
    const uint8_t input[] = {'o', 'l', 'd'};
    cli_abort_input_from_isr(input, sizeof(input), false);
    cli_abort_clear();
    TEST_ASSERT_EQUAL_INT(-1, cli_abort_read());
}

void test_rpc_frames_do_not_create_false_abort_or_input(void)
{
    const uint8_t frame[] = {0xAA, 0x60, 0x03, 0x02, 0x00, 'x', 0x03};
    cli_abort_input_from_isr(frame, sizeof(frame), true);
    TEST_ASSERT_FALSE(cli_abort_take());
    TEST_ASSERT_EQUAL_INT(-1, cli_abort_read());
}

void test_rpc_mode_accepts_single_etx_and_typed_lines(void)
{
    const uint8_t typed[] = {'T', 'y', 'p', 'e', 'd', '\r'};
    cli_abort_input_from_isr(typed, sizeof(typed), true);
    for (size_t i = 0; i < sizeof(typed); i++)
        TEST_ASSERT_EQUAL_INT(typed[i], cli_abort_read());
    TEST_ASSERT_EQUAL_INT(-1, cli_abort_read());

    const uint8_t etx = 0x03;
    cli_abort_input_from_isr(&etx, 1, true);
    TEST_ASSERT_TRUE(cli_abort_take());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_only_etx_requests_abort);
    RUN_TEST(test_clear_removes_stale_abort);
    RUN_TEST(test_input_preserves_typed_line_and_excludes_etx);
    RUN_TEST(test_clear_discards_stale_input);
    RUN_TEST(test_rpc_frames_do_not_create_false_abort_or_input);
    RUN_TEST(test_rpc_mode_accepts_single_etx_and_typed_lines);
    return UNITY_END();
}
