/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_rogue_fixed.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_rogue_fixed_reset();
}

void tearDown(void) {}

static uint32_t encode(RogueFixedProtocol protocol, uint64_t key, uint8_t bits,
                       uint32_t te, uint8_t button, uint8_t repetitions,
                       SubGhzRawPair *out, uint32_t capacity)
{
    SubGhzKeyParams params = {
        .key_value = key, .bit_count = bits, .te = te, .btn = button,
    };
    const uint32_t required = rogue_fixed_required_pairs(protocol, &params,
                                                          repetitions);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(capacity, required);
    return rogue_fixed_encode(protocol, &params, out, capacity, repetitions);
}

static uint32_t feed_pairs(RogueFixedDecoder *decoder,
                           RogueFixedProtocol protocol,
                           const SubGhzRawPair *pairs, uint32_t count,
                           RogueFixedSignal *last)
{
    uint32_t hits = 0;
    if (protocol == RogueFixedFreezer) {
        RogueFixedSignal ignored;
        (void)rogue_fixed_feed(decoder, protocol, false, 20000, &ignored);
    }
    for (uint32_t i = 0; i < count; i++) {
        RogueFixedSignal signal;
        if (pairs[i].high_us && rogue_fixed_feed(decoder, protocol, true,
                                                 pairs[i].high_us, &signal)) {
            hits++;
            *last = signal;
        }
        if (pairs[i].low_us && rogue_fixed_feed(decoder, protocol, false,
                                                pairs[i].low_us, &signal)) {
            hits++;
            *last = signal;
        }
    }
    RogueFixedSignal signal;
    if (rogue_fixed_feed(decoder, protocol, false, 40000, &signal)) {
        hits++;
        *last = signal;
    }
    return hits;
}

static void test_freezer_repeat_fields_and_waveform(void)
{
    const uint64_t keys[] = { 0xC31C1F, 1, 0xFFFFFF, 0x5A5A5A };
    SubGhzRawPair out[150];
    for (uint8_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        const uint32_t count = encode(RogueFixedFreezer, keys[i], 24, 0, 0, 3,
                                      out, 150);
        TEST_ASSERT_EQUAL_UINT32(150, count);
        TEST_ASSERT_EQUAL_UINT32(250, out[0].high_us);
        TEST_ASSERT_EQUAL_UINT32(9000, out[49].low_us);
        RogueFixedDecoder decoder;
        RogueFixedSignal signal = {0};
        rogue_fixed_decoder_reset(&decoder);
        TEST_ASSERT_EQUAL_UINT32(2, feed_pairs(&decoder, RogueFixedFreezer,
                                               out, count, &signal));
        TEST_ASSERT_EQUAL_UINT64(keys[i], signal.data);
        TEST_ASSERT_EQUAL_UINT32((keys[i] >> 4) & 0xFFFFF, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(keys[i] & 0xF, signal.button);
    }
}

static void test_freezer_requires_matching_repeat(void)
{
    SubGhzRawPair out[100];
    uint32_t count = encode(RogueFixedFreezer, 0xC31C1F, 24, 0, 0, 1,
                            out, 100);
    RogueFixedDecoder decoder;
    RogueFixedSignal signal = {0};
    rogue_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, feed_pairs(&decoder, RogueFixedFreezer,
                                           out, count, &signal));

    count = encode(RogueFixedFreezer, 0xC31C1F, 24, 0, 0, 2, out, 100);
    out[60].high_us = 1170;
    rogue_fixed_decoder_reset(&decoder);
    TEST_ASSERT_LESS_THAN_UINT32(2, feed_pairs(&decoder, RogueFixedFreezer,
                                               out, count, &signal));
}

static void test_faac_measured_te_and_waveform(void)
{
    const uint32_t tes[] = { 400, 345, 455, 0 };
    SubGhzRawPair out[78];
    for (uint8_t i = 0; i < sizeof(tes) / sizeof(tes[0]); i++) {
        const uint32_t count = encode(RogueFixedFaacTm, 0xA5C, 12, tes[i], 0,
                                      3, out, 78);
        TEST_ASSERT_EQUAL_UINT32(78, count);
        const uint32_t expected_te = tes[i] > 100 && tes[i] < 1000 ? tes[i] : 400;
        TEST_ASSERT_EQUAL_UINT32(expected_te * 35, out[0].low_us);
        TEST_ASSERT_EQUAL_UINT32(expected_te, out[1].high_us);
        RogueFixedDecoder decoder;
        RogueFixedSignal signal = {0};
        rogue_fixed_decoder_reset(&decoder);
        TEST_ASSERT_EQUAL_UINT32(2, feed_pairs(&decoder, RogueFixedFaacTm,
                                               out, count, &signal));
        TEST_ASSERT_EQUAL_UINT64(0xA5C, signal.data);
        TEST_ASSERT_EQUAL_UINT32(expected_te, signal.te);
        TEST_ASSERT_EQUAL_UINT8(12, signal.bit_count);
    }
}

