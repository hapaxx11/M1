/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_live_capture.h"
#include "m1_sub_ghz_decenc.h"

#include <string.h>

static uint16_t pulses[PACKET_PULSE_COUNT_MAX];
static uint16_t count;
static uint32_t gap_total;
static unsigned decode_calls;
static bool accept;
static uint16_t observed[PACKET_PULSE_COUNT_MAX];
static uint16_t observed_count;

void setUp(void)
{
    memset(pulses, 0, sizeof(pulses));
    memset(observed, 0, sizeof(observed));
    count = 0;
    gap_total = 0;
    decode_calls = 0;
    observed_count = 0;
    accept = false;
}

void tearDown(void) {}

static bool decode_packet(uint16_t pulse_count, void *ctx)
{
    (void)ctx;
    decode_calls++;
    observed_count = pulse_count;
    memcpy(observed, pulses, pulse_count * sizeof(pulses[0]));
    return accept;
}

static uint8_t feed(uint16_t duration, bool weather)
{
    return subghz_live_capture_feed(duration, pulses, &count, &gap_total,
                                    weather, decode_packet, NULL);
}

static void feed_pair(uint16_t high, uint16_t low, bool weather)
{
    TEST_ASSERT_EQUAL_UINT8(PULSE_DET_NORMAL, feed(high, weather));
    (void)feed(low, weather);
}

void test_weather_leading_sync_survives_boundary(void)
{
    feed_pair(500, 9000, true);
    TEST_ASSERT_EQUAL_UINT16(2, count);
    TEST_ASSERT_EQUAL_UINT16(500, pulses[0]);
    TEST_ASSERT_EQUAL_UINT16(9000, pulses[1]);
    TEST_ASSERT_EQUAL_UINT32(0, decode_calls);

    for (uint8_t i = 0; i < 20; i++)
        feed_pair(500, i & 1 ? 4000 : 500, true);
    accept = true;
    TEST_ASSERT_EQUAL_UINT8(PULSE_DET_EOP, feed(9000, true));
    TEST_ASSERT_EQUAL_UINT16(43, observed_count);
    TEST_ASSERT_EQUAL_UINT16(500, observed[0]);
    TEST_ASSERT_EQUAL_UINT16(9000, observed[1]);
    TEST_ASSERT_EQUAL_UINT16(4000, observed[5]);
    TEST_ASSERT_EQUAL_UINT16(0, count);
}

void test_weather_failed_capture_does_not_accumulate_noise(void)
{
    for (uint8_t i = 0; i < 20; i++)
        feed_pair(500, 500, true);
    TEST_ASSERT_EQUAL_UINT8(PULSE_DET_NORMAL, feed(9000, true));
    TEST_ASSERT_EQUAL_UINT32(1, decode_calls);
    TEST_ASSERT_EQUAL_UINT16(41, observed_count);
    TEST_ASSERT_EQUAL_UINT16(2, count);
    TEST_ASSERT_EQUAL_UINT16(500, pulses[0]);
    TEST_ASSERT_EQUAL_UINT16(9000, pulses[1]);
}

void test_megacode_long_data_spaces_stay_in_packet(void)
{
    for (uint8_t i = 0; i < 24; i++)
        feed_pair(1000, i == 10 ? 5000 : (i == 20 ? 8000 : 2000), false);
    TEST_ASSERT_EQUAL_UINT16(48, count);
    TEST_ASSERT_EQUAL_UINT16(1000, pulses[0]);
    TEST_ASSERT_EQUAL_UINT16(5000, pulses[21]);
    TEST_ASSERT_EQUAL_UINT16(8000, pulses[41]);

    accept = true;
    TEST_ASSERT_EQUAL_UINT8(PULSE_DET_EOP, feed(24000, false));
    TEST_ASSERT_EQUAL_UINT16(49, observed_count);
    TEST_ASSERT_EQUAL_UINT16(0, count);
}

void test_long_boundary_retains_sync_pair_for_next_packet(void)
{
    for (uint8_t i = 0; i < 20; i++)
        feed_pair(300, 300, false);
    TEST_ASSERT_EQUAL_UINT8(PULSE_DET_NORMAL, feed(25000, false));
    TEST_ASSERT_EQUAL_UINT16(2, count);
    TEST_ASSERT_EQUAL_UINT16(300, pulses[0]);
    TEST_ASSERT_EQUAL_UINT16(25000, pulses[1]);
    TEST_ASSERT_EQUAL_UINT32(1, decode_calls);
}

void test_short_noise_and_overflow_reset_capture(void)
{
    feed_pair(400, 400, false);
    TEST_ASSERT_EQUAL_UINT8(PULSE_DET_NORMAL, feed(20, false));
    TEST_ASSERT_EQUAL_UINT16(0, count);
    TEST_ASSERT_EQUAL_UINT8(PULSE_DET_NORMAL, feed(30, false));
    TEST_ASSERT_EQUAL_UINT32(50, gap_total);
}

void test_high_rate_profile_retains_short_symbols(void)
{
    for (uint8_t i = 0; i < 20; i++) {
        TEST_ASSERT_EQUAL_UINT8(PULSE_DET_NORMAL,
            subghz_live_capture_feed_ext(13, pulses, &count, &gap_total, false,
                                         5, decode_packet, NULL));
        TEST_ASSERT_EQUAL_UINT8(PULSE_DET_NORMAL,
            subghz_live_capture_feed_ext(13, pulses, &count, &gap_total, false,
                                         5, decode_packet, NULL));
    }
    accept = true;
    TEST_ASSERT_EQUAL_UINT8(PULSE_DET_EOP,
        subghz_live_capture_feed_ext(4000, pulses, &count, &gap_total, false,
                                     5, decode_packet, NULL));
    TEST_ASSERT_EQUAL_UINT16(41, observed_count);
    TEST_ASSERT_EQUAL_UINT16(13, observed[0]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_weather_leading_sync_survives_boundary);
    RUN_TEST(test_weather_failed_capture_does_not_accumulate_noise);
    RUN_TEST(test_megacode_long_data_spaces_stay_in_packet);
    RUN_TEST(test_long_boundary_retains_sync_pair_for_next_packet);
    RUN_TEST(test_short_noise_and_overflow_reset_capture);
    RUN_TEST(test_high_rate_profile_retains_short_symbols);
    return UNITY_END();
}
