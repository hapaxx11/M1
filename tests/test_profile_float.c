/* See COPYING.txt for license details. */

#include "unity.h"
#include "profile_float.h"

void setUp(void) {}
void tearDown(void) {}

void test_profile_float_accepts_decimal_and_exponent_forms(void)
{
	float value = 0.0f;
	TEST_ASSERT_TRUE(profile_float_parse("0.33", &value));
	TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.33f, value);
	TEST_ASSERT_TRUE(profile_float_parse("12.3456", &value));
	TEST_ASSERT_FLOAT_WITHIN(0.0001f, 12.345f, value);
	TEST_ASSERT_TRUE(profile_float_parse("-0.3399", &value));
	TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.339f, value);
	TEST_ASSERT_TRUE(profile_float_parse(" .5", &value));
	TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.5f, value);
	TEST_ASSERT_TRUE(profile_float_parse("1.", &value));
	TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, value);
	TEST_ASSERT_TRUE(profile_float_parse("1e2", &value));
	TEST_ASSERT_FLOAT_WITHIN(0.0001f, 100.0f, value);
	TEST_ASSERT_TRUE(profile_float_parse("+2.5E-1", &value));
	TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.25f, value);
	TEST_ASSERT_TRUE(profile_float_parse("0.0009", &value));
	TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, value);
}

void test_profile_float_rejects_malformed_and_out_of_range_input(void)
{
	float value = 7.0f;
	const char *invalid[] = {
		"", " ", ".", "+", "abc", "1.2x", "1.2 ", "1.2.3",
		"1e", "1e+", "1e1000", "1e100", "nan", "inf",
	};
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		TEST_ASSERT_FALSE_MESSAGE(profile_float_parse(invalid[i], &value), invalid[i]);
		TEST_ASSERT_EQUAL_FLOAT(7.0f, value);
	}
	TEST_ASSERT_FALSE(profile_float_parse(NULL, &value));
	TEST_ASSERT_FALSE(profile_float_parse("1.0", NULL));
}

int main(void)
{
	UNITY_BEGIN();
	RUN_TEST(test_profile_float_accepts_decimal_and_exponent_forms);
	RUN_TEST(test_profile_float_rejects_malformed_and_out_of_range_input);
	return UNITY_END();
}
