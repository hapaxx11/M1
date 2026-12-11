/* See COPYING.txt for license details. */

#include "unity.h"
#include "pager_transmitter.h"
#include "pocsag_receiver.h"
#include <string.h>

void setUp(void) { }
void tearDown(void) { }

static PagerTxConfig make_config(uint16_t baud, bool inverted)
{
    PagerTxConfig config = {
        .protocol = PAGER_TX_PROTOCOL_POCSAG,
        .ric = 123456UL,
        .baud = baud,
        .function = 3U,
        .inverted = inverted,
    };
    strcpy(config.message, "TEST 123");
    return config;
}

static void assert_config_roundtrip(PagerTxConfig config)
{
    PagerTxEncoder encoder;
    TEST_ASSERT_TRUE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));

    pocsag_receiver_t receiver;
    pocsag_receiver_reset(&receiver);
    pocsag_message_t decoded;
    bool found = false;
    uint32_t durations = 0;
    for (;;)
    {
        PagerTxLevelDuration sample = pager_tx_encoder_next(&encoder);
        if (sample.duration_us == 0U)
            break;
        TEST_ASSERT_LESS_THAN_UINT32(65536U, sample.duration_us);
        durations++;
        TEST_ASSERT_LESS_THAN_UINT32(4096U, durations);
        if (pocsag_receiver_feed(&receiver, sample.level, (uint16_t)sample.duration_us) &&
            pocsag_receiver_take_message(&receiver, &decoded))
            found = true;
    }
    if (pocsag_receiver_take_message(&receiver, &decoded))
        found = true;

    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL(PAGER_PROTOCOL_POCSAG, decoded.protocol);
    TEST_ASSERT_EQUAL_UINT32(config.ric, decoded.ric);
    TEST_ASSERT_EQUAL_UINT8(config.function, decoded.function);
    TEST_ASSERT_EQUAL_UINT16(config.baud, decoded.baud);
    if (config.function == 1U)
        TEST_ASSERT_EQUAL_STRING("", decoded.text);
    else
        TEST_ASSERT_EQUAL_STRING(config.message, decoded.text);
}

static void assert_roundtrip(uint16_t baud, bool inverted)
{
    assert_config_roundtrip(make_config(baud, inverted));
}

void test_pocsag_roundtrip_all_rates_and_polarities(void)
{
    static const uint16_t rates[] = { 512U, 1200U, 2400U };
    for (uint8_t i = 0; i < 3U; i++)
    {
        assert_roundtrip(rates[i], false);
        assert_roundtrip(rates[i], true);
    }
}

void test_numeric_and_tone_functions_roundtrip(void)
{
    PagerTxConfig numeric = make_config(1200U, false);
    numeric.function = 0U;
    strcpy(numeric.message, "123 *U -)(");
    PagerTxEncoder numeric_encoder;
    TEST_ASSERT_TRUE(pager_tx_encoder_prepare(&numeric_encoder, &numeric, 0U, 0U, 1U));
    TEST_ASSERT_EQUAL_HEX8(0x8, (numeric_encoder.u.pocsag.words[20] >> 27) & 0x0FU);
    TEST_ASSERT_EQUAL_HEX8(0x4, (numeric_encoder.u.pocsag.words[20] >> 23) & 0x0FU);
    TEST_ASSERT_EQUAL_HEX8(0xC, (numeric_encoder.u.pocsag.words[20] >> 19) & 0x0FU);
    assert_config_roundtrip(numeric);

    PagerTxConfig tone = make_config(1200U, false);
    tone.function = 1U;
    strcpy(tone.message, "Tone-only page");
    assert_config_roundtrip(tone);

    PagerTxConfig invalid = make_config(1200U, false);
    invalid.function = 0U;
    PagerTxEncoder encoder;
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &invalid, 0U, 0U, 1U));
}

void test_long_message_uses_bounded_three_batch_layout(void)
{
    PagerTxConfig config = make_config(1200U, false);
    config.ric = 7U;
    memset(config.message, 'A', PAGER_TX_MESSAGE_MAX);
    config.message[PAGER_TX_MESSAGE_MAX] = '\0';
    PagerTxEncoder encoder;
    TEST_ASSERT_TRUE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    TEST_ASSERT_EQUAL_size_t(69U, encoder.u.pocsag.word_count);
}

