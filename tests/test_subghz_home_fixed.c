/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_home_fixed.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_home_fixed_reset();
}

void tearDown(void) {}

static uint32_t encode(HomeFixedProtocol protocol, uint64_t key, uint8_t bits,
                       uint32_t te, uint8_t repetitions, SubGhzRawPair *out,
                       uint32_t capacity)
{
    SubGhzKeyParams params = {
        .key_value = key, .bit_count = bits, .te = te, .te_present = te != 0,
    };
    const uint32_t required = home_fixed_required_pairs(protocol, &params,
                                                         repetitions);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(capacity, required);
    return home_fixed_encode(protocol, &params, out, capacity, repetitions);
}

static uint32_t feed_pairs(HomeFixedDecoder *decoder, HomeFixedProtocol protocol,
                           const SubGhzRawPair *pairs, uint32_t count,
                           HomeFixedSignal *last)
{
    uint32_t hits = 0;
    HomeFixedSignal ignored;
    (void)home_fixed_feed(decoder, protocol, false, 20000, &ignored);
    for (uint32_t i = 0; i < count; i++) {
        HomeFixedSignal signal;
        if (pairs[i].high_us && home_fixed_feed(decoder, protocol, true,
                                                pairs[i].high_us, &signal)) {
            hits++;
            *last = signal;
        }
        if (pairs[i].low_us && home_fixed_feed(decoder, protocol, false,
                                               pairs[i].low_us, &signal)) {
            hits++;
            *last = signal;
        }
    }
    if (home_fixed_feed(decoder, protocol, false, 40000, last)) hits++;
    return hits;
}

static void test_doorbell_repeat_te_and_waveform(void)
{
    SubGhzRawPair out[660];
    const uint32_t count = encode(HomeFixedDoorbell32, 0x92345678, 32, 480, 10,
                                  out, 660);
    TEST_ASSERT_EQUAL_UINT32(660, count);
    TEST_ASSERT_EQUAL_UINT32(1440, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(6720, out[65].low_us);
    HomeFixedDecoder decoder;
    HomeFixedSignal signal = {0};
    home_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(8, feed_pairs(&decoder, HomeFixedDoorbell32,
                                           out, count, &signal));
    TEST_ASSERT_EQUAL_UINT64(0x92345678, signal.data);
    TEST_ASSERT_EQUAL_UINT32(480, signal.te);
    TEST_ASSERT_EQUAL_UINT8(32, signal.bit_count);
}

static void test_doorbell_needs_matching_nonzero_repeat(void)
{
    SubGhzRawPair out[198];
    const uint32_t count = encode(HomeFixedDoorbell32, 0xCAFEF00D, 32, 515, 3,
                                  out, 198);
    HomeFixedDecoder decoder;
    HomeFixedSignal signal = {0};
    home_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(1, feed_pairs(&decoder, HomeFixedDoorbell32,
                                           out, count, &signal));
    home_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, feed_pairs(&decoder, HomeFixedDoorbell32,
                                           out, 66, &signal));
}

static void test_keyfinder2_mixed_width_roundtrip(void)
{
    const uint64_t keys[] = { 0x5A6, 0, 0x7FF, 0x403, 0x0AC };
    SubGhzRawPair out[110];
    for (uint8_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        const uint32_t count = encode(HomeFixedKeyFinder2, keys[i], 11, 0, 5,
                                      out, 110);
        TEST_ASSERT_EQUAL_UINT32(110, count);
        if (i == 0) {
            TEST_ASSERT_EQUAL_UINT32(1500, out[0].high_us);
            TEST_ASSERT_EQUAL_UINT32(2500, out[1].low_us);
        }
        HomeFixedDecoder decoder;
        HomeFixedSignal signal = {0};
        home_fixed_decoder_reset(&decoder);
        TEST_ASSERT_EQUAL_UINT32(5, feed_pairs(&decoder, HomeFixedKeyFinder2,
                                               out, count, &signal));
        TEST_ASSERT_EQUAL_UINT64(keys[i], signal.data);
        TEST_ASSERT_EQUAL_UINT8(keys[i] & 7, signal.button);
        TEST_ASSERT_EQUAL_UINT8(11, signal.bit_count);
    }
}

static uint32_t ht680_frame(uint64_t data, uint64_t sync, SubGhzRawPair *out)
{
    const uint64_t frame = (sync << 36) | (data & 0xFFFFFFFFFu);
    uint32_t count = 0;
    for (int8_t bit = 40; bit >= 0; bit--) {
        const bool value = ((frame >> bit) & 1u) != 0;
        out[count].high_us = value ? 260 : 663;
        out[count++].low_us = 0;
        out[count].high_us = 0;
        out[count++].low_us = value ? 850 : 434;
    }
    out[count].high_us = 0;
    out[count++].low_us = 13000;
    return count;
}

