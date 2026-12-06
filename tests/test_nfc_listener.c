/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_listener.h"
#include "picopass_listener_blocks.h"
#include "nfc_classic_key.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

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
    picopass_listener_scrub_key_blocks(blocks, PICOPASS_AIA_BLOCK + 1U, false);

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

void test_key_blocks_can_be_revealed_when_enabled(void)
{
    PicopassBlock blocks[PICOPASS_AIA_BLOCK + 1U];
    memset(blocks, 0x5A, sizeof(blocks));
    picopass_listener_scrub_key_blocks(blocks, PICOPASS_AIA_BLOCK + 1U, true);

    for (size_t i = 0; i < sizeof(blocks); i++)
        TEST_ASSERT_EQUAL_HEX8(0x5A, ((uint8_t *)blocks)[i]);
}

void test_classic_trailer_masking_preserves_access_bits_and_other_blocks(void)
{
    uint8_t block[16];
    for (uint8_t i = 0; i < sizeof(block); i++) block[i] = i + 1U;
    nfc_classic_mask_trailer_keys(3, block, false);
    const uint8_t expected[16] = {0, 0, 0, 0, 0, 0, 7, 8, 9, 10, 0, 0, 0, 0, 0, 0};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, block, sizeof(block));

    for (uint8_t i = 0; i < sizeof(block); i++) block[i] = i + 1U;
    nfc_classic_mask_trailer_keys(3, block, true);
    const uint8_t original[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(original, block, sizeof(block));
    nfc_classic_mask_trailer_keys(2, block, false);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(original, block, sizeof(block));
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

void test_show_keys_setting_is_persistent_and_defaults_off(void)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/m1_csrc/m1_settings.c", M1_ROOT);
    FILE *fp = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL(fp);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_END));
    long size = ftell(fp);
    TEST_ASSERT_GREATER_THAN_INT(0, size);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_SET));
    char *text = malloc((size_t)size + 1U);
    TEST_ASSERT_NOT_NULL(text);
    TEST_ASSERT_EQUAL_size_t((size_t)size, fread(text, 1U, (size_t)size, fp));
    text[size] = '\0';
    fclose(fp);

    TEST_ASSERT_NOT_NULL(strstr(text, "static bool s_show_key_blocks = false;"));
    TEST_ASSERT_NOT_NULL(strstr(text, "s_show_key_blocks = false;"));
    TEST_ASSERT_NOT_NULL(strstr(text,
        "SETTINGS_WRITE(\"show_keyblocks=%d\\n\", s_show_key_blocks ? 1 : 0);"));
    TEST_ASSERT_NOT_NULL(strstr(text, "p = strstr(buf, \"show_keyblocks=\");"));
    TEST_ASSERT_NOT_NULL(strstr(text, "settings_set_show_key_blocks(val == 1);"));
    TEST_ASSERT_NOT_NULL(strstr(text, "case LCD_SET_SHOW_KEYS:"));
    TEST_ASSERT_NOT_NULL(strstr(text,
        "settings_set_show_key_blocks(!s_show_key_blocks);"));
    free(text);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_show_keys_setting_is_persistent_and_defaults_off);
    RUN_TEST(test_key_blocks_can_be_revealed_when_enabled);
    RUN_TEST(test_classic_trailer_masking_preserves_access_bits_and_other_blocks);
    RUN_TEST(test_classic_key_validation_rejects_unknown_selected_bytes_only);
    RUN_TEST(test_classic_key_validation_uses_unit_validity_without_byte_map);
    RUN_TEST(test_listener_routes_only_t2t_personas_to_direct_loop);
    RUN_TEST(test_readcheck_key_blocks_are_scrubbed_without_losing_other_data);
    return UNITY_END();
}
