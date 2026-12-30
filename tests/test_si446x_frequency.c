/* See COPYING.txt for license details. */

#include "unity.h"
#include "si446x_frequency.h"

void setUp(void) {}
void tearDown(void) {}

static void check_frequency(uint32_t frequency, uint8_t band, uint8_t inte, uint32_t frac)
{
    Si446xFrequencyWords words = {0};
    si446x_frequency_words(frequency, &words);
    TEST_ASSERT_EQUAL_HEX8(band, words.clkgen_band);
    TEST_ASSERT_EQUAL_HEX8(inte, words.inte);
    TEST_ASSERT_EQUAL_HEX32(frac, words.frac);
}

void test_register_words_match_previous_float_calculation(void)
{
    check_frequency(300000000UL, 0x0B, 0x37, 0xA0000);
    check_frequency(340000000UL, 0x09, 0x34, 0x90000);
    check_frequency(420000000UL, 0x0A, 0x33, 0xC0000);
    check_frequency(433920000UL, 0x0A, 0x35, 0x9EB85);
    check_frequency(850000000UL, 0x08, 0x34, 0x90000);
    check_frequency(915000000UL, 0x08, 0x38, 0x98000);
    check_frequency(932000000UL, 0x08, 0x39, 0xA0000);
}

void test_null_output_is_ignored(void)
{
    si446x_frequency_words(433920000UL, NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_register_words_match_previous_float_calculation);
    RUN_TEST(test_null_output_is_ignored);
    return UNITY_END();
}
