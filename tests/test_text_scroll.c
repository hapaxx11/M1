/* See COPYING.txt for license details. */

#include "unity.h"
#include "text_scroll.h"

#include <string.h>

static size_t character_width(const char *text, void *context)
{
    (void)context;
    return strlen(text);
}

void setUp(void)
{
    text_scroll_load(NULL);
}

void tearDown(void) {}

void test_marquee_defaults_on_without_saved_setting(void)
{
    TEST_ASSERT_TRUE(text_scroll_marquee());
}

void test_setting_loads_both_modes_at_line_boundaries(void)
{
    TEST_ASSERT_TRUE(text_scroll_load("brightness=2\ntext_scroll=0\n"));
    TEST_ASSERT_FALSE(text_scroll_marquee());
    TEST_ASSERT_TRUE(text_scroll_load("text_scroll=1\r\nbrightness=2\n"));
    TEST_ASSERT_TRUE(text_scroll_marquee());
}

void test_missing_or_invalid_setting_restores_default(void)
{
    text_scroll_set_marquee(false);
    TEST_ASSERT_FALSE(text_scroll_load("other_text_scroll=0\n"));
    TEST_ASSERT_TRUE(text_scroll_marquee());
    text_scroll_set_marquee(false);
    TEST_ASSERT_FALSE(text_scroll_load("text_scroll=2\n"));
    TEST_ASSERT_TRUE(text_scroll_marquee());
}

void test_setting_save_round_trip_and_buffer_guard(void)
{
    char buf[SETTINGS_TEXT_SCROLL_LINE_SIZE];
    text_scroll_set_marquee(false);
    TEST_ASSERT_TRUE(text_scroll_save(buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("text_scroll=0\n", buf);
    TEST_ASSERT_TRUE(text_scroll_load(buf));
    TEST_ASSERT_FALSE(text_scroll_marquee());
    TEST_ASSERT_FALSE(text_scroll_save(buf, sizeof(buf) - 1U));
    TEST_ASSERT_FALSE(text_scroll_save(NULL, 0));
}

void test_short_text_never_scrolls(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, text_scroll_offset(99, 0, true));
    TEST_ASSERT_EQUAL_UINT32(0, text_scroll_offset(99, 0, false));
}

void test_hidden_offset_exposes_the_real_filename_suffix(void)
{
    const char *name = "common_prefix_variant_with_unique_tail.sub";
    const size_t viewport = 12;
    size_t hidden = text_scroll_hidden(name, viewport, character_width, NULL);

    TEST_ASSERT_TRUE(hidden > 0);
    TEST_ASSERT_TRUE(strlen(&name[hidden]) <= viewport);
    TEST_ASSERT_TRUE(strlen(&name[hidden - 1]) > viewport);
    TEST_ASSERT_EQUAL_STRING(&name[hidden],
                             &name[text_scroll_offset(hidden, hidden, true)]);
    TEST_ASSERT_EQUAL_STRING(&name[hidden],
                             &name[text_scroll_offset(hidden, hidden, false)]);
    TEST_ASSERT_EQUAL_UINT32(0, text_scroll_hidden(NULL, viewport, character_width, NULL));
    TEST_ASSERT_EQUAL_UINT32(0, text_scroll_hidden(name, viewport, NULL, NULL));
}

void test_marquee_reaches_tail_pauses_and_reverses(void)
{
    const size_t expected[] = {0, 1, 2, 3, 3, 3, 3, 2, 1, 0, 0, 0};
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++)
        TEST_ASSERT_EQUAL_UINT32(expected[i], text_scroll_offset(i, 3, true));
    TEST_ASSERT_EQUAL_UINT32(0, text_scroll_offset(12, 3, true));
}

void test_standard_cycles_forward_and_reveals_tail(void)
{
    const size_t expected[] = {0, 1, 2, 3, 4, 5};
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++)
        TEST_ASSERT_EQUAL_UINT32(expected[i], text_scroll_offset(i, 3, false));
    TEST_ASSERT_EQUAL_UINT32(0, text_scroll_offset(6, 3, false));
}

void test_large_position_wraps_without_overflow(void)
{
    TEST_ASSERT_EQUAL_UINT32(text_scroll_offset(0, 3, true),
                             text_scroll_offset(12, 3, true));
    TEST_ASSERT_EQUAL_UINT32(text_scroll_offset(1, 3, false),
                             text_scroll_offset(7, 3, false));
}

void test_value_position_keeps_full_mode_names_and_arrows_in_bounds(void)
{
    const uint8_t area = 122;
    const uint8_t standard_width = 40;
    const uint8_t marquee_width = 35;
    const uint8_t label_width = 60;
    uint8_t x = text_scroll_value_x(area, standard_width);

    TEST_ASSERT_EQUAL_UINT8(74, x);
    TEST_ASSERT_TRUE(4 + label_width < x - 6);
    TEST_ASSERT_TRUE(x + standard_width + 2 + 6 <= area);
    x = text_scroll_value_x(area, marquee_width);
    TEST_ASSERT_EQUAL_UINT8(79, x);
    TEST_ASSERT_TRUE(x + marquee_width + 2 + 6 <= area);
    TEST_ASSERT_EQUAL_UINT8(4, text_scroll_value_x(20, 18));
}

void test_crowded_config_rows_use_compact_font_before_arrows_overflow(void)
{
    TEST_ASSERT_FALSE(text_scroll_compact_row(122, 60, 35));
    TEST_ASSERT_TRUE(text_scroll_compact_row(122, 66, 47));
    TEST_ASSERT_FALSE(text_scroll_compact_row(122, 40, 20));
    TEST_ASSERT_TRUE(text_scroll_compact_row(58, 40, 20));
}

void test_timed_advance_uses_momentum_interval(void)
{
    TEST_ASSERT_EQUAL_UINT32(7, text_scroll_advance(7, TEXT_SCROLL_INTERVAL_MS - 1U));
    TEST_ASSERT_EQUAL_UINT32(8, text_scroll_advance(7, TEXT_SCROLL_INTERVAL_MS));
    TEST_ASSERT_EQUAL_UINT32(10, text_scroll_advance(7, TEXT_SCROLL_INTERVAL_MS * 3U + 20U));
    TEST_ASSERT_EQUAL_UINT32(0, text_scroll_advance(UINT32_MAX, TEXT_SCROLL_INTERVAL_MS));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_marquee_defaults_on_without_saved_setting);
    RUN_TEST(test_setting_loads_both_modes_at_line_boundaries);
    RUN_TEST(test_missing_or_invalid_setting_restores_default);
    RUN_TEST(test_setting_save_round_trip_and_buffer_guard);
    RUN_TEST(test_short_text_never_scrolls);
    RUN_TEST(test_hidden_offset_exposes_the_real_filename_suffix);
    RUN_TEST(test_marquee_reaches_tail_pauses_and_reverses);
    RUN_TEST(test_standard_cycles_forward_and_reveals_tail);
    RUN_TEST(test_large_position_wraps_without_overflow);
    RUN_TEST(test_value_position_keeps_full_mode_names_and_arrows_in_bounds);
    RUN_TEST(test_crowded_config_rows_use_compact_font_before_arrows_overflow);
    RUN_TEST(test_timed_advance_uses_momentum_interval);
    return UNITY_END();
}
