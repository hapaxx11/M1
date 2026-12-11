/* See COPYING.txt for license details. */

#include "unity.h"
#include "pager_transmitter.h"
#include "flex_receiver.h"
#include "subghz_flex4_serial.h"
#include "pager_flex4_selftest.h"
#include <string.h>

static pager_message_t captured[4];
static uint8_t captured_count;

void setUp(void)
{
    memset(captured, 0, sizeof(captured));
    captured_count = 0;
}

void tearDown(void) { }

static void capture_message(void *context, const pager_message_t *message)
{
    (void)context;
    if (captured_count < 4U)
        captured[captured_count++] = *message;
}

static PagerTxConfig make_config(bool inverted)
{
    PagerTxConfig config = {
        .protocol = PAGER_TX_PROTOCOL_FLEX,
        .ric = 12345UL,
        .baud = 1600U,
        .inverted = inverted,
    };
    strcpy(config.message, "HELLO");
    return config;
}

static void assert_roundtrip(const PagerTxConfig *config)
{
    PagerTxEncoder encoder;
    TEST_ASSERT_TRUE(pager_tx_encoder_prepare(&encoder, config, 2U, 7U, 3U));

    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t now_ms = 0;
    uint32_t samples = 0;
    for (;;)
    {
        PagerTxLevelDuration sample = pager_tx_encoder_next(&encoder);
        if (sample.duration_us == 0U)
            break;
        TEST_ASSERT_LESS_THAN_UINT32(65536U, sample.duration_us);
        TEST_ASSERT_LESS_THAN_UINT32(8192U, ++samples);
        flex_receiver_feed(&receiver, sample.level, (uint16_t)sample.duration_us, now_ms);
        now_ms += sample.duration_us / 1000U;
    }

    TEST_ASSERT_EQUAL_UINT8(1, captured_count);
    TEST_ASSERT_EQUAL(PAGER_PROTOCOL_FLEX, captured[0].protocol);
    TEST_ASSERT_EQUAL_UINT32(config->ric, captured[0].ric);
    TEST_ASSERT_EQUAL_UINT16(1600U, captured[0].baud);
    TEST_ASSERT_EQUAL_UINT8(2U, captured[0].levels);
    TEST_ASSERT_EQUAL_STRING(config->message, captured[0].text);
    TEST_ASSERT_FALSE(captured[0].partial);
}

void test_flex_roundtrip_standard_and_inverted_polarity(void)
{
    PagerTxConfig config = make_config(false);
    assert_roundtrip(&config);
    captured_count = 0;
    config = make_config(true);
    assert_roundtrip(&config);
}

void test_flex_maximum_message_roundtrip(void)
{
    PagerTxConfig config = make_config(false);
    for (uint8_t i = 0; i < PAGER_TX_MESSAGE_MAX; i++)
        config.message[i] = (char)('A' + i % 26U);
    config.message[PAGER_TX_MESSAGE_MAX] = '\0';
    assert_roundtrip(&config);
}

static void assert_four_level_roundtrip(uint16_t baud, bool inverted)
{
    PagerTxConfig config = make_config(inverted);
    config.baud = baud;
    strcpy(config.message, baud == 3200U ? "FOUR3200" : "FOUR6400");
    PagerTxEncoder encoder;
    TEST_ASSERT_TRUE(pager_tx_config_is_flex4(&config));
    TEST_ASSERT_TRUE(pager_tx_encoder_prepare(&encoder, &config, 2U, 7U, 3U));
    TEST_ASSERT_EQUAL_UINT32(baud == 3200U ? 1024U : 1738U, encoder.u.flex.byte_count);
    TEST_ASSERT_EQUAL_UINT32(0U, pager_tx_encoder_next(&encoder).duration_us);

    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    for (size_t bit = 0; bit < FLEX_TX_HEADER_BYTES * 8U; bit++)
    {
        const bool level = ((encoder.u.flex.bytes[bit / 8U] >>
                             (7U - bit % 8U)) & 1U) != 0U;
        flex_receiver_feed_symbol(&receiver, level ? 3U : 0U, 1000U);
    }
    TEST_ASSERT_EQUAL(FLEX_RX_SYNC2, receiver.state);
    TEST_ASSERT_EQUAL_UINT16(baud / 2U, receiver.baud);
    TEST_ASSERT_EQUAL_UINT8(4U, receiver.levels);
    for (size_t bit = FLEX_TX_HEADER_BYTES * 8U;
         bit < encoder.u.flex.byte_count * 8U; bit += 2U)
    {
        const bool first = ((encoder.u.flex.bytes[bit / 8U] >>
                             (7U - bit % 8U)) & 1U) != 0U;
        const bool second = ((encoder.u.flex.bytes[(bit + 1U) / 8U] >>
                              (7U - (bit + 1U) % 8U)) & 1U) != 0U;
        flex_receiver_feed_symbol(&receiver,
                                  subghz_flex4_symbol_from_bits(first, second), 1000U);
    }

    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_EQUAL(PAGER_PROTOCOL_FLEX, captured[0].protocol);
    TEST_ASSERT_EQUAL_UINT32(config.ric, captured[0].ric);
    TEST_ASSERT_EQUAL_UINT16(baud, captured[0].baud);
    TEST_ASSERT_EQUAL_UINT8(4U, captured[0].levels);
    TEST_ASSERT_EQUAL_STRING(config.message, captured[0].text);
    TEST_ASSERT_FALSE(captured[0].partial);
}

void test_flex4_3200_and_6400_roundtrip_through_symbol_receiver(void)
{
    assert_four_level_roundtrip(3200U, false);
    captured_count = 0;
    assert_four_level_roundtrip(6400U, false);
    captured_count = 0;
    assert_four_level_roundtrip(6400U, true);
}

void test_flex4_diagnostic_loopback_covers_both_rates(void)
{
    TEST_ASSERT_TRUE(pager_flex4_loopback_selftest(3200U));
    TEST_ASSERT_TRUE(pager_flex4_loopback_selftest(6400U));
    TEST_ASSERT_FALSE(pager_flex4_loopback_selftest(1600U));
}

void test_invalid_flex_configs_are_rejected(void)
{
    PagerTxEncoder encoder;
    PagerTxConfig config = make_config(false);
    config.ric = 0U;
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    config = make_config(false);
    config.ric = PAGER_TX_FLEX_CAPCODE_MAX + 1UL;
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    config = make_config(false);
    config.baud = 1000U;
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    config = make_config(false);
    config.message[0] = '\0';
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    config = make_config(false);
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 15U, 0U, 1U));
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 128U, 1U));
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 64U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_flex_roundtrip_standard_and_inverted_polarity);
    RUN_TEST(test_flex_maximum_message_roundtrip);
    RUN_TEST(test_flex4_3200_and_6400_roundtrip_through_symbol_receiver);
    RUN_TEST(test_flex4_diagnostic_loopback_covers_both_rates);
    RUN_TEST(test_invalid_flex_configs_are_rejected);
    return UNITY_END();
}
