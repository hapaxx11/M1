/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_urmet.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>
#include <stdlib.h>

static const uint8_t frame_data[] = {
    0x55, 0x57, 0x5D, 0x5F, 0x75, 0x77, 0x7D, 0x7F,
    0xD5, 0xD7, 0xDD, 0xDF, 0xF5, 0xF7, 0xFD, 0xFF,
    0x55, 0x7D,
};

typedef struct {
    bool level;
    uint32_t duration;
} TestPulse;

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_urmet_reset();
}

void tearDown(void) {}

static void emit(TestPulse *pulses, uint16_t *count, bool level,
                 uint32_t duration)
{
    TEST_ASSERT_LESS_THAN_UINT16(1024, *count);
    if (*count > 0 && pulses[*count - 1].level == level) {
        pulses[*count - 1].duration += duration;
        return;
    }
    pulses[*count].level = level;
    pulses[*count].duration = duration;
    (*count)++;
}

static uint32_t make_wire(TestPulse *pulses, const uint8_t *bytes,
                          uint8_t byte_count, uint8_t idle)
{
    uint16_t count = 0;
    for (uint8_t i = 0; i < 12u; i++) {
        emit(pulses, &count, true, 150);
        emit(pulses, &count, false, 150);
    }
    emit(pulses, &count, false, 34000);
    emit(pulses, &count, true, 500);
    emit(pulses, &count, false, 500);
    emit(pulses, &count, true, 500);
    emit(pulses, &count, false, 5500);
    for (uint8_t i = 0; i < byte_count; i++) {
        emit(pulses, &count, true, 500);
        for (uint8_t bit = 0; bit < 8u; bit++)
            emit(pulses, &count, ((bytes[i] >> bit) & 1u) == 0, 500);
        emit(pulses, &count, false, 500);
        for (uint8_t gap = 0; gap < idle; gap++)
            emit(pulses, &count, false, 500);
    }
    emit(pulses, &count, true, 500);
    emit(pulses, &count, false, 34000);
    return count;
}

static uint32_t decode_wire(UrmetDecoder *decoder, const TestPulse *pulses,
                            uint32_t count, UrmetSignal *last)
{
    uint32_t hits = 0;
    for (uint32_t i = 0; i < count; i++) {
        UrmetSignal signal;
        if (urmet_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            hits++;
            *last = signal;
        }
    }
    return hits;
}

static void test_urmet_frame_decodes_with_idle_variants(void)
{
    TestPulse pulses[1024];
    for (uint8_t idle = 0; idle <= 2u; idle += 2u) {
        const uint32_t count = make_wire(pulses, frame_data,
                                         sizeof(frame_data), idle);
        UrmetDecoder decoder;
        urmet_decoder_reset(&decoder);
        UrmetSignal signal = {0};
        TEST_ASSERT_EQUAL_UINT32(1, decode_wire(&decoder, pulses, count, &signal));
        TEST_ASSERT_EQUAL_HEX64(0xFD55575D5F75777DULL, signal.key);
        TEST_ASSERT_EQUAL_UINT16(19 * 8, signal.bit_count);
    }
}

static void test_urmet_rejects_wake_alphabet_and_length_errors(void)
{
    TestPulse pulses[1024];
    uint32_t count = make_wire(pulses, frame_data, sizeof(frame_data), 0);
    UrmetDecoder decoder;
    UrmetSignal signal;
    urmet_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, decode_wire(&decoder, pulses + 24, count - 24,
                                            &signal));

    uint8_t bad[sizeof(frame_data)];
    memcpy(bad, frame_data, sizeof(bad));
    bad[5] = 0x12;
    count = make_wire(pulses, bad, sizeof(bad), 0);
    urmet_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, decode_wire(&decoder, pulses, count, &signal));

    count = make_wire(pulses, frame_data, 14, 0);
    urmet_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, decode_wire(&decoder, pulses, count, &signal));
}

static void test_urmet_gap_tx_and_clamping(void)
{
    uint8_t gaps[] = { 1, 11, 1, 2, 31 };
    const SubGhzKeyExtension extension = {
        .raw = frame_data,
        .raw_len = sizeof(frame_data),
        .gaps = gaps,
        .gap_count = sizeof(gaps),
    };
    const SubGhzKeyParams params = {
        .bit_count = 144,
        .extension = &extension,
    };
    TEST_ASSERT_EQUAL_UINT32(60, urmet_required_pairs(&params, 5));
    SubGhzRawPair out[60];
    TEST_ASSERT_EQUAL_UINT32(60, urmet_encode(&params, out, 60, 5));
    TEST_ASSERT_EQUAL_UINT32(500, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(500, out[1].low_us);
    TEST_ASSERT_EQUAL_UINT32(5500, out[3].low_us);
    TEST_ASSERT_EQUAL_UINT32(10000, out[9].low_us);
    TEST_ASSERT_EQUAL_UINT32(34000, out[11].low_us);
}

static void test_urmet_rebuilds_gaps_from_raw(void)
{
    const SubGhzKeyExtension extension = {
        .raw = frame_data,
        .raw_len = sizeof(frame_data),
    };
    const SubGhzKeyParams params = {
        .bit_count = 144,
        .extension = &extension,
    };
    const uint32_t required = urmet_required_pairs(&params, 5);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    const uint32_t count = urmet_encode(&params, out, required, 5);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);
    TEST_ASSERT_EQUAL_UINT32(34000, out[count - 1].low_us);
    free(out);
}

static void test_urmet_m1_adapter(void)
{
    TestPulse pulses[1024];
    const uint32_t count = make_wire(pulses, frame_data, sizeof(frame_data), 0);
    uint16_t capture_count = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (pulses[i].level)
            subghz_decenc_ctl.pulse_times[capture_count++] = pulses[i].duration;
        else if (capture_count > 0)
            subghz_decenc_ctl.pulse_times[capture_count++] = pulses[i].duration;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_urmet(URMET, capture_count));
    TEST_ASSERT_EQUAL_HEX64(0xFD55575D5F75777DULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(152, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT8(19, subghz_decenc_ctl.capture_frame_len);
    uint8_t expected_raw[19] = {0xFD};
    memcpy(expected_raw + 1, frame_data, sizeof(frame_data));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_raw, subghz_decenc_ctl.capture_frame,
                                  sizeof(expected_raw));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_urmet_frame_decodes_with_idle_variants);
    RUN_TEST(test_urmet_rejects_wake_alphabet_and_length_errors);
    RUN_TEST(test_urmet_gap_tx_and_clamping);
    RUN_TEST(test_urmet_rebuilds_gaps_from_raw);
    RUN_TEST(test_urmet_m1_adapter);
    return UNITY_END();
}
