/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_t4t_listener.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static const uint8_t select_app[] = {
    0x00, 0xA4, 0x04, 0x00, 0x07, 0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01,
};
static const uint8_t select_cc[] = {0x00, 0xA4, 0x00, 0x00, 0x02, 0xE1, 0x03};
static const uint8_t select_ndef[] = {0x00, 0xA4, 0x00, 0x00, 0x02, 0xE1, 0x04};

static uint16_t call(nfc_t4t_listener_t *listener, const uint8_t *apdu,
                     uint16_t apdu_len, uint8_t *response, uint16_t size)
{
    return nfc_t4t_listener_handle(listener, apdu, apdu_len, response, size);
}

void test_t4t_selects_application_cc_and_ndef(void)
{
    nfc_t4t_listener_t listener;
    uint8_t data[16] = {0};
    uint8_t response[64];
    nfc_t4t_listener_init(&listener, data, 0, sizeof(data));
    TEST_ASSERT_EQUAL(2, call(&listener, select_app, sizeof(select_app), response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x90, response[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, response[1]);
    TEST_ASSERT_EQUAL(NFC_T4T_FILE_NONE, listener.selected);
    TEST_ASSERT_EQUAL(2, call(&listener, select_cc, sizeof(select_cc), response, sizeof(response)));
    TEST_ASSERT_EQUAL(NFC_T4T_FILE_CC, listener.selected);
    const uint8_t read_cc[] = {0x00, 0xB0, 0x00, 0x00, 0x07};
    TEST_ASSERT_EQUAL(9, call(&listener, read_cc, sizeof(read_cc), response, sizeof(response)));
    const uint8_t expected[] = {0x00, 0x0F, 0x20, 0x00, 0xFA, 0x00, 0x01, 0x90, 0x00};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, response, sizeof(expected));
    TEST_ASSERT_EQUAL(2, call(&listener, select_ndef, sizeof(select_ndef), response, sizeof(response)));
    TEST_ASSERT_EQUAL(NFC_T4T_FILE_NDEF, listener.selected);
}

void test_t4t_reads_nlen_and_data_with_partial_reads(void)
{
    uint8_t data[] = {0xD1, 0x01, 0x02, 0x54};
    nfc_t4t_listener_t listener;
    uint8_t response[32];
    nfc_t4t_listener_init(&listener, data, 4, 4);
    TEST_ASSERT_EQUAL(2, call(&listener, select_ndef, sizeof(select_ndef), response, sizeof(response)));
    const uint8_t read[] = {0x00, 0xB0, 0x00, 0x00, 0x04};
    TEST_ASSERT_EQUAL(6, call(&listener, read, sizeof(read), response, sizeof(response)));
    const uint8_t expected[] = {0x00, 0x04, 0xD1, 0x01, 0x90, 0x00};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, response, sizeof(expected));
}

void test_t4t_update_binary_extends_ndef_and_rejects_capacity_overflow(void)
{
    uint8_t data[4] = {0};
    nfc_t4t_listener_t listener;
    uint8_t response[16];
    nfc_t4t_listener_init(&listener, data, 0, sizeof(data));
    TEST_ASSERT_EQUAL(2, call(&listener, select_ndef, sizeof(select_ndef), response, sizeof(response)));
    const uint8_t update[] = {0x00, 0xD6, 0x00, 0x02, 0x02, 0xAA, 0x55};
    TEST_ASSERT_EQUAL(2, call(&listener, update, sizeof(update), response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x90, response[0]);
    TEST_ASSERT_EQUAL_HEX8(0xAA, data[0]);
    TEST_ASSERT_EQUAL_HEX8(0x55, data[1]);
    TEST_ASSERT_EQUAL(2, listener.ndef_len);
    const uint8_t overflow[] = {0x00, 0xD6, 0x00, 0x06, 0x01, 0xFF};
    TEST_ASSERT_EQUAL(2, call(&listener, overflow, sizeof(overflow), response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x6A, response[0]);
    TEST_ASSERT_EQUAL_HEX8(0x84, response[1]);
    const uint8_t nlen_write[] = {0x00, 0xD6, 0x00, 0x00, 0x01, 0xFF};
    TEST_ASSERT_EQUAL(2, call(&listener, nlen_write, sizeof(nlen_write), response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x6B, response[0]);
}

void test_t4t_rejects_unknown_files_bad_lengths_and_missing_selection(void)
{
    nfc_t4t_listener_t listener;
    uint8_t data[4];
    uint8_t response[8];
    nfc_t4t_listener_init(&listener, data, 0, sizeof(data));
    const uint8_t read[] = {0x00, 0xB0, 0x00, 0x00, 0x01};
    TEST_ASSERT_EQUAL(2, call(&listener, read, sizeof(read), response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x6A, response[0]);
    TEST_ASSERT_EQUAL_HEX8(0x82, response[1]);
    const uint8_t bad_select[] = {0x00, 0xA4, 0x00, 0x00, 0x02, 0xE1};
    TEST_ASSERT_EQUAL(2, call(&listener, bad_select, sizeof(bad_select), response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x67, response[0]);
    const uint8_t unknown_ins[] = {0x00, 0xFF, 0x00, 0x00};
    TEST_ASSERT_EQUAL(2, call(&listener, unknown_ins, sizeof(unknown_ins), response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x6D, response[0]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_t4t_selects_application_cc_and_ndef);
    RUN_TEST(test_t4t_reads_nlen_and_data_with_partial_reads);
    RUN_TEST(test_t4t_update_binary_extends_ndef_and_rejects_capacity_overflow);
    RUN_TEST(test_t4t_rejects_unknown_files_bad_lengths_and_missing_selection);
    return UNITY_END();
}
