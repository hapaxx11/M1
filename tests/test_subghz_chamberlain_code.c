/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_chamberlain_code.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
}

void tearDown(void) {}

static uint32_t encode(uint64_t key, uint8_t bits, bool tristate,
                       SubGhzRawPair *out, uint32_t capacity)
{
    SubGhzKeyParams params = { .key_value = key, .bit_count = bits };
    const uint32_t required = subghz_chamberlain_required_pairs(&params,
                                                                 tristate, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(capacity, required);
    return subghz_chamberlain_encode(&params, tristate, out, capacity, 1);
}

static uint32_t decode_pairs(const SubGhzRawPair *pairs, uint32_t count,
                             uint32_t percent, int32_t bias,
                             SubGhzChamberlainSignal *last)
{
    SubGhzChamberlainDecoder decoder;
    subghz_chamberlain_decoder_reset(&decoder);
    uint32_t hits = 0;
    for (uint32_t i = 0; i < count; i++) {
        SubGhzChamberlainSignal signal;
        const uint32_t high = pairs[i].high_us * percent / 100u;
        const uint32_t low = pairs[i].low_us * percent / 100u;
        if (high) {
            const int32_t duration = (int32_t)high + bias;
            if (subghz_chamberlain_decoder_feed(&decoder, true,
                                                duration > 0 ? duration : 1,
                                                &signal)) {
                hits++;
                *last = signal;
            }
        }
        if (low) {
            const int32_t duration = (int32_t)low - bias;
            if (subghz_chamberlain_decoder_feed(&decoder, false,
                                                duration > 0 ? duration : 1,
                                                &signal)) {
                hits++;
                *last = signal;
            }
        }
    }
    SubGhzChamberlainSignal signal;
    if (subghz_chamberlain_decoder_feed(&decoder, false,
                                        40000u * percent / 100u, &signal)) {
        hits++;
        *last = signal;
    }
    return hits;
}

static void test_binary_roundtrips(void)
{
    const struct { uint64_t input; uint64_t decoded; uint8_t bits; } cases[] = {
        { 0x5Au, 0x5Au, 7 },
        { 0x63u, 0x63u, 8 },
        { 0xFFu, 0xFBu, 8 },
        { 0x165u, 0x165u, 9 },
        { 0u, 0u, 9 },
        { 0x7Fu, 0x7Fu, 7 },
    };
    SubGhzRawPair out[80];
    for (uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const uint32_t count = encode(cases[i].input, cases[i].bits, false,
                                      out, 80);
        TEST_ASSERT_GREATER_THAN_UINT32(0, count);
        SubGhzChamberlainSignal signal = {0};
        TEST_ASSERT_EQUAL_UINT32(1, decode_pairs(out, count, 100, 0, &signal));
        TEST_ASSERT_EQUAL_UINT64(cases[i].decoded, signal.data);
        TEST_ASSERT_EQUAL_UINT8(cases[i].bits, signal.bit_count);
        TEST_ASSERT_FALSE(signal.tristate);
    }
}

static void test_tristate_roundtrips_and_binary_priority(void)
{
    const uint64_t values[] = { 0, 1, 42, 12345, 59048, 2u * 243u };
    SubGhzRawPair out[80];
    for (uint8_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        const uint32_t count = encode(values[i], 10, true, out, 80);
        SubGhzChamberlainSignal signal = {0};
        TEST_ASSERT_EQUAL_UINT32(1, decode_pairs(out, count, 100, 0, &signal));
        TEST_ASSERT_EQUAL_UINT64(values[i], signal.data);
        TEST_ASSERT_EQUAL_UINT8(10, signal.bit_count);
        TEST_ASSERT_TRUE(signal.tristate);
    }
}

static void test_clock_tolerance_and_slicer_bias(void)
{
    const struct { uint64_t key; uint8_t bits; bool tristate; } frames[] = {
        { 0x165u, 9, false },
        { 0x5Au, 7, false },
        { 12345u, 10, true },
        { 39367u, 10, true },
    };
    const uint32_t percentages[] = { 93, 93, 80, 120, 107, 100 };
    const int32_t biases[] = { 0, 60, 0, 0, -60, 0 };
    SubGhzRawPair out[80];
    for (uint8_t frame = 0; frame < sizeof(frames) / sizeof(frames[0]); frame++) {
        const uint32_t count = encode(frames[frame].key, frames[frame].bits,
                                      frames[frame].tristate, out, 80);
        for (uint8_t i = 0; i < sizeof(percentages) / sizeof(percentages[0]); i++) {
            SubGhzChamberlainSignal signal = {0};
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(
                1, decode_pairs(out, count, percentages[i], biases[i], &signal),
                "clock-scaled frame");
            TEST_ASSERT_EQUAL_UINT64(frames[frame].key, signal.data);
            TEST_ASSERT_EQUAL_UINT8(frames[frame].tristate, signal.tristate);
        }
    }
}

static void test_rejects_invalid_frames_and_keys(void)
{
    SubGhzRawPair out[80];
    const uint32_t count = encode(12345, 10, true, out, 80);
    SubGhzChamberlainSignal signal = {0};
    TEST_ASSERT_EQUAL_UINT32(0, decode_pairs(out, count, 70, 0, &signal));
    TEST_ASSERT_EQUAL_UINT32(0, decode_pairs(out, count, 135, 0, &signal));

    SubGhzRawPair uneven[80];
    memcpy(uneven, out, sizeof(uneven));
    uneven[2].low_us = uneven[2].low_us * 130u / 100u;
    uneven[2].high_us = uneven[2].high_us * 130u / 100u;
    TEST_ASSERT_EQUAL_UINT32(0, decode_pairs(uneven, count, 100, 0, &signal));

    SubGhzRawPair short_gap[80];
    memcpy(short_gap, out, sizeof(short_gap));
    short_gap[0].low_us = 30000;
    TEST_ASSERT_EQUAL_UINT32(0, decode_pairs(short_gap, count, 100, 0, &signal));

    SubGhzKeyParams invalid = { .key_value = 0x3FF, .bit_count = 10 };
    TEST_ASSERT_EQUAL_UINT32(0, subghz_chamberlain_encode(
        &invalid, false, out, 80, 1));
    invalid.key_value = 59049;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_chamberlain_encode(
        &invalid, true, out, 80, 1));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_chamberlain_encode(
        &(SubGhzKeyParams){ .key_value = 0x165, .bit_count = 9 },
        false, out, 1, 1));
}

