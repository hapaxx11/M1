/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_listener.h"
#include "picopass_listener_blocks.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_listener_routes_only_t2t_personas_to_direct_loop(void)
{
    TEST_ASSERT_TRUE(nfc_listener_uses_t2t_direct_loop(EMU_PERSONA_T2T));
    TEST_ASSERT_TRUE(nfc_listener_uses_t2t_direct_loop(EMU_PERSONA_RAW));
    TEST_ASSERT_FALSE(nfc_listener_uses_t2t_direct_loop(EMU_PERSONA_MFC));
    TEST_ASSERT_FALSE(nfc_listener_uses_t2t_direct_loop(EMU_PERSONA_T4T));
}

void test_readcheck_key_blocks_are_scrubbed_without_losing_other_data(void)
{
    PicopassBlock blocks[PICOPASS_AIA_BLOCK + 1U];
    memset(blocks, 0x5A, sizeof(blocks));
    picopass_listener_scrub_key_blocks(blocks, PICOPASS_AIA_BLOCK + 1U);

    const uint8_t ff[PICOPASS_BLOCK_LEN] = {
        0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(ff, blocks[PICOPASS_KD_BLOCK].data,
                                  PICOPASS_BLOCK_LEN);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(ff, blocks[PICOPASS_KC_BLOCK].data,
                                  PICOPASS_BLOCK_LEN);
    TEST_ASSERT_EQUAL_HEX8(0x5A, blocks[PICOPASS_CSN_BLOCK].data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x5A, blocks[PICOPASS_AIA_BLOCK].data[0]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_listener_routes_only_t2t_personas_to_direct_loop);
    RUN_TEST(test_readcheck_key_blocks_are_scrubbed_without_losing_other_data);
    return UNITY_END();
}
