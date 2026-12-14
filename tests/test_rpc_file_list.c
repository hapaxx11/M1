/* See COPYING.txt for license details. */

#include "unity.h"

#include "m1_rpc_file_list.h"

void setUp(void) {}
void tearDown(void) {}

void test_filtered_listing_skips_hidden_and_system_entries(void)
{
    TEST_ASSERT_TRUE(m1_rpc_file_list_should_skip_hidden_system(false, true));
    TEST_ASSERT_FALSE(m1_rpc_file_list_should_skip_hidden_system(false, false));
}

void test_unfiltered_listing_includes_hidden_and_system_entries(void)
{
    TEST_ASSERT_FALSE(m1_rpc_file_list_should_skip_hidden_system(true, true));
    TEST_ASSERT_FALSE(m1_rpc_file_list_should_skip_hidden_system(true, false));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_filtered_listing_skips_hidden_and_system_entries);
    RUN_TEST(test_unfiltered_listing_includes_hidden_and_system_entries);
    return UNITY_END();
}
