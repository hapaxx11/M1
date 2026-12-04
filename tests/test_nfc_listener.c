/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_listener.h"
#include "picopass_listener_blocks.h"
#include "nfc_classic_key.h"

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

void test_classic_key_validation_rejects_unknown_selected_bytes_only(void)
{
    uint8_t data[64] = {0};
    uint8_t byte_valid[8] = {0};
    for (uint8_t i = 0; i < 16U; i++)
        byte_valid[i >> 3] |= (uint8_t)(1U << (i & 7U));
    for (uint8_t i = 48U; i < 58U; i++)
        byte_valid[i >> 3] |= (uint8_t)(1U << (i & 7U));
    nfc_dump_meta_t dump = {
        .unit_size = 16,
        .unit_count = 4,
        .data = data,
        .byte_valid_bits = byte_valid,
        .has_dump = true,
    };

    TEST_ASSERT_TRUE(nfc_classic_key_bytes_valid(&dump, 3, true));
    TEST_ASSERT_FALSE(nfc_classic_key_bytes_valid(&dump, 3, false));
    byte_valid[48U >> 3] &= (uint8_t)~(1U << (48U & 7U));
    TEST_ASSERT_FALSE(nfc_classic_key_bytes_valid(&dump, 3, true));
}

void test_classic_key_validation_uses_unit_validity_without_byte_map(void)
{
    uint8_t data[64] = {0};
    uint8_t unit_valid[1] = {0x08};
    nfc_dump_meta_t dump = {
        .unit_size = 16,
        .unit_count = 4,
        .data = data,
        .valid_bits = unit_valid,
        .has_dump = true,
    };
    TEST_ASSERT_TRUE(nfc_classic_key_bytes_valid(&dump, 3, true));
    TEST_ASSERT_TRUE(nfc_classic_key_bytes_valid(&dump, 3, false));
    unit_valid[0] = 0;
    TEST_ASSERT_FALSE(nfc_classic_key_bytes_valid(&dump, 3, true));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_classic_key_validation_rejects_unknown_selected_bytes_only);
    RUN_TEST(test_classic_key_validation_uses_unit_validity_without_byte_map);
    RUN_TEST(test_listener_routes_only_t2t_personas_to_direct_loop);
    RUN_TEST(test_readcheck_key_blocks_are_scrubbed_without_losing_other_data);
    return UNITY_END();
}
