/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_edge_s508.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_edge_s508_reset();
}

void tearDown(void) {}

static uint32_t feed_pairs(EdgeDecoder *decoder, const SubGhzRawPair *pairs,
                           uint32_t count, EdgeS508Signal *last)
{
    uint32_t hits = 0;
    for (uint32_t i = 0; i < count; i++) {
        EdgeS508Signal signal;
        if (pairs[i].high_us && edge_feed(decoder, true, pairs[i].high_us,
                                          &signal)) {
            hits++;
            *last = signal;
        }
        if (pairs[i].low_us && edge_feed(decoder, false, pairs[i].low_us,
                                         &signal)) {
            hits++;
            *last = signal;
        }
    }
    return hits;
}

static void test_edge_roundtrip_channels_and_validation(void)
{
    const uint32_t keys[] = {
        0xFF309FC0, 0xFF309FC1, 0xFF309FC2, 0xFF309FC4,
        0xFF000000, 0xFFFFFFF8,
    };
    SubGhzRawPair out[402];
    for (uint8_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        SubGhzKeyParams params = { .key_value = keys[i], .bit_count = 32 };
        const uint32_t count = edge_encode(&params, out, 402, 6);
        TEST_ASSERT_GREATER_THAN_UINT32(0, count);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(402, count);
        EdgeDecoder decoder;
        EdgeS508Signal signal = {0};
        edge_decoder_reset(&decoder);
        TEST_ASSERT_EQUAL_UINT32(6, feed_pairs(&decoder, out, count, &signal));
        TEST_ASSERT_EQUAL_UINT32(keys[i], signal.data);
        TEST_ASSERT_EQUAL_UINT32((keys[i] >> 3) & 0x1FFFFF, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(keys[i] & 7, signal.button);
    }

    SubGhzKeyParams bad = { .key_value = 0xFE309FC0, .bit_count = 32 };
    const uint32_t count = edge_encode(&bad, out, 402, 1);
    EdgeDecoder decoder;
    EdgeS508Signal signal;
    edge_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, feed_pairs(&decoder, out, count, &signal));
    bad.bit_count = 33;
    TEST_ASSERT_EQUAL_UINT32(0, edge_required_pairs(&bad, 1));
}

typedef struct {
    bool level;
    uint32_t duration;
} TestPulse;

static void s508_emit(TestPulse *pulses, uint16_t *count, bool level,
                      uint32_t duration)
{
    if (*count > 0 && pulses[*count - 1].level == level) {
        pulses[*count - 1].duration += duration;
        return;
    }
    pulses[*count].level = level;
    pulses[*count].duration = duration;
    (*count)++;
}

static uint32_t s508_press(TestPulse *pulses, uint64_t hi, uint64_t lo,
                           uint8_t repeats, bool flipper,
                           const uint32_t timing[4])
{
    uint16_t count = 0;
    for (uint8_t i = 0; i < 24; i++) {
        const bool bit = flipper;
        s508_emit(pulses, &count, bit != flipper, timing[0]);
        s508_emit(pulses, &count, !(bit != flipper), timing[2]);
    }
    for (uint8_t repeat = 0; repeat < repeats; repeat++) {
        for (uint16_t position = 0; position < 140; position++) {
            bool bit;
            if (position < 12)
                bit = ((0xCF4u >> (11 - position)) & 1u) != 0;
            else if (position < 76)
                bit = ((hi >> (63 - (position - 12))) & 1u) != 0;
            else
                bit = ((lo >> (63 - (position - 76))) & 1u) != 0;
            const bool first = bit != flipper;
            const bool first_level = first;
            s508_emit(pulses, &count, first_level,
                      timing[first_level ? 0 : 2]);
            s508_emit(pulses, &count, !first_level,
                      timing[!first_level ? 0 : 2]);
        }
    }
    s508_emit(pulses, &count, false, 5000);
    return count;
}

