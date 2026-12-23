/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_jlr_v2.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>
#include <stdlib.h>

static uint16_t pulses[4096];
static uint16_t pulse_count;

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    pulse_count = 0;
}

void tearDown(void) {}

static uint16_t crc16(const uint8_t *data, uint8_t length)
{
    uint16_t crc = 0;
    for (uint8_t i = 0; i < length; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                                  : (uint16_t)(crc << 1);
    }
    return crc;
}

static void make_open(uint8_t raw[JLR_V2_FRAME_BYTES], uint32_t id,
                      uint8_t button, uint16_t counter, bool release,
                      bool second, bool repeat)
{
    memset(raw, 0, JLR_V2_FRAME_BYTES);
    raw[0] = 0xD3u; raw[1] = 0x74u; raw[2] = 0x54u; raw[3] = 0x0Eu;
    raw[4] = JLR_V2_TYPE_OPEN;
    raw[5] = 0x40u | (second ? 8u : 0u) | (repeat ? 1u : 0u);
    const uint8_t id0 = id >> 24, id1 = id >> 16, id2 = id >> 8, id3 = id;
    const uint16_t counter_field = (uint16_t)((counter << 1) | (release ? 1u : 0u));
    raw[6] = id0 ^ id2; raw[7] = id1 ^ id3;
    raw[8] = button ^ id0; raw[9] = 0x04u ^ id1;
    raw[10] = (uint8_t)(counter_field >> 8) ^ id2;
    raw[11] = (uint8_t)counter_field ^ id3;
    raw[12] = id0; raw[13] = id1; raw[14] = id2; raw[15] = id3;
    const uint16_t crc = crc16(&raw[4], 12);
    raw[16] = crc >> 8; raw[17] = crc;
}

static void make_locked(uint8_t raw[JLR_V2_FRAME_BYTES])
{
    const uint8_t payload[8] = { 0x6B, 0x0E, 0xD2, 0x91, 0x3C, 0xA4, 0x58, 0xF7 };
    memset(raw, 0, JLR_V2_FRAME_BYTES);
    raw[0] = 0xD3u; raw[1] = 0x2Cu; raw[2] = 0xF4u; raw[3] = 0x0Eu;
    raw[4] = JLR_V2_TYPE_LOCKED; raw[5] = 0x40u;
    raw[6] = 0x5Au; raw[7] = 0x17u;
    memcpy(&raw[8], payload, sizeof(payload));
    const uint16_t crc = crc16(&raw[4], 12);
    raw[16] = crc >> 8; raw[17] = crc;
}

static void emit(bool level, uint32_t duration, bool inverted)
{
    level ^= inverted;
    if (pulse_count == 0 && !level)
        pulses[pulse_count++] = 1;
    const bool previous = ((pulse_count - 1u) & 1u) == 0u;
    if (level == previous)
        pulses[pulse_count - 1u] = (uint16_t)(pulses[pulse_count - 1u] + duration);
    else {
        TEST_ASSERT_LESS_THAN_UINT16(4096, pulse_count);
        pulses[pulse_count++] = (uint16_t)duration;
    }
}

static void emit_send(const uint8_t raw[JLR_V2_FRAME_BYTES], uint16_t wake,
                      bool inverted)
{
    emit(false, 20000, inverted);
    for (uint16_t i = 0; i < wake; i++) {
        emit(true, 126, inverted);
        emit(false, 126, inverted);
    }
    if (wake) emit(true, 2040, inverted);
    for (uint8_t bit = 0; bit < 12u; bit++) {
        const bool level = (bit & 1u) == 0u;
        emit(level, 63, inverted);
        emit(!level, 63, inverted);
    }
    for (uint16_t bit = 0; bit < JLR_V2_FRAME_BITS; bit++) {
        const bool level = ((raw[bit >> 3] >> (7u - (bit & 7u))) & 1u) != 0;
        emit(level, 63, inverted);
        emit(!level, 63, inverted);
    }
    emit(false, 20000, inverted);
}

static void emit_pairs(const SubGhzRawPair *pairs, uint32_t count)
{
    pulse_count = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (pairs[i].high_us) emit(true, pairs[i].high_us, false);
        if (pairs[i].low_us) emit(false, pairs[i].low_us, false);
    }
}

