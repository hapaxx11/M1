/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_prastel.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
}

void tearDown(void) {}

static uint32_t feed_pairs(PrastelDecoder *decoder, const SubGhzRawPair *pairs,
                           uint32_t count, PrastelSignal *last)
{
    uint32_t hits = 0;
    for (uint32_t i = 0; i < count; i++) {
        PrastelSignal signal;
        if (pairs[i].high_us && prastel_feed(decoder, true, pairs[i].high_us,
                                             &signal)) {
            hits++;
            *last = signal;
        }
        if (pairs[i].low_us && prastel_feed(decoder, false, pairs[i].low_us,
                                            &signal)) {
            hits++;
            *last = signal;
        }
    }
    if (prastel_feed(decoder, false, 24320, last)) hits++;
    return hits;
}

static void test_prastel_encode_decode_counter_and_buttons(void)
{
    uint64_t original = 0x2A5A6B7C8DULL & 0x3FFFFFFFFFFULL;
    PrastelSignal captured;
    TEST_ASSERT_TRUE(prastel_decode_key(original, &captured));
    while (captured.button == 0u) {
        original = (original + 1u) & 0x3FFFFFFFFFFULL;
        TEST_ASSERT_TRUE(prastel_decode_key(original, &captured));
    }
    const uint8_t buttons[] = { captured.button, 1, 2, 3, 4 };
    SubGhzRawPair out[258];
    for (uint8_t i = 0; i < 5; i++) {
        SubGhzKeyParams params = {
            .key_value = original,
            .bit_count = 42,
            .btn = buttons[i],
        };
        TEST_ASSERT_EQUAL_UINT32(258, prastel_required_pairs(&params, 3));
        const uint32_t count = prastel_encode(&params, out, 258, 3);
        TEST_ASSERT_EQUAL_UINT32(258, count);
        TEST_ASSERT_EQUAL_UINT32(24320, out[0].low_us);
        TEST_ASSERT_EQUAL_UINT32(320, out[1].high_us);
        PrastelDecoder decoder;
        PrastelSignal signal = {0};
        prastel_decoder_reset(&decoder);
        TEST_ASSERT_EQUAL_UINT32(3, feed_pairs(&decoder, out, count, &signal));
        TEST_ASSERT_EQUAL_UINT32(captured.serial, signal.serial);
        TEST_ASSERT_EQUAL_UINT16(captured.counter + 1, signal.counter);
        TEST_ASSERT_EQUAL_UINT8(buttons[i] == 0 ? captured.button : buttons[i],
                                signal.button);
    }
}

static void test_prastel_counter_wrap_and_capture_override(void)
{
    PrastelSignal captured;
    prastel_decode_key(0x123456789ABULL & 0x3FFFFFFFFFFULL, &captured);
    SubGhzKeyParams params = {
        .key_value = captured.data,
        .bit_count = 42,
        .cnt = 0xFFFF,
        .cnt_present = true,
        .btn = captured.button,
    };
    SubGhzRawPair out[86];
    const uint32_t count = prastel_encode(&params, out, 86, 1);
    TEST_ASSERT_EQUAL_UINT32(86, count);
    PrastelDecoder decoder;
    PrastelSignal signal;
    prastel_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(1, feed_pairs(&decoder, out, count, &signal));
    TEST_ASSERT_EQUAL_UINT16(0, signal.counter);
}

static void test_prastel_rejects_bad_frames_and_capacity(void)
{
    SubGhzKeyParams params = { .key_value = 0x12345, .bit_count = 41 };
    SubGhzRawPair out[86];
    TEST_ASSERT_EQUAL_UINT32(0, prastel_required_pairs(&params, 3));
    params.bit_count = 42;
    TEST_ASSERT_EQUAL_UINT32(0, prastel_encode(&params, out, 2, 3));

    params.cnt_present = true;
    params.cnt = 10;
    const uint32_t count = prastel_encode(&params, out, 86, 1);
    out[20].high_us = 1000;
    PrastelDecoder decoder;
    PrastelSignal signal;
    prastel_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, feed_pairs(&decoder, out, count, &signal));
}

static void test_prastel_m1_adapter(void)
{
    SubGhzKeyParams params = { .key_value = 0x2A5A6B7C8DULL, .bit_count = 42 };
    SubGhzRawPair out[172];
    const uint32_t count = prastel_encode(&params, out, 172, 2);
    uint16_t pulses = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (out[i].high_us)
            subghz_decenc_ctl.pulse_times[pulses++] = out[i].high_us;
        if (out[i].low_us && pulses > 0)
            subghz_decenc_ctl.pulse_times[pulses++] = out[i].low_us;
    }
    subghz_decenc_ctl.pulse_times[pulses++] = 24320;
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_prastel(PRASTEL, pulses));
    TEST_ASSERT_EQUAL_UINT16(42, subghz_decenc_ctl.ndecodedbitlength);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_prastel_encode_decode_counter_and_buttons);
    RUN_TEST(test_prastel_counter_wrap_and_capture_override);
    RUN_TEST(test_prastel_rejects_bad_frames_and_capacity);
    RUN_TEST(test_prastel_m1_adapter);
    return UNITY_END();
}