static void test_s508_polarities_and_biased_timing(void)
{
    const uint64_t hi = 0x0123456789ABCDEFULL;
    const uint64_t lo = 0xFEDCBA9876543210ULL;
    const uint32_t symmetric[4] = { 100, 200, 100, 200 };
    const uint32_t biased[4] = { 140, 225, 95, 175 };
    TestPulse pulses[900];
    for (uint8_t convention = 0; convention < 2; convention++) {
        for (uint8_t variant = 0; variant < 2; variant++) {
            const uint32_t count = s508_press(
                pulses, hi, lo, 3, convention != 0,
                variant == 0 ? symmetric : biased);
            S508Decoder decoder;
            s508_decoder_reset(&decoder);
            uint8_t hits = 0;
            EdgeS508Signal signal = {0};
            for (uint32_t i = 0; i < count; i++) {
                if (s508_feed(&decoder, pulses[i].level, pulses[i].duration,
                              &signal)) {
                    hits++;
                    TEST_ASSERT_EQUAL_UINT64(hi, signal.data);
                    TEST_ASSERT_EQUAL_UINT64(lo, signal.key2);
                    TEST_ASSERT_EQUAL_UINT8(128, signal.bit_count);
                }
            }
            TEST_ASSERT_EQUAL_UINT8(3, hits);
        }
    }
}

static void test_s508_exact_replay_roundtrip(void)
{
    SubGhzKeyParams params = {
        .key_value = 0xFEDCBA9876543210ULL,
        .bit_count = 128,
        .key2 = 0x0123456789ABCDEFULL,
        .key2_present = true,
    };
    const uint32_t required = s508_required_pairs(&params, 3);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required, s508_encode(&params, out, 512, 3));
    S508Decoder decoder;
    s508_decoder_reset(&decoder);
    EdgeS508Signal signal = {0};
    uint8_t hits = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && s508_feed(&decoder, true, out[i].high_us, &signal))
            hits++;
        if (out[i].low_us && s508_feed(&decoder, false, out[i].low_us, &signal))
            hits++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, hits);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.key2);
    TEST_ASSERT_EQUAL_UINT32(0, s508_encode(&params, out, required - 1, 3));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0, s508_required_pairs(&params, 3));
    params.bit_count = 64;
    TEST_ASSERT_EQUAL_UINT32(0, s508_required_pairs(&params, 3));
}

static void test_s508_rejects_invalid_pulse_and_missing_sync(void)
{
    const uint32_t biased[4] = { 140, 225, 95, 175 };
    TestPulse pulses[900];
    uint32_t count = s508_press(pulses, 1, 2, 1, false, biased);
    pulses[count / 2].duration = 600;
    S508Decoder decoder;
    s508_decoder_reset(&decoder);
    bool hit = false;
    for (uint32_t i = 0; i < count; i++)
        hit |= s508_feed(&decoder, pulses[i].level, pulses[i].duration,
                         &(EdgeS508Signal){0});
    TEST_ASSERT_FALSE(hit);
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(CARDIN_S508, 0));
}

static void test_m1_adapters(void)
{
    SubGhzRawPair out[67];
    SubGhzKeyParams params = { .key_value = 0xFF309FC0, .bit_count = 32 };
    uint32_t count = edge_encode(&params, out, 67, 1);
    uint16_t pulses = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (out[i].high_us)
            subghz_decenc_ctl.pulse_times[pulses++] = out[i].high_us;
        if (out[i].low_us && pulses > 0)
            subghz_decenc_ctl.pulse_times[pulses++] = out[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_telcoma_edge(TELCOMA_EDGE, pulses));
    TEST_ASSERT_EQUAL_UINT64(0xFF309FC0, subghz_decenc_ctl.n64_decodedvalue);

    const uint32_t biased[4] = { 140, 225, 95, 175 };
    TestPulse input[900];
    count = s508_press(input, 0x0123456789ABCDEFULL,
                       0xFEDCBA9876543210ULL, 1, false, biased);
    S508Decoder decoder;
    s508_decoder_reset(&decoder);
    bool hit = false;
    EdgeS508Signal signal;
    for (uint32_t i = 0; i < count; i++)
        hit |= s508_feed(&decoder, input[i].level, input[i].duration, &signal);
    TEST_ASSERT_TRUE(hit);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_edge_roundtrip_channels_and_validation);
    RUN_TEST(test_s508_polarities_and_biased_timing);
    RUN_TEST(test_s508_exact_replay_roundtrip);
    RUN_TEST(test_s508_rejects_invalid_pulse_and_missing_sync);
    RUN_TEST(test_m1_adapters);
    return UNITY_END();
}