static uint8_t decode_with_adapter(void)
{
    memcpy(subghz_decenc_ctl.pulse_times, pulses,
           pulse_count * sizeof(subghz_decenc_ctl.pulse_times[0]));
    return subghz_decode_jlr_v2(JLR_V2, pulse_count);
}

static void test_documented_open_frame(void)
{
    const uint8_t raw[JLR_V2_FRAME_BYTES] = {
        0xD3, 0x74, 0x54, 0x0E, 0x27, 0x40, 0x4C, 0xD4, 0x8B,
        0x35, 0xA7, 0x75, 0x8A, 0x31, 0xC6, 0xE5, 0xD2, 0xE3,
    };
    SubGhzJlrV2Signal signal;
    TEST_ASSERT_TRUE(m1_jlr_v2_parse_frame(raw, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x8A31C6E5u, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);
    TEST_ASSERT_EQUAL_UINT16(12488, signal.counter);
    TEST_ASSERT_FALSE(signal.encrypted);
    TEST_ASSERT_EQUAL_HEX16(0xD2E3, signal.key2 & 0xFFFFu);

    emit_send(raw, 380, false);
    TEST_ASSERT_EQUAL_UINT8(0, decode_with_adapter());
    TEST_ASSERT_EQUAL_HEX32(signal.serial, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT16(signal.counter, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(6, subghz_capture_key2_len(JLR_V2, signal.serial));
}

static void test_inverted_repeat_and_release_frames(void)
{
    uint8_t raw[JLR_V2_FRAME_BYTES];
    make_open(raw, 0xA5C35A3Cu, 2, 300, false, true, false);
    emit_send(raw, 380, true);
    TEST_ASSERT_EQUAL_UINT8(0, decode_with_adapter());
    TEST_ASSERT_EQUAL_UINT8(2, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT32(300, subghz_decenc_ctl.n32_rollingcode);

    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    pulse_count = 0;
    make_open(raw, 0xA5C35A3Cu, 0, 77, true, false, false);
    emit_send(raw, 0, false);
    TEST_ASSERT_EQUAL_UINT8(0, decode_with_adapter());
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT32(77, subghz_decenc_ctl.n32_rollingcode);
}

static void test_locked_frame_exact_tx_rx(void)
{
    uint8_t raw[JLR_V2_FRAME_BYTES];
    make_locked(raw);
    emit_send(raw, 380, false);
    TEST_ASSERT_EQUAL_UINT8(0, decode_with_adapter());
    TEST_ASSERT_EQUAL_HEX32(0x5A17, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX64(0x24405A170000ULL |
                            ((uint64_t)raw[16] << 8) | raw[17],
                            subghz_decenc_ctl.n32_key2);

    SubGhzKeyParams params = {
        .bit_count = JLR_V2_FRAME_BITS,
        .key_value = subghz_decenc_ctl.n64_decodedvalue,
        .key2 = subghz_decenc_ctl.n32_key2,
        .key2_present = true,
        .extra = { JLR_V2_TYPE_LOCKED },
    };
    const uint32_t required = subghz_jlr_v2_required_pairs(&params, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    const uint32_t count = subghz_jlr_v2_encode(&params, out, required, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(required, count);
    emit_pairs(out, count);
    free(out);
    SubGhzJlrV2Signal decoded;
    TEST_ASSERT_TRUE(m1_jlr_v2_decode_pulses(pulses, pulse_count, &decoded));
    TEST_ASSERT_TRUE(decoded.encrypted);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, decoded.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, decoded.key2);
    SubGhzRawPair tiny[1];
    TEST_ASSERT_EQUAL_UINT32(0, subghz_jlr_v2_encode(&params, tiny, 1, 1));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_jlr_v2_required_pairs(&params, 1));
}

static void test_rejects_crc_header_and_noise(void)
{
    uint8_t raw[JLR_V2_FRAME_BYTES];
    make_open(raw, 0xA5C35A3Cu, 1, 500, false, false, false);
    raw[10] ^= 0x10u;
    emit_send(raw, 0, false);
    TEST_ASSERT_EQUAL_UINT8(1, decode_with_adapter());

    pulse_count = 0;
    make_open(raw, 0xA5C35A3Cu, 1, 500, false, false, false);
    raw[4] = 0x26u;
    const uint16_t crc = crc16(&raw[4], 12);
    raw[16] = crc >> 8; raw[17] = crc;
    emit_send(raw, 0, false);
    TEST_ASSERT_EQUAL_UINT8(1, decode_with_adapter());

    pulse_count = 0;
    for (uint16_t i = 0; i < 512u; i++)
        emit((i & 1u) == 0u, 30u + (i * 37u % 150u), false);
    TEST_ASSERT_EQUAL_UINT8(1, decode_with_adapter());
}

static void test_encoder_builds_next_press_with_two_sends(void)
{
    uint8_t raw[JLR_V2_FRAME_BYTES];
    make_open(raw, 0xA5C35A3Cu, 1, 4000, false, false, false);
    emit_send(raw, 100, false);
    TEST_ASSERT_EQUAL_UINT8(0, decode_with_adapter());
    TEST_ASSERT_EQUAL_UINT32(4000, subghz_decenc_ctl.n32_rollingcode);

    SubGhzKeyParams params = {
        .bit_count = JLR_V2_FRAME_BITS,
        .key_value = subghz_decenc_ctl.n64_decodedvalue,
        .extra = { JLR_V2_TYPE_OPEN },
        .btn = 2,
    };
    const uint32_t required = subghz_jlr_v2_required_pairs(&params, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    const uint32_t count = subghz_jlr_v2_encode(&params, out, required, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);
    emit_pairs(out, count);
    free(out);

    uint16_t start = 0, hits = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        const bool level = (i & 1u) == 0u;
        if (level || pulses[i] < 2000u) continue;
        SubGhzJlrV2Signal signal;
        TEST_ASSERT_TRUE(m1_jlr_v2_decode_pulses(&pulses[start], i - start + 1u,
                                                 &signal));
        TEST_ASSERT_EQUAL_HEX32(0xA5C35A3Cu, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(2, signal.button);
        TEST_ASSERT_EQUAL_UINT16_MESSAGE(4001, signal.counter,
                                         hits == 0 ? "first send" : "second send");
        TEST_ASSERT_EQUAL_UINT8(hits == 0 ? 0x40 : 0x48,
                                (signal.key2 >> 32) & 0xFFu);
        hits++;
        start = i + 1u;
    }
    TEST_ASSERT_EQUAL_UINT16(2, hits);
}

static void test_encoder_counter_wrap_and_capacity(void)
{
    uint8_t raw[JLR_V2_FRAME_BYTES];
    make_open(raw, 0xA5C35A3Cu, 4, 0x7FFFu, false, false, false);
    SubGhzJlrV2Signal signal;
    TEST_ASSERT_TRUE(m1_jlr_v2_parse_frame(raw, &signal));
    SubGhzKeyParams params = {
        .bit_count = JLR_V2_FRAME_BITS,
        .key_value = signal.data,
        .extra = { JLR_V2_TYPE_OPEN },
    };
    const uint32_t required = subghz_jlr_v2_required_pairs(&params, 1);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    const uint32_t count = subghz_jlr_v2_encode(&params, out, required, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);
    emit_pairs(out, count);
    free(out);
    TEST_ASSERT_TRUE(m1_jlr_v2_decode_pulses(pulses, pulse_count, &signal));
    TEST_ASSERT_EQUAL_UINT16(0, signal.counter);

    SubGhzRawPair tiny[1];
    TEST_ASSERT_EQUAL_UINT32(0, subghz_jlr_v2_encode(&params, tiny, 1, 1));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_documented_open_frame);
    RUN_TEST(test_inverted_repeat_and_release_frames);
    RUN_TEST(test_locked_frame_exact_tx_rx);
    RUN_TEST(test_rejects_crc_header_and_noise);
    RUN_TEST(test_encoder_builds_next_press_with_two_sends);
    RUN_TEST(test_encoder_counter_wrap_and_capacity);
    return UNITY_END();
}
