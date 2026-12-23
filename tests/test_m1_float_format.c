#include "unity.h"
#include "m1_float_format.h"

void setUp(void) { }
void tearDown(void) { }

void test_m1_float_to_string_formats_requested_precision(void)
{
    char text[16];

    m1_float_to_string(text, 12.3456f, 1);
    TEST_ASSERT_EQUAL_STRING("12.3", text);

    m1_float_to_string(text, 12.3456f, 2);
    TEST_ASSERT_EQUAL_STRING("12.34", text);

    m1_float_to_string(text, 12.3456f, 3);
    TEST_ASSERT_EQUAL_STRING("12.345", text);
}

void test_m1_float_to_string_preserves_existing_edge_behavior(void)
{
    char text[16];

    m1_float_to_string(text, 0.9999f, 3);
    TEST_ASSERT_EQUAL_STRING("0.999", text);

    m1_float_to_string(text, 7.0f, 0);
    TEST_ASSERT_EQUAL_STRING("7.0", text);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_m1_float_to_string_formats_requested_precision);
    RUN_TEST(test_m1_float_to_string_preserves_existing_edge_behavior);
    return UNITY_END();
}
