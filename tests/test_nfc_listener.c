/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_listener.h"

void setUp(void) {}
void tearDown(void) {}

void test_listener_routes_only_t2t_personas_to_direct_loop(void)
{
    TEST_ASSERT_TRUE(nfc_listener_uses_t2t_direct_loop(EMU_PERSONA_T2T));
    TEST_ASSERT_TRUE(nfc_listener_uses_t2t_direct_loop(EMU_PERSONA_RAW));
    TEST_ASSERT_FALSE(nfc_listener_uses_t2t_direct_loop(EMU_PERSONA_MFC));
    TEST_ASSERT_FALSE(nfc_listener_uses_t2t_direct_loop(EMU_PERSONA_T4T));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_listener_routes_only_t2t_personas_to_direct_loop);
    return UNITY_END();
}
