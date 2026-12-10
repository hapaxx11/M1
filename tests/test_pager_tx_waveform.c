/* See COPYING.txt for license details. */

#include "unity.h"
#include "pager_tx_waveform.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static char output[32768];
static size_t output_length;

void setUp(void)
{
    memset(output, 0, sizeof(output));
    output_length = 0;
}

void tearDown(void) { }

static int append(void *context, const char *text)
{
    (void)context;
    size_t length = strlen(text);
    if (output_length + length >= sizeof(output))
        return -1;
    memcpy(output + output_length, text, length + 1U);
    output_length += length;
    return (int)length;
}

static int fail_after_header(void *context, const char *text)
{
    (void)context;
    return strstr(text, "Data:") != NULL ? -1 : 0;
}

void test_waveform_contains_complete_header_and_data_lines(void)
{
    PagerTxConfig config = {
        .protocol = PAGER_TX_PROTOCOL_POCSAG,
        .ric = 123456UL,
        .baud = 1200U,
        .function = 3U,
    };
    strcpy(config.message, "TEST 123");
    PagerTxEncoder encoder;
    TEST_ASSERT_TRUE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    TEST_ASSERT_TRUE(pager_tx_waveform_write(append, NULL, &encoder, 439987500UL));

    TEST_ASSERT_NOT_NULL(strstr(output, "Filetype: M1 SubGHz NOISE\r\n"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Frequency: 439987500\r\n"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Modulation: FSK\r\n"));
    const char *cursor = output;
    uint32_t lines = 0;
    while ((cursor = strstr(cursor, "Data:")) != NULL)
    {
        cursor += 5;
        TEST_ASSERT_TRUE(*cursor == ' ' || *cursor == '\r' || *cursor == '\n');
        if (*cursor == ' ')
            TEST_ASSERT_TRUE(cursor[1] >= '0' && cursor[1] <= '9');
        lines++;
    }
    TEST_ASSERT_GREATER_THAN_UINT32(1U, lines);
    TEST_ASSERT_EQUAL_UINT32(output_length, strlen(output));
    TEST_ASSERT_TRUE(output_length > 2U);
    TEST_ASSERT_EQUAL_STRING("\r\n", output + output_length - 2U);
}

void test_waveform_propagates_data_write_failure(void)
{
    PagerTxConfig config = {
        .protocol = PAGER_TX_PROTOCOL_FLEX,
        .ric = 12345UL,
        .baud = 1600U,
    };
    strcpy(config.message, "HELLO");
    PagerTxEncoder encoder;
    TEST_ASSERT_TRUE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    TEST_ASSERT_FALSE(pager_tx_waveform_write(fail_after_header, NULL, &encoder, 439987500UL));
}

void test_waveform_wrapping_preserves_every_duration_once(void)
{
    PagerTxConfig config = {
        .protocol = PAGER_TX_PROTOCOL_POCSAG,
        .ric = 123456UL,
        .baud = 1200U,
        .function = 3U,
    };
    memset(config.message, 'A', PAGER_TX_MESSAGE_MAX);
    config.message[PAGER_TX_MESSAGE_MAX] = '\0';
    PagerTxEncoder expected;
    TEST_ASSERT_TRUE(pager_tx_encoder_prepare(&expected, &config, 0U, 0U, 1U));
    uint32_t durations[4096];
    size_t expected_count = 0;
    for (;;)
    {
        PagerTxLevelDuration sample = pager_tx_encoder_next(&expected);
        if (sample.duration_us == 0U)
            break;
        TEST_ASSERT_LESS_THAN_UINT32(4096U, expected_count + 1U);
        durations[expected_count++] = sample.duration_us;
    }

    PagerTxEncoder encoder;
    TEST_ASSERT_TRUE(pager_tx_encoder_prepare(&encoder, &config, 0U, 0U, 1U));
    TEST_ASSERT_TRUE(pager_tx_waveform_write(append, NULL, &encoder, 439987500UL));
    size_t actual_count = 0;
    const char *line = output;
    while (line != NULL)
    {
        if (strncmp(line, "Data:", 5U) == 0)
        {
            const char *cursor = line + 5;
            while (*cursor == ' ')
            {
                char *end;
                const uint32_t value = (uint32_t)strtoul(cursor, &end, 10);
                TEST_ASSERT_TRUE(end != cursor);
                TEST_ASSERT_LESS_OR_EQUAL_UINT32(expected_count, actual_count + 1U);
                TEST_ASSERT_EQUAL_UINT32(durations[actual_count++], value);
                cursor = end;
            }
            TEST_ASSERT_TRUE(*cursor == '\0' || *cursor == '\r' || *cursor == '\n');
        }
        line = strstr(line, "\r\n");
        if (line != NULL)
            line += 2;
    }
    TEST_ASSERT_EQUAL_size_t(expected_count, actual_count);
}

void test_waveform_rejects_invalid_arguments(void)
{
    PagerTxEncoder encoder = {0};
    TEST_ASSERT_FALSE(pager_tx_waveform_write(NULL, NULL, &encoder, 1U));
    TEST_ASSERT_FALSE(pager_tx_waveform_write(append, NULL, NULL, 1U));
    TEST_ASSERT_FALSE(pager_tx_waveform_write(append, NULL, &encoder, 0U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_waveform_contains_complete_header_and_data_lines);
    RUN_TEST(test_waveform_propagates_data_write_failure);
    RUN_TEST(test_waveform_wrapping_preserves_every_duration_once);
    RUN_TEST(test_waveform_rejects_invalid_arguments);
    return UNITY_END();
}