static void test_faac_rejects_other_lengths_and_came_timing(void)
{
    SubGhzRawPair out[26];
    const uint32_t count = encode(RogueFixedFaacTm, 0xA5C, 12, 400, 0, 1,
                                  out, 26);
    out[3].high_us = 640;
    out[3].low_us = 320;
    RogueFixedDecoder decoder;
    RogueFixedSignal signal;
    rogue_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, feed_pairs(&decoder, RogueFixedFaacTm,
                                           out, count, &signal));
    const SubGhzKeyParams invalid = { .key_value = 0xA5C, .bit_count = 24 };
    TEST_ASSERT_EQUAL_UINT32(0, rogue_fixed_encode(
        RogueFixedFaacTm, &invalid, out, 26, 1));
}

static void test_proteco_roundtrip_buttons_and_guard(void)
{
    SubGhzRawPair out[500];
    uint32_t count = encode(RogueFixedProteco, 0xDF2396, 24, 0, 0, 10,
                            out, 500);
    TEST_ASSERT_EQUAL_UINT32(500, count);
    TEST_ASSERT_EQUAL_UINT32(9020, out[0].low_us);
    TEST_ASSERT_EQUAL_UINT32(440, out[1].high_us);
    RogueFixedDecoder decoder;
    RogueFixedSignal signal = {0};
    rogue_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(10, feed_pairs(&decoder, RogueFixedProteco,
                                            out, count, &signal));
    TEST_ASSERT_EQUAL_UINT64(0xDF2396, signal.data);
    TEST_ASSERT_EQUAL_UINT32(0x37C8E5, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);

    const uint8_t buttons[] = { 1, 2, 3, 4 };
    const uint64_t expected[] = { 0xDF2396, 0xDF2394, 0xDF2395, 0xDF2397 };
    for (uint8_t i = 0; i < 4; i++) {
        count = encode(RogueFixedProteco, 0xDF2396, 24, 0, buttons[i], 1,
                       out, 500);
        rogue_fixed_decoder_reset(&decoder);
        TEST_ASSERT_EQUAL_UINT32(1, feed_pairs(&decoder, RogueFixedProteco,
                                               out, count, &signal));
        TEST_ASSERT_EQUAL_UINT64(expected[i], signal.data);
        TEST_ASSERT_EQUAL_UINT8(buttons[i], signal.button);
    }

    count = encode(RogueFixedProteco, 0xDF2396, 24, 0, 0, 1, out, 500);
    out[0].low_us = 24320;
    rogue_fixed_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, feed_pairs(&decoder, RogueFixedProteco,
                                           out, count, &signal));
}

static uint16_t adapter_pulses(const SubGhzRawPair *pairs, uint32_t count)
{
    uint16_t pulses = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (pairs[i].high_us)
            subghz_decenc_ctl.pulse_times[pulses++] = pairs[i].high_us;
        if (pairs[i].low_us && pulses > 0)
            subghz_decenc_ctl.pulse_times[pulses++] = pairs[i].low_us;
    }
    return pulses;
}

static void test_m1_adapters(void)
{
    SubGhzRawPair out[150];
    uint32_t count = encode(RogueFixedFreezer, 0xC31C1F, 24, 0, 0, 3,
                            out, 150);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_freezer(
        FREEZER, adapter_pulses(out, count)));
    TEST_ASSERT_EQUAL_UINT64(0xC31C1F, subghz_decenc_ctl.n64_decodedvalue);

    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_rogue_fixed_reset();
    count = encode(RogueFixedFaacTm, 0xA5C, 12, 400, 0, 3, out, 150);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_faac_tm(
        FAAC_TM, adapter_pulses(out, count)));
    TEST_ASSERT_EQUAL_UINT64(0xA5C, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(400, subghz_decenc_ctl.ndecodeddelay);

    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_rogue_fixed_reset();
    count = encode(RogueFixedProteco, 0xDF2396, 24, 0, 0, 3, out, 150);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_proteco(
        PROTECO, adapter_pulses(out, count)));
    TEST_ASSERT_EQUAL_UINT64(0xDF2396, subghz_decenc_ctl.n64_decodedvalue);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_freezer_repeat_fields_and_waveform);
    RUN_TEST(test_freezer_requires_matching_repeat);
    RUN_TEST(test_faac_measured_te_and_waveform);
    RUN_TEST(test_faac_rejects_other_lengths_and_came_timing);
    RUN_TEST(test_proteco_roundtrip_buttons_and_guard);
    RUN_TEST(test_m1_adapters);
    return UNITY_END();
}