void test_invalid_configs_are_rejected(void)
{
    PagerTxEncoder encoder;
    PagerTxConfig config = make_config(1200U, false);
    config.message[0] = '\0';
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));

    config = make_config(1200U, false);
    memset(config.message, 'X', PAGER_TX_MESSAGE_MAX + 1U);
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));

    config = make_config(1201U, false);
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    config = make_config(1200U, false);
    config.ric = PAGER_TX_POCSAG_RIC_MAX + 1UL;
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    config = make_config(1200U, false);
    config.function = 4U;
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    TEST_ASSERT_FALSE(pager_tx_encoder_prepare(NULL, &config, 0U, 0U, 1U));
}

void test_completed_stream_has_no_more_samples(void)
{
    PagerTxConfig config = make_config(2400U, false);
    PagerTxEncoder encoder;
    TEST_ASSERT_TRUE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    uint32_t count = 0;
    while (pager_tx_encoder_next(&encoder).duration_us != 0U)
        TEST_ASSERT_LESS_THAN_UINT32(4096U, ++count);
    TEST_ASSERT_EQUAL_UINT32(0U, pager_tx_encoder_next(&encoder).duration_us);
}

void test_received_pocsag_prefills_settings_without_copying_text(void)
{
    PagerTxConfig config = {
        .protocol = PAGER_TX_PROTOCOL_FLEX,
        .ric = 1U,
        .baud = 1600U,
        .inverted = true,
    };
    strcpy(config.message, "KEEP");
    const pager_message_t message = {
        .protocol = PAGER_PROTOCOL_POCSAG,
        .ric = 456789UL,
        .function = 2U,
        .baud = 2400U,
        .frequency_hz = 433920000UL,
    };
    TEST_ASSERT_TRUE(pager_tx_config_from_message(&config, &message));
    TEST_ASSERT_EQUAL(PAGER_TX_PROTOCOL_POCSAG, config.protocol);
    TEST_ASSERT_EQUAL_UINT32(message.ric, config.ric);
    TEST_ASSERT_EQUAL_UINT16(message.baud, config.baud);
    TEST_ASSERT_EQUAL_UINT8(message.function, config.function);
    TEST_ASSERT_TRUE(config.inverted);
    TEST_ASSERT_EQUAL_STRING("KEEP", config.message);
    TEST_ASSERT_EQUAL_INT16(17, pocsag_pager_channel_find_hz(message.frequency_hz));
    TEST_ASSERT_EQUAL_INT16(-1, pocsag_pager_channel_find_hz(1U));
}

void test_received_flex_prefills_supported_modes(void)
{
    PagerTxConfig config = {
        .protocol = PAGER_TX_PROTOCOL_POCSAG,
        .ric = 1U,
        .baud = 1200U,
        .function = 2U,
    };
    strcpy(config.message, "KEEP");
    pager_message_t message = {
        .protocol = PAGER_PROTOCOL_FLEX,
        .ric = 12345UL,
        .baud = 1600U,
        .levels = 2U,
    };
    TEST_ASSERT_TRUE(pager_tx_config_from_message(&config, &message));
    TEST_ASSERT_EQUAL(PAGER_TX_PROTOCOL_FLEX, config.protocol);
    TEST_ASSERT_EQUAL_UINT32(message.ric, config.ric);
    TEST_ASSERT_EQUAL_UINT16(1600U, config.baud);
    TEST_ASSERT_EQUAL_UINT8(2U, config.function);
    TEST_ASSERT_EQUAL_STRING("KEEP", config.message);

    message.baud = 3200U;
    TEST_ASSERT_FALSE(pager_tx_config_from_message(&config, &message));
    message.levels = 4U;
    TEST_ASSERT_TRUE(pager_tx_config_from_message(&config, &message));
    TEST_ASSERT_EQUAL_UINT16(3200U, config.baud);
    message.baud = 6400U;
    TEST_ASSERT_TRUE(pager_tx_config_from_message(&config, &message));
    TEST_ASSERT_EQUAL_UINT16(6400U, config.baud);
    message.baud = 1600U;
    TEST_ASSERT_FALSE(pager_tx_config_from_message(&config, &message));
    message.ric = 0U;
    TEST_ASSERT_FALSE(pager_tx_config_from_message(&config, &message));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_pocsag_roundtrip_all_rates_and_polarities);
    RUN_TEST(test_numeric_and_tone_functions_roundtrip);
    RUN_TEST(test_received_pocsag_prefills_settings_without_copying_text);
    RUN_TEST(test_received_flex_prefills_supported_modes);
    RUN_TEST(test_long_message_uses_bounded_three_batch_layout);
    RUN_TEST(test_invalid_configs_are_rejected);
    RUN_TEST(test_completed_stream_has_no_more_samples);
    return UNITY_END();
}
