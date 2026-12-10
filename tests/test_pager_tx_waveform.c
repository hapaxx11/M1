/* See COPYING.txt for license details. */

#include "unity.h"
#include "pager_tx_waveform.h"
#include <stdio.h>
#include <string.h>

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
    RUN_TEST(test_waveform_rejects_invalid_arguments);
    return UNITY_END();
}
