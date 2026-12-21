/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_belkorn.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_belkorn_reset();
}

void tearDown(void) {}

static uint32_t feed_pairs(BelKornDecoder *decoder, const SubGhzRawPair *pairs,
                           uint32_t count, BelKornSignal *last)
{
    uint32_t hits = 0;
    BelKornSignal ignored;
    (void)belkorn_feed(decoder, false, 10000, &ignored);
    for (uint32_t i = 0; i < count; i++) {
        BelKornSignal signal;
        if (pairs[i].high_us && belkorn_feed(decoder, true, pairs[i].high_us,
                                             &signal)) {
            hits++;
            *last = signal;
        }
        if (pairs[i].low_us && belkorn_feed(decoder, false, pairs[i].low_us,
                                            &signal)) {
            hits++;
            *last = signal;
        }
    }
    return hits;
}

static void test_origin_and_counter_recovery_is_exhaustive(void)
{
    for (uint32_t counter = 0; counter <= 0xFFFFu; counter++) {
        uint64_t data, data2;
        TEST_ASSERT_TRUE(belkorn_create_data(0x789ABCDEFu, 4, counter,
                                             &data, &data2));
        BelKornSignal signal;
        TEST_ASSERT_TRUE(belkorn_decode_key(data, data2, &signal));
        TEST_ASSERT_EQUAL_UINT16(counter, signal.counter);
        TEST_ASSERT_EQUAL_UINT32(0x89ABCDEFu, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(4, signal.button);
    }
}

static void test_both_formats_and_next_counter_tx(void)
{
    const uint16_t counters[] = { 0, 1, 0x0144, 0x0145, 0x0146, 0xFFFF };
    SubGhzRawPair out[1080];
    for (uint8_t i = 0; i < sizeof(counters) / sizeof(counters[0]); i++) {
        uint64_t data, data2;
        TEST_ASSERT_TRUE(belkorn_create_data(0x12345678, 2, counters[i],
                                             &data, &data2));
        BelKornSignal captured;
        TEST_ASSERT_TRUE(belkorn_decode_key(data, data2, &captured));
        SubGhzKeyParams params = { .bit_count = 118, .key_value = data, .btn = 4 };
        for (uint8_t byte = 0; byte < 8u; byte++)
            params.extra[byte] = data2 >> (56u - byte * 8u);
        TEST_ASSERT_EQUAL_UINT32(1080, belkorn_required_pairs(&params, 3));
        const uint32_t count = belkorn_encode(&params, out, 1080, 3);
        TEST_ASSERT_EQUAL_UINT32(1080, count);
        TEST_ASSERT_EQUAL_UINT32(962, out[0].high_us);
        TEST_ASSERT_EQUAL_UINT32(481, out[1].low_us);
        TEST_ASSERT_EQUAL_UINT32(7696, out[119].low_us);

        BelKornDecoder decoder;
        BelKornSignal signal = {0};
        belkorn_decoder_reset(&decoder);
        TEST_ASSERT_EQUAL_UINT32(9, feed_pairs(&decoder, out, count, &signal));
        TEST_ASSERT_EQUAL_UINT16((uint16_t)(counters[i] + 1u), signal.counter);
        TEST_ASSERT_EQUAL_UINT32(0x12345678, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(4, signal.button);
    }
}

static void test_rejects_bad_sync_buttons_and_timing(void)
{
    uint64_t data, data2;
    TEST_ASSERT_TRUE(belkorn_create_data(0x12345678, 2, 0x10, &data, &data2));
    BelKornSignal signal;
    TEST_ASSERT_FALSE(belkorn_decode_key(data ^ (1ULL << 60), data2, &signal));
    TEST_ASSERT_FALSE(belkorn_decode_key(data, data2 & ~0x3Fu, &signal));
    TEST_ASSERT_FALSE(belkorn_decode_key(data, data2 | 3u, &signal));

    SubGhzKeyParams params = { .bit_count = 118, .key_value = data };
    for (uint8_t i = 0; i < 8u; i++) params.extra[i] = data2 >> (56u - i * 8u);
    SubGhzRawPair out[360];
    uint32_t count = belkorn_encode(&params, out, 360, 1);
    out[20].high_us = 700;
    BelKornDecoder decoder;
    belkorn_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(0, feed_pairs(&decoder, out, 120, &signal));
    belkorn_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(2, feed_pairs(&decoder, out, count, &signal));
}

static void test_m1_adapter(void)
{
    uint64_t data, data2;
    TEST_ASSERT_TRUE(belkorn_create_data(0x12345678, 0x20, 0x0204,
                                         &data, &data2));
    SubGhzKeyParams params = { .bit_count = 118, .key_value = data };
    for (uint8_t i = 0; i < 8u; i++) params.extra[i] = data2 >> (56u - i * 8u);
    SubGhzRawPair out[1080];
    const uint32_t count = belkorn_encode(&params, out, 1080, 3);
    uint16_t pulses = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (out[i].high_us)
            subghz_decenc_ctl.pulse_times[pulses++] = out[i].high_us;
        if (out[i].low_us && pulses > 0)
            subghz_decenc_ctl.pulse_times[pulses++] = out[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_belkorn(BELKORN, pulses));
    TEST_ASSERT_EQUAL_UINT32(0x12345678, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT16(0x0205, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(0x20, subghz_decenc_ctl.n8_buttonid);
    uint64_t expected_data, expected_data2;
    TEST_ASSERT_TRUE(belkorn_create_data(0x12345678, 0x20, 0x0205,
                                         &expected_data, &expected_data2));
    TEST_ASSERT_EQUAL_UINT64(expected_data2, subghz_decenc_ctl.n32_key2);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_origin_and_counter_recovery_is_exhaustive);
    RUN_TEST(test_both_formats_and_next_counter_tx);
    RUN_TEST(test_rejects_bad_sync_buttons_and_timing);
    RUN_TEST(test_m1_adapter);
    return UNITY_END();
}
