/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "lfrfid.h"
#include "lfrfid_protocol_fdx_a.h"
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
    protocol_fdx_a.decoder.begin(NULL);
}

void tearDown(void) {}

static void build_reference_frame(uint8_t frame[FDX_A_ENCODED_SIZE])
{
    static const uint8_t credential[FDX_A_DECODED_SIZE] = {0x03, 0x0C, 0x30, 0xC0, 0x00};
    memset(frame, 0, FDX_A_ENCODED_SIZE);
    frame[0] = 0x55;
    frame[1] = 0x1D;
    frame[12] = 0x55;
    frame[13] = 0x1D;
    for(size_t bit = 0; bit < 40; bit++) {
        bool value = bl_get_bit(credential, bit);
        bl_set_bit(frame, 16 + bit * 2, value);
        bl_set_bit(frame, 16 + bit * 2 + 1, !value);
    }
}

static size_t frame_events(const uint8_t *frame, lfrfid_evt_t *events, size_t capacity)
{
    size_t count = 0;
    for(size_t bit = 0; bit < 112; bit++) {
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

void test_fdxa_flipper_waveform_decodes_all_five_bytes(void)
{
    static const uint8_t expected[FDX_A_DECODED_SIZE] = {0x03, 0x0C, 0x30, 0xC0, 0x00};
    uint8_t frame[FDX_A_ENCODED_SIZE];
    lfrfid_evt_t events[1300];
    build_reference_frame(frame);
    size_t count = frame_events(frame, events, 1300);

    TEST_ASSERT_TRUE(protocol_fdx_a.decoder.execute(events, count));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, protocol_fdx_a.get_data(NULL), sizeof(expected));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, sizeof(expected));
}

void test_fdxa_bad_byte_parity_is_rejected(void)
{
    uint8_t frame[FDX_A_ENCODED_SIZE];
    lfrfid_evt_t events[1300];
    build_reference_frame(frame);
    bl_set_bit(frame, 16, !bl_get_bit(frame, 16));
    bl_set_bit(frame, 17, !bl_get_bit(frame, 17));
    size_t count = frame_events(frame, events, 1300);

    TEST_ASSERT_FALSE(protocol_fdx_a.decoder.execute(events, count));
}

void test_fdxa_saved_payload_emulates_and_writes(void)
{
    static const uint8_t expected[FDX_A_DECODED_SIZE] = {0x03, 0x0C, 0x30, 0xC0, 0x00};
    uint8_t frame[FDX_A_ENCODED_SIZE];
    uint16_t expected_steps = 0;
    memcpy(lfrfid_tag_info.uid, expected, sizeof(expected));
    build_reference_frame(frame);
    for(size_t bit = 0; bit < 96; bit++) expected_steps += bl_get_bit(frame, bit) ? 10 : 12;

    TEST_ASSERT_NOT_NULL(protocol_fdx_a.encoder.begin);
    TEST_ASSERT_TRUE(protocol_fdx_a.encoder.begin(&lfrfid_tag_info));
    TEST_ASSERT_EQUAL_UINT16(expected_steps, lfrfid_encoded_data.length);

    TEST_ASSERT_NOT_NULL(protocol_fdx_a.write.begin);
    protocol_fdx_a.write.begin(&lfrfid_tag_info, &s_program);
    TEST_ASSERT_EQUAL_UINT32(4, s_program.t5577.max_blocks);
    uint32_t expected_word = ((uint32_t)frame[0] << 24) | ((uint32_t)frame[1] << 16) |
                             ((uint32_t)frame[2] << 8) | frame[3];
    TEST_ASSERT_EQUAL_HEX32(expected_word, s_program.t5577.block_data[1]);
}

void test_fdxa_saved_payload_parity_is_normalized(void)
{
    static const uint8_t odd_parity[FDX_A_DECODED_SIZE] = {0x01, 0x02, 0x04, 0x08, 0x10};
    static const uint8_t normalized[FDX_A_DECODED_SIZE] = {0x81, 0x82, 0x84, 0x88, 0x90};
    memcpy(lfrfid_tag_info.uid, odd_parity, sizeof(odd_parity));

    TEST_ASSERT_NOT_NULL(protocol_fdx_a.encoder.begin);
    TEST_ASSERT_TRUE(protocol_fdx_a.encoder.begin(&lfrfid_tag_info));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(normalized, protocol_fdx_a.get_data(NULL), sizeof(normalized));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_fdxa_flipper_waveform_decodes_all_five_bytes);
    RUN_TEST(test_fdxa_bad_byte_parity_is_rejected);
    RUN_TEST(test_fdxa_saved_payload_emulates_and_writes);
    RUN_TEST(test_fdxa_saved_payload_parity_is_normalized);
    return UNITY_END();
}
