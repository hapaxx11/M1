/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_receiver_hopper.h"

static const uint32_t frequencies[] = {
    315000000UL, 433920000UL, 868350000UL,
};

void setUp(void) {}
void tearDown(void) {}

void test_default_is_enabled_on_first_regional_frequency(void)
{
    SubGhzReceiverHopper hopper;
    subghz_receiver_hopper_init(&hopper);
    TEST_ASSERT_TRUE(hopper.enabled);
    TEST_ASSERT_EQUAL_UINT8(0U, hopper.index);
    TEST_ASSERT_EQUAL_UINT32(frequencies[0],
        subghz_receiver_hopper_frequency(&hopper, frequencies, 3U, 433920000UL));
}

void test_next_wraps_and_disabled_mode_uses_fixed_frequency(void)
{
    SubGhzReceiverHopper hopper;
    subghz_receiver_hopper_init(&hopper);
    TEST_ASSERT_TRUE(subghz_receiver_hopper_next(&hopper, 3U));
    TEST_ASSERT_EQUAL_UINT32(frequencies[1],
        subghz_receiver_hopper_frequency(&hopper, frequencies, 3U, 0U));
    TEST_ASSERT_TRUE(subghz_receiver_hopper_next(&hopper, 3U));
    TEST_ASSERT_TRUE(subghz_receiver_hopper_next(&hopper, 3U));
    TEST_ASSERT_EQUAL_UINT8(0U, hopper.index);

    hopper.enabled = false;
    TEST_ASSERT_FALSE(subghz_receiver_hopper_next(&hopper, 3U));
    TEST_ASSERT_EQUAL_UINT32(433920000UL,
        subghz_receiver_hopper_frequency(&hopper, frequencies, 3U, 433920000UL));
}

void test_select_frequency_starts_at_preferred_channel(void)
{
    SubGhzReceiverHopper hopper;
    subghz_receiver_hopper_init(&hopper);

    subghz_receiver_hopper_select_frequency(&hopper, frequencies, 3U, 433920000UL);
    TEST_ASSERT_EQUAL_UINT8(1U, hopper.index);
    TEST_ASSERT_EQUAL_UINT32(433920000UL,
        subghz_receiver_hopper_frequency(&hopper, frequencies, 3U, 0U));

    subghz_receiver_hopper_select_frequency(&hopper, frequencies, 3U, 915000000UL);
    TEST_ASSERT_EQUAL_UINT8(0U, hopper.index);
}

void test_invalid_tables_fall_back_without_advancing(void)
{
    SubGhzReceiverHopper hopper;
    subghz_receiver_hopper_init(&hopper);
    TEST_ASSERT_EQUAL_UINT32(433920000UL,
        subghz_receiver_hopper_frequency(&hopper, NULL, 3U, 433920000UL));
    TEST_ASSERT_EQUAL_UINT32(433920000UL,
        subghz_receiver_hopper_frequency(&hopper, frequencies, 0U, 433920000UL));
    TEST_ASSERT_FALSE(subghz_receiver_hopper_next(&hopper, 0U));
    TEST_ASSERT_EQUAL_UINT8(0U, hopper.index);
    TEST_ASSERT_FALSE(subghz_receiver_hopper_next(NULL, 3U));
    TEST_ASSERT_EQUAL_UINT32(433920000UL,
        subghz_receiver_hopper_frequency(NULL, frequencies, 3U, 433920000UL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_default_is_enabled_on_first_regional_frequency);
    RUN_TEST(test_next_wraps_and_disabled_mode_uses_fixed_frequency);
    RUN_TEST(test_select_frequency_starts_at_preferred_channel);
    RUN_TEST(test_invalid_tables_fall_back_without_advancing);
    return UNITY_END();
}
