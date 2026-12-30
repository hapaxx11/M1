/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_listener.h"
#include "picopass_listener_blocks.h"
#include "nfc_classic_key.h"
#include "m1_settings.h"
#include "nfc_role.h"
#include "nfc_detect_reader.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_listener_preserves_all_rfal_uid_lengths(void)
{
    TEST_ASSERT_EQUAL_UINT8(4, nfc_listener_uid_bytes(4));
    TEST_ASSERT_EQUAL_UINT8(7, nfc_listener_uid_bytes(7));
    TEST_ASSERT_EQUAL_UINT8(10, nfc_listener_uid_bytes(10));
    TEST_ASSERT_EQUAL_UINT8(4, nfc_listener_uid_bytes(0));
    TEST_ASSERT_EQUAL_UINT8(4, nfc_listener_uid_bytes(8));
    TEST_ASSERT_EQUAL_UINT8(4, nfc_listener_uid_bytes(255));
    TEST_ASSERT_TRUE(nfc_listener_is_t4t_sak(0x20));
    TEST_ASSERT_TRUE(nfc_listener_is_t4t_sak(0x60));
    TEST_ASSERT_FALSE(nfc_listener_is_t4t_sak(0x40));
    TEST_ASSERT_FALSE(nfc_listener_is_t4t_sak(0x00));
    TEST_ASSERT_FALSE(nfc_listener_is_t4t_sak(0x08));
}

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

void test_show_keys_defaults_off_when_setting_is_absent(void)
{
    settings_set_show_key_blocks(true);
    TEST_ASSERT_FALSE(settings_show_key_blocks_load(NULL));
    TEST_ASSERT_FALSE(settings_show_key_blocks());

    settings_set_show_key_blocks(true);
    TEST_ASSERT_FALSE(settings_show_key_blocks_load("brightness=3\ndark_mode=1\n"));
    TEST_ASSERT_FALSE(settings_show_key_blocks());
}

void test_show_keys_load_accepts_only_boolean_values(void)
{
    TEST_ASSERT_TRUE(settings_show_key_blocks_load("show_keyblocks=0\n"));
    TEST_ASSERT_FALSE(settings_show_key_blocks());
    TEST_ASSERT_TRUE(settings_show_key_blocks_load("show_keyblocks=1\r\n"));
    TEST_ASSERT_TRUE(settings_show_key_blocks());

    const char *invalid[] = {
        "show_keyblocks=2\n",
        "show_keyblocks=-1\n",
        "show_keyblocks=1junk\n",
        "show_keyblocks=\n",
        "not_show_keyblocks=1\n",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
    {
        TEST_ASSERT_FALSE(settings_show_key_blocks_load(invalid[i]));
        TEST_ASSERT_FALSE(settings_show_key_blocks());
    }
}

void test_show_keys_save_load_round_trip_and_setter(void)
{
    char line[SETTINGS_SHOW_KEY_BLOCKS_LINE_SIZE];
    for (uint8_t value = 0; value <= 1; value++)
    {
        settings_set_show_key_blocks(value != 0);
        TEST_ASSERT_EQUAL(value != 0, settings_show_key_blocks());
        TEST_ASSERT_TRUE(settings_show_key_blocks_save(line, sizeof(line)));
        TEST_ASSERT_EQUAL_STRING(value ? "show_keyblocks=1\n" : "show_keyblocks=0\n", line);
        settings_set_show_key_blocks(value == 0);
        TEST_ASSERT_TRUE(settings_show_key_blocks_load(line));
        TEST_ASSERT_EQUAL(value != 0, settings_show_key_blocks());
    }

    char short_buf[SETTINGS_SHOW_KEY_BLOCKS_LINE_SIZE - 1U];
    TEST_ASSERT_FALSE(settings_show_key_blocks_save(short_buf, sizeof(short_buf)));
    TEST_ASSERT_FALSE(settings_show_key_blocks_save(NULL, 0));
}

void test_emulate_start_preserves_picopass_roles(void)
{
    TEST_ASSERT_EQUAL(NFC_ROLE_LISTENER, nfc_emulation_role_for_card(false));
    TEST_ASSERT_EQUAL(NFC_ROLE_PICOPASS_LISTENER, nfc_emulation_role_for_card(true));
    TEST_ASSERT_EQUAL(NFC_ROLE_LISTENER, nfc_emulate_start_role(NFC_ROLE_POLLER));
    TEST_ASSERT_EQUAL(NFC_ROLE_LISTENER, nfc_emulate_start_role(NFC_ROLE_LISTENER));
    TEST_ASSERT_EQUAL(NFC_ROLE_PICOPASS_LISTENER,
                      nfc_emulate_start_role(NFC_ROLE_PICOPASS_LISTENER));
    TEST_ASSERT_EQUAL(NFC_ROLE_PICOPASS_LOCLASS,
                      nfc_emulate_start_role(NFC_ROLE_PICOPASS_LOCLASS));
}

void test_detect_reader_uses_card_identity_not_dump_completion(void)
{
    TEST_ASSERT_FALSE(nfc_detect_reader_card_usable(false, false));
    TEST_ASSERT_FALSE(nfc_detect_reader_card_usable(false, true));
    TEST_ASSERT_FALSE(nfc_detect_reader_card_usable(true, false));
    TEST_ASSERT_TRUE(nfc_detect_reader_card_usable(true, true));
}

void test_mfc_listener_requires_key_unless_capturing_nonces(void)
{
    TEST_ASSERT_FALSE(nfc_mfc_listener_auth_permitted(false, false));
    TEST_ASSERT_TRUE(nfc_mfc_listener_auth_permitted(true, false));
    TEST_ASSERT_TRUE(nfc_mfc_listener_auth_permitted(false, true));
    TEST_ASSERT_TRUE(nfc_mfc_listener_auth_permitted(true, true));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_show_keys_defaults_off_when_setting_is_absent);
    RUN_TEST(test_show_keys_load_accepts_only_boolean_values);
    RUN_TEST(test_show_keys_save_load_round_trip_and_setter);
    RUN_TEST(test_key_blocks_can_be_revealed_when_enabled);
    RUN_TEST(test_classic_trailer_masking_preserves_access_bits_and_other_blocks);
    RUN_TEST(test_classic_key_validation_rejects_unknown_selected_bytes_only);
    RUN_TEST(test_classic_key_validation_uses_unit_validity_without_byte_map);
    RUN_TEST(test_listener_preserves_all_rfal_uid_lengths);
    RUN_TEST(test_listener_routes_only_t2t_personas_to_direct_loop);
    RUN_TEST(test_readcheck_key_blocks_are_scrubbed_without_losing_other_data);
    RUN_TEST(test_emulate_start_preserves_picopass_roles);
    RUN_TEST(test_detect_reader_uses_card_identity_not_dump_completion);
    RUN_TEST(test_mfc_listener_requires_key_unless_capturing_nonces);
    return UNITY_END();
}
