/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "lfrfid.h"
#include "lfrfid_protocol_hid_generic.h"
#include "lfrfid_bit_lib.h"

static Encoded_Data_t s_wave[ENCODED_DATA_MAX];
static LFRFIDProgram s_program;

void setUp(void)
{
    memset(&lfrfid_tag_info, 0, sizeof(lfrfid_tag_info));
    memset(&s_program, 0, sizeof(s_program));
    memset(s_wave, 0, sizeof(s_wave));
    lfrfid_encoded_data.data = s_wave;
    lfrfid_encoded_data.length = 0;
    lfrfid_program = &s_program;
    protocol_hid_generic.decoder.begin(NULL);
}

void tearDown(void) {}

static void build_reference_frame(uint8_t frame[HID_GENERIC_ENCODED_SIZE])
{
    static const uint8_t credential[HID_GENERIC_DECODED_SIZE] = {
        0x01, 0x23, 0x45, 0x67, 0x89, 0xA0,
    };
    memset(frame, 0, HID_GENERIC_ENCODED_SIZE);
    frame[0] = HID_GENERIC_PREAMBLE;
    frame[HID_GENERIC_ENCODED_SIZE - 1] = HID_GENERIC_PREAMBLE;
    for(size_t bit = 0; bit < 44; bit++) {
        bool value = bl_get_bit(credential, bit);
        bl_set_bit(frame, 8 + bit * 2, value);
        bl_set_bit(frame, 8 + bit * 2 + 1, !value);
    }
}

static size_t frame_events(const uint8_t *frame, lfrfid_evt_t *events, size_t capacity)
{
    size_t count = 0;
    for(size_t bit = 0; bit < 104; bit++) {
        bool value = bl_get_bit(frame, bit);
        size_t periods = value ? 5 : 6;
        uint16_t half = value ? 40 : 32;
        for(size_t period = 0; period < periods; period++) {
            for(size_t edge = 0; edge < 2; edge++) {
                if(count >= capacity) return count;
                events[count].t_us = half;
                events[count].edge = (count & 1) ? LFRFID_EDGE_FALL : LFRFID_EDGE_RISE;
                count++;
            }
        }
    }
    return count;
}

void test_hid_flipper_waveform_decodes_44_bits(void)
{
    static const uint8_t expected[HID_GENERIC_DECODED_SIZE] = {
        0x01, 0x23, 0x45, 0x67, 0x89, 0xA0,
    };
    uint8_t frame[HID_GENERIC_ENCODED_SIZE];
    lfrfid_evt_t events[1300];
    build_reference_frame(frame);
    size_t count = frame_events(frame, events, 1300);

    TEST_ASSERT_TRUE(protocol_hid_generic.decoder.execute(events, count));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, protocol_hid_generic.get_data(NULL), sizeof(expected));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, sizeof(expected));
}

void test_hid_rejects_invalid_manchester_pair(void)
{
    uint8_t frame[HID_GENERIC_ENCODED_SIZE];
    lfrfid_evt_t events[1300];
    build_reference_frame(frame);
    bl_set_bit(frame, 16, false);
    bl_set_bit(frame, 17, false);
    size_t count = frame_events(frame, events, 1300);
    TEST_ASSERT_FALSE(protocol_hid_generic.decoder.execute(events, count));
}

void test_hid_saved_credential_is_canonical_source(void)
{
    static const uint8_t expected[HID_GENERIC_DECODED_SIZE] = {
        0x01, 0x23, 0x45, 0x67, 0x89, 0xA0,
    };
    memcpy(lfrfid_tag_info.uid, expected, sizeof(expected));

    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, protocol_hid_generic.get_data(NULL), sizeof(expected));
}

void test_hid_saved_credential_emulates_one_frame_and_writes(void)
{
    static const uint8_t expected[HID_GENERIC_DECODED_SIZE] = {
        0x01, 0x23, 0x45, 0x67, 0x89, 0xA0,
    };
    uint8_t frame[HID_GENERIC_ENCODED_SIZE];
    uint16_t expected_steps = 0;
    memcpy(lfrfid_tag_info.uid, expected, sizeof(expected));
    build_reference_frame(frame);
    for(size_t bit = 0; bit < 96; bit++) expected_steps += bl_get_bit(frame, bit) ? 10 : 12;

    TEST_ASSERT_NOT_NULL(protocol_hid_generic.encoder.begin);
    TEST_ASSERT_TRUE(protocol_hid_generic.encoder.begin(&lfrfid_tag_info));
    TEST_ASSERT_EQUAL_UINT16(expected_steps, lfrfid_encoded_data.length);

    TEST_ASSERT_NOT_NULL(protocol_hid_generic.write.begin);
    protocol_hid_generic.write.begin(&lfrfid_tag_info, &s_program);
    TEST_ASSERT_EQUAL_UINT32(4, s_program.t5577.max_blocks);
    TEST_ASSERT_EQUAL_HEX32(HID_GENERIC_PREAMBLE, s_program.t5577.block_data[1] >> 24);
}

void test_hid_uses_flipper_protocol_name(void)
{
    TEST_ASSERT_EQUAL_STRING("HIDProx", protocol_hid_generic.name);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_hid_flipper_waveform_decodes_44_bits);
    RUN_TEST(test_hid_rejects_invalid_manchester_pair);
    RUN_TEST(test_hid_saved_credential_is_canonical_source);
    RUN_TEST(test_hid_saved_credential_emulates_one_frame_and_writes);
    RUN_TEST(test_hid_uses_flipper_protocol_name);
    return UNITY_END();
}