static void append_level(bool level, uint32_t duration, uint16_t *count)
{
    if (*count == 0 && !level)
        return;
    const bool previous = ((*count - 1u) & 1u) == 0u;
    if (level == previous) {
        subghz_decenc_ctl.pulse_times[*count - 1u] += (uint16_t)duration;
    } else {
        TEST_ASSERT_LESS_THAN_UINT16(PACKET_PULSE_COUNT_MAX, *count);
        subghz_decenc_ctl.pulse_times[(*count)++] = (uint16_t)duration;
    }
}

static uint16_t adapter_pulses(const SubGhzRawPair *pairs, uint32_t count)
{
    uint16_t pulses = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (pairs[i].high_us) append_level(true, pairs[i].high_us, &pulses);
        if (pairs[i].low_us) append_level(false, pairs[i].low_us, &pulses);
    }
    append_level(false, 40000, &pulses);
    return pulses;
}

static void test_m1_high_first_adapters(void)
{
    SubGhzRawPair out[80];
    uint32_t count = encode(0x165, 9, false, out, 80);
    uint16_t pulses = adapter_pulses(out, count);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_chamberlain_9bit(
        CHAMBERLAIN_9BIT, pulses));
    TEST_ASSERT_EQUAL_UINT64(0x165, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(9, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_chamberlain_8bit(
        CHAMBERLAIN_8BIT, pulses));

    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    count = encode(12345, 10, true, out, 80);
    pulses = adapter_pulses(out, count);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_chamberlain_tristate(
        CHAM_TRISTATE, pulses));
    TEST_ASSERT_EQUAL_UINT64(12345, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(10, subghz_decenc_ctl.ndecodedbitlength);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_binary_roundtrips);
    RUN_TEST(test_tristate_roundtrips_and_binary_priority);
    RUN_TEST(test_clock_tolerance_and_slicer_bias);
    RUN_TEST(test_rejects_invalid_frames_and_keys);
    RUN_TEST(test_m1_high_first_adapters);
    return UNITY_END();
}