static void test_ht680_reference_and_validation(void)
{
    SubGhzRawPair out[83];
    uint32_t count = ht680_frame(0xEAA3A8EBAu, 0x15, out);
    HomeFixedDecoder decoder;
    HomeFixedSignal signal = {0};
    home_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(1, feed_pairs(&decoder, HomeFixedHt680,
                                           out, count, &signal));
    TEST_ASSERT_EQUAL_UINT64(0xEAA3A8EBAu, signal.data);
    TEST_ASSERT_EQUAL_UINT32(0xEAA3A, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(5, signal.button);

    count = ht680_frame(0xEAA3A8EBAu, 0x1F, out);
    home_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, feed_pairs(&decoder, HomeFixedHt680,
                                           out, count, &signal));
    count = ht680_frame(0xEAA3A8EBAu & ~(0xFu << 24), 0x15, out);
    home_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, feed_pairs(&decoder, HomeFixedHt680,
                                           out, count, &signal));

    const SubGhzKeyParams params = { .key_value = 0xEAA3A8EBAu, .bit_count = 36 };
    TEST_ASSERT_EQUAL_UINT32(83, home_fixed_required_pairs(
        HomeFixedHt680, &params, 1));
    TEST_ASSERT_EQUAL_UINT32(83, home_fixed_encode(
        HomeFixedHt680, &params, out, 83, 1));
    home_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(1, feed_pairs(&decoder, HomeFixedHt680,
                                           out, 83, &signal));
    TEST_ASSERT_EQUAL_UINT64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_UINT32(0xEAA3A, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(5, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0, home_fixed_encode(
        HomeFixedHt680, &params, out, 82, 1));
    const SubGhzKeyParams invalid = {
        .key_value = params.key_value & ~(0xFu << 24), .bit_count = 36
    };
    TEST_ASSERT_EQUAL_UINT32(0, home_fixed_required_pairs(
        HomeFixedHt680, &invalid, 1));
}

static void adapter_emit(bool level, uint32_t duration, uint16_t *pulses)
{
    if (*pulses == 0 && !level)
        return;
    const bool previous = ((*pulses - 1u) & 1u) == 0u;
    if (level == previous) {
        subghz_decenc_ctl.pulse_times[*pulses - 1u] += (uint16_t)duration;
    } else {
        subghz_decenc_ctl.pulse_times[(*pulses)++] = (uint16_t)duration;
    }
}

static uint16_t adapter_pulses(const SubGhzRawPair *pairs, uint32_t count)
{
    uint16_t pulses = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (pairs[i].high_us) adapter_emit(true, pairs[i].high_us, &pulses);
        if (pairs[i].low_us) adapter_emit(false, pairs[i].low_us, &pulses);
    }
    return pulses;
}

static void test_m1_adapters(void)
{
    SubGhzRawPair out[660];
    uint32_t count = encode(HomeFixedDoorbell32, 1, 32, 515, 10, out, 660);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_doorbell32(
        DOORBELL32, adapter_pulses(out, count)));
    TEST_ASSERT_EQUAL_UINT64(1, subghz_decenc_ctl.n64_decodedvalue);

    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_home_fixed_reset();
    count = encode(HomeFixedKeyFinder2, 0x5A6, 11, 0, 5, out, 660);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_keyfinder2(
        KEYFINDER2, adapter_pulses(out, count)));
    TEST_ASSERT_EQUAL_UINT64(0x5A6, subghz_decenc_ctl.n64_decodedvalue);

    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_home_fixed_reset();
    count = ht680_frame(0xEAA3A8EBAu, 0x15, out);
    const uint16_t ht680_pulses = adapter_pulses(out, count);
    TEST_ASSERT_EQUAL_UINT16(82, ht680_pulses);
    TEST_ASSERT_EQUAL_UINT16(260, subghz_decenc_ctl.pulse_times[0]);
    TEST_ASSERT_EQUAL_UINT16(850, subghz_decenc_ctl.pulse_times[1]);
    TEST_ASSERT_EQUAL_UINT16(663, subghz_decenc_ctl.pulse_times[2]);
    TEST_ASSERT_EQUAL_UINT16(434, subghz_decenc_ctl.pulse_times[3]);
    TEST_ASSERT_EQUAL_UINT16(13434,
        subghz_decenc_ctl.pulse_times[ht680_pulses - 1u]);
    HomeFixedDecoder direct;
    HomeFixedSignal direct_signal;
    home_fixed_decoder_reset(&direct);
    bool direct_hit = false;
    for (uint16_t i = 0; i < ht680_pulses; i++)
        direct_hit |= home_fixed_feed(&direct, HomeFixedHt680, (i & 1u) == 0u,
                                      subghz_decenc_ctl.pulse_times[i],
                                      &direct_signal);
    TEST_ASSERT_TRUE(direct_hit);
    subghz_home_fixed_reset();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_ht680(HT680, ht680_pulses));
    TEST_ASSERT_EQUAL_UINT64(0xEAA3A8EBAu, subghz_decenc_ctl.n64_decodedvalue);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_doorbell_repeat_te_and_waveform);
    RUN_TEST(test_doorbell_needs_matching_nonzero_repeat);
    RUN_TEST(test_keyfinder2_mixed_width_roundtrip);
    RUN_TEST(test_ht680_reference_and_validation);
    RUN_TEST(test_m1_adapters);
    return UNITY_END();
}
