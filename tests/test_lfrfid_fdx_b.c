/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "lfrfid.h"
#include "lfrfid_protocol_fdx_b.h"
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
    protocol_fdx_b.decoder.begin(NULL);
}

void tearDown(void) {}

static uint16_t reference_crc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0;
    for(size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for(uint8_t bit = 0; bit < 8; bit++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

static void set_field(uint8_t *data, size_t pos, uint8_t len, uint64_t value)
{
    for(uint8_t i = 0; i < len; i++) bl_set_bit(data, pos + i, (value >> i) & 1U);
}

static void build_reference_frame(uint8_t frame[FDX_B_ENCODED_SIZE], uint8_t payload[FDX_B_DECODED_SIZE])
{
    memset(frame, 0, FDX_B_ENCODED_SIZE);
    memset(payload, 0, FDX_B_DECODED_SIZE);
    set_field(payload, 0, 38, 1008);
    set_field(payload, 38, 10, 999);
    bl_set_bit(payload, 48, true);
    bl_set_bit(payload, 63, true);
    payload[8] = 0x12;
    payload[9] = 0x34;
    payload[10] = 0x56;

    bl_set_bit(frame, 0, true);
    bl_set_bit(frame, 128, true);
    for(size_t i = 0; i < 13; i++) {
        bl_set_bit(frame, 11 + 9 * i, true);
        if(i == 8 || i == 9) continue;
        size_t payload_byte = (i < 8) ? i : i - 2;
        bl_copy_bits(frame, 12 + 9 * i, 8, payload, payload_byte * 8);
    }
    uint16_t crc = reference_crc16(payload, 8);
    bl_copy_bits(frame, 84, 8, (uint8_t *)&crc, 8);
    bl_copy_bits(frame, 93, 8, (uint8_t *)&crc, 0);
}

static size_t frame_events(const uint8_t *frame, lfrfid_evt_t *events, size_t capacity)
{
    size_t count = 0;
    for(size_t bit = 0; bit < 144; bit++) {
        bool value = bl_get_bit(frame, bit);
        size_t pulses = value ? 1 : 2;
        for(size_t pulse = 0; pulse < pulses; pulse++) {
            if(count >= capacity) return count;
            events[count].t_us = value ? 256 : 128;
            events[count].edge = (count & 1) ? LFRFID_EDGE_FALL : LFRFID_EDGE_RISE;
            count++;
        }
    }
    return count;
}

void test_fdxb_flipper_frame_decodes_full_payload(void)
{
    uint8_t frame[FDX_B_ENCODED_SIZE];
    uint8_t expected[FDX_B_DECODED_SIZE];
    lfrfid_evt_t events[300];
    build_reference_frame(frame, expected);
    size_t count = frame_events(frame, events, 300);

    TEST_ASSERT_TRUE(protocol_fdx_b.decoder.execute(events, count));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, protocol_fdx_b.get_data(NULL), FDX_B_DECODED_SIZE);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, FDX_B_DECODED_SIZE);
    TEST_ASSERT_EQUAL_UINT16(32, lfrfid_tag_info.bitrate);
}

void test_fdxb_bad_crc_is_rejected(void)
{
    uint8_t frame[FDX_B_ENCODED_SIZE];
    uint8_t expected[FDX_B_DECODED_SIZE];
    uint8_t zeros[FDX_B_DECODED_SIZE] = {0};
    lfrfid_evt_t events[300];
    build_reference_frame(frame, expected);
    bl_set_bit(frame, 90, !bl_get_bit(frame, 90));
    size_t count = frame_events(frame, events, 300);

    TEST_ASSERT_FALSE(protocol_fdx_b.decoder.execute(events, count));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(zeros, lfrfid_tag_info.uid, FDX_B_DECODED_SIZE);
}

void test_fdxb_saved_payload_emulates_and_writes(void)
{
    uint8_t frame[FDX_B_ENCODED_SIZE];
    uint8_t payload[FDX_B_DECODED_SIZE];
    build_reference_frame(frame, payload);
    memcpy(lfrfid_tag_info.uid, payload, sizeof(payload));

    TEST_ASSERT_NOT_NULL(protocol_fdx_b.encoder.begin);
    TEST_ASSERT_TRUE(protocol_fdx_b.encoder.begin(&lfrfid_tag_info));
    TEST_ASSERT_GREATER_THAN_UINT16(0, lfrfid_encoded_data.length);
    TEST_ASSERT_LESS_OR_EQUAL_UINT16(ENCODED_DATA_MAX, lfrfid_encoded_data.length);

    TEST_ASSERT_NOT_NULL(protocol_fdx_b.write.begin);
    protocol_fdx_b.write.begin(&lfrfid_tag_info, &s_program);
    TEST_ASSERT_EQUAL_UINT32(5, s_program.t5577.max_blocks);
    TEST_ASSERT_EQUAL_HEX32(0x80000000, s_program.t5577.block_data[1] & 0x80000000);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_fdxb_flipper_frame_decodes_full_payload);
    RUN_TEST(test_fdxb_bad_crc_is_rejected);
    RUN_TEST(test_fdxb_saved_payload_emulates_and_writes);
    return UNITY_END();
}
