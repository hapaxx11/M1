#include "unity.h"
#include "pocsag_receiver.h"

#include <string.h>

#define TEST_SYNC_WORD 0x7CD215D8UL
#define TEST_IDLE_WORD 0x7A89C197UL
#define TEST_BCH_GENERATOR 0x769U

static uint32_t test_sync_error_mask;

void setUp(void)
{
    test_sync_error_mask = 0U;
}
void tearDown(void) { }

static uint8_t reverse_nibble_test(uint8_t value)
{
    value = (uint8_t)(((value & 0x5U) << 1) | ((value & 0xAU) >> 1));
    return (uint8_t)(((value & 0x3U) << 2) | ((value & 0xCU) >> 2));
}

static uint32_t make_address_word(uint32_t ric, uint8_t function)
{
    return ((ric >> 3) << 13) | ((uint32_t)(function & 3U) << 11);
}

static uint32_t protect_codeword(uint32_t word)
{
    uint32_t value = word >> 1;
    for (int8_t bit = 30; bit >= 10; --bit)
    {
        if ((value & (1UL << bit)) != 0U)
            value ^= TEST_BCH_GENERATOR << (bit - 10);
    }

    word |= (value & 0x3FFU) << 1;
    uint32_t parity = word;
    parity ^= parity >> 16;
    parity ^= parity >> 8;
    parity ^= parity >> 4;
    parity ^= parity >> 2;
    parity ^= parity >> 1;
    if ((parity & 1U) != 0U)
        word |= 1U;
    return word;
}

static uint32_t make_numeric_word(const char *digits)
{
    uint32_t payload = 0;
    for (uint8_t i = 0; i < 5U; ++i)
    {
        uint8_t digit = (uint8_t)(digits[i] - '0');
        payload |= (uint32_t)reverse_nibble_test(digit) << (16U - (uint32_t)i * 4U);
    }
    return 0x80000000UL | (payload << 11);
}

static uint32_t make_alphanumeric_word(const char *text, uint16_t offset)
{
    uint32_t payload = 0;
    size_t text_length = strlen(text);
    for (uint8_t i = 0; i < 20U; ++i)
    {
        uint16_t absolute_bit = (uint16_t)(offset + i);
        uint16_t character = (uint16_t)(absolute_bit / 7U);
        uint8_t bit = (uint8_t)(absolute_bit % 7U);
        if (character < text_length && ((text[character] >> bit) & 1U))
            payload |= 1UL << (19U - i);
    }
    return 0x80000000UL | (payload << 11);
}

static void append_word(uint8_t *bits, uint32_t *bit_count, uint32_t word)
{
    for (int8_t i = 31; i >= 0; --i)
        bits[(*bit_count)++] = (uint8_t)((word >> (uint8_t)i) & 1U);
}

static bool feed_stream(pocsag_receiver_t *receiver, const uint8_t *bits,
                        uint32_t bit_count, uint16_t period)
{
    uint32_t run = 1U;
    for (uint32_t i = 1; i <= bit_count; ++i)
    {
        if (i < bit_count && bits[i] == bits[i - 1U])
        {
            run++;
            continue;
        }
        if (pocsag_receiver_feed(receiver, bits[i - 1U] == 0U,
                                 (uint16_t)(period * run)))
            return true;
        run = 1U;
    }
    return false;
}

static bool feed_numeric_frame(pocsag_receiver_t *receiver, uint32_t address,
                               uint32_t message, uint16_t period)
{
    uint8_t bits[24U + 32U + 16U * 32U];
    uint32_t count = 0;
    for (uint8_t i = 0; i < 24U; ++i)
        bits[count++] = (uint8_t)((i & 1U) == 0U);
    append_word(bits, &count, TEST_SYNC_WORD ^ test_sync_error_mask);

    uint32_t words[16] = {address, message};
    for (uint8_t i = 2U; i < 16U; ++i)
        words[i] = protect_codeword(TEST_IDLE_WORD);

    for (uint8_t i = 0; i < 16U; ++i)
        append_word(bits, &count, words[i]);
    return feed_stream(receiver, bits, count, period);
}

static void test_decodes_numeric_at_all_supported_baud_rates(void)
{
    const uint16_t periods[] = {1950U, 833U, 417U};
    const uint16_t baud[] = {512U, 1200U, 2400U};

    for (uint8_t i = 0; i < 3U; ++i)
    {
        pocsag_receiver_t receiver;
        pocsag_message_t message;
        pocsag_receiver_reset(&receiver);
        TEST_ASSERT_TRUE(feed_numeric_frame(&receiver,
                                            protect_codeword(make_address_word(0x12340U, 0U)),
                                            protect_codeword(make_numeric_word("12345")),
                                            periods[i]));
        TEST_ASSERT_TRUE(pocsag_receiver_take_message(&receiver, &message));
        TEST_ASSERT_EQUAL_UINT32(0x12340U, message.ric);
        TEST_ASSERT_EQUAL_UINT16(baud[i], message.baud);
        TEST_ASSERT_EQUAL_UINT8(0U, message.function);
        TEST_ASSERT_EQUAL_STRING("12345", message.text);
    }
}

static void test_decodes_alphanumeric_message(void)
{
    pocsag_receiver_t receiver;
    pocsag_message_t message;
    pocsag_receiver_reset(&receiver);

    uint8_t bits[24U + 32U + 16U * 32U];
    uint32_t count = 0;
    for (uint8_t i = 0; i < 24U; ++i)
        bits[count++] = (uint8_t)((i & 1U) == 0U);
    append_word(bits, &count, TEST_SYNC_WORD);
    uint32_t words[16] = {
        protect_codeword(make_address_word(0x12340U, 3U)),
        protect_codeword(make_alphanumeric_word("OK", 0U)),
        protect_codeword(make_alphanumeric_word("OK", 20U)),
        protect_codeword(TEST_IDLE_WORD), protect_codeword(TEST_IDLE_WORD),
        protect_codeword(TEST_IDLE_WORD), protect_codeword(TEST_IDLE_WORD),
        protect_codeword(TEST_IDLE_WORD), protect_codeword(TEST_IDLE_WORD),
        protect_codeword(TEST_IDLE_WORD), protect_codeword(TEST_IDLE_WORD),
        protect_codeword(TEST_IDLE_WORD), protect_codeword(TEST_IDLE_WORD),
        protect_codeword(TEST_IDLE_WORD), protect_codeword(TEST_IDLE_WORD),
        protect_codeword(TEST_IDLE_WORD)
    };
    for (uint8_t i = 0; i < 16U; ++i)
        append_word(bits, &count, words[i]);
    TEST_ASSERT_TRUE(feed_stream(&receiver, bits, count, 833U));

    TEST_ASSERT_TRUE(pocsag_receiver_take_message(&receiver, &message));
    TEST_ASSERT_EQUAL_UINT32(0x12340U, message.ric);
    TEST_ASSERT_EQUAL_UINT8(3U, message.function);
    TEST_ASSERT_EQUAL_STRING("OK", message.text);
}

static void test_corrects_two_bit_errors_and_rejects_uncorrectable_codewords(void)
{
    pocsag_receiver_t receiver;
    pocsag_message_t message;
    pocsag_receiver_reset(&receiver);
    uint32_t address = protect_codeword(make_address_word(0x12340U, 0U));
    uint32_t payload = protect_codeword(make_numeric_word("12345"));

    TEST_ASSERT_TRUE(feed_numeric_frame(&receiver,
                                        address ^ (1UL << 30) ^ (1UL << 3),
                                        payload ^ (1UL << 15) ^ 1U, 833U));
    TEST_ASSERT_TRUE(pocsag_receiver_take_message(&receiver, &message));
    TEST_ASSERT_EQUAL_UINT32(0x12340U, message.ric);
    TEST_ASSERT_EQUAL_STRING("12345", message.text);

    pocsag_receiver_reset(&receiver);
    TEST_ASSERT_FALSE(feed_numeric_frame(&receiver,
                                         address ^ (1UL << 30) ^
                                             (1UL << 29) ^ (1UL << 28),
                                         payload, 833U));
    TEST_ASSERT_FALSE(pocsag_receiver_take_message(&receiver, &message));
}

static void test_preserves_message_when_next_address_terminates_it(void)
{
    pocsag_receiver_t receiver;
    pocsag_message_t message;
    uint8_t bits[24U + 32U + 16U * 32U];
    uint32_t count = 0;
    uint32_t first_message_end;
    pocsag_receiver_reset(&receiver);

    for (uint8_t i = 0; i < 24U; ++i)
        bits[count++] = (uint8_t)((i & 1U) == 0U);
    append_word(bits, &count, TEST_SYNC_WORD);
    uint32_t words[16] = {
        protect_codeword(make_address_word(0x12340U, 0U)),
        protect_codeword(make_numeric_word("99999")) ^
            (1UL << 30) ^ (1UL << 29) ^ (1UL << 28),
        protect_codeword(make_numeric_word("12345")),
        protect_codeword(make_address_word(0x23450U, 0U)),
        protect_codeword(make_numeric_word("54321"))
    };
    for (uint8_t i = 5U; i < 16U; ++i)
        words[i] = protect_codeword(TEST_IDLE_WORD);
    for (uint8_t i = 0; i < 16U; ++i)
    {
        append_word(bits, &count, words[i]);
        if (i == 3U)
            first_message_end = count;
    }

    TEST_ASSERT_TRUE(feed_stream(&receiver, bits, first_message_end, 833U));
    TEST_ASSERT_TRUE(pocsag_receiver_take_message(&receiver, &message));
    TEST_ASSERT_EQUAL_UINT32(0x12340U, message.ric);
    TEST_ASSERT_EQUAL_STRING("?????12345", message.text);
    TEST_ASSERT_TRUE(message.partial);

    TEST_ASSERT_TRUE(feed_stream(&receiver, bits + first_message_end,
                                 count - first_message_end, 833U));
    TEST_ASSERT_TRUE(pocsag_receiver_take_message(&receiver, &message));
    TEST_ASSERT_EQUAL_UINT32(0x23451U, message.ric);
    TEST_ASSERT_EQUAL_STRING("54321", message.text);
    TEST_ASSERT_FALSE(message.partial);
}

static void test_tolerates_two_sync_errors(void)
{
    pocsag_receiver_t receiver;
    pocsag_message_t message;
    pocsag_receiver_reset(&receiver);
    test_sync_error_mask = (1UL << 23) | (1UL << 4);

    TEST_ASSERT_TRUE(feed_numeric_frame(&receiver,
                                        protect_codeword(make_address_word(0x12340U, 0U)),
                                        protect_codeword(make_numeric_word("12345")), 833U));
    TEST_ASSERT_TRUE(pocsag_receiver_take_message(&receiver, &message));
    TEST_ASSERT_EQUAL_STRING("12345", message.text);
}

static void test_uncorrectable_numeric_word_becomes_erasures(void)
{
    pocsag_receiver_t receiver;
    pocsag_message_t message;
    pocsag_receiver_reset(&receiver);
    uint8_t bits[24U + 32U + 16U * 32U];
    uint32_t count = 0;
    for (uint8_t i = 0; i < 24U; ++i)
        bits[count++] = (uint8_t)((i & 1U) == 0U);
    append_word(bits, &count, TEST_SYNC_WORD);
    uint32_t words[16] = {
        protect_codeword(make_address_word(0x12340U, 0U)),
        protect_codeword(make_numeric_word("99999")) ^ (1UL << 30) ^ (1UL << 29) ^ (1UL << 28),
        protect_codeword(make_numeric_word("12345")),
    };
    for (uint8_t i = 3U; i < 16U; ++i)
        words[i] = protect_codeword(TEST_IDLE_WORD);
    for (uint8_t i = 0; i < 16U; ++i)
        append_word(bits, &count, words[i]);

    TEST_ASSERT_TRUE(feed_stream(&receiver, bits, count, 833U));
    TEST_ASSERT_TRUE(pocsag_receiver_take_message(&receiver, &message));
    TEST_ASSERT_EQUAL_STRING("?????12345", message.text);
    TEST_ASSERT_TRUE(message.partial);
}

static void test_uncorrectable_alpha_word_preserves_character_alignment(void)
{
    pocsag_receiver_t receiver;
    pocsag_message_t message;
    pocsag_receiver_reset(&receiver);
    uint8_t bits[24U + 32U + 16U * 32U];
    uint32_t count = 0;
    for (uint8_t i = 0; i < 24U; ++i)
        bits[count++] = (uint8_t)((i & 1U) == 0U);
    append_word(bits, &count, TEST_SYNC_WORD);
    uint32_t words[16] = {
        protect_codeword(make_address_word(0x12340U, 3U)),
        protect_codeword(make_alphanumeric_word("OKABC", 0U)) ^
            (1UL << 30) ^ (1UL << 29) ^ (1UL << 28),
        protect_codeword(make_alphanumeric_word("OKABC", 20U)),
    };
    for (uint8_t i = 3U; i < 16U; ++i)
        words[i] = protect_codeword(TEST_IDLE_WORD);
    for (uint8_t i = 0; i < 16U; ++i)
        append_word(bits, &count, words[i]);

    TEST_ASSERT_TRUE(feed_stream(&receiver, bits, count, 833U));
    TEST_ASSERT_TRUE(pocsag_receiver_take_message(&receiver, &message));
    TEST_ASSERT_EQUAL_STRING("???BC", message.text);
    TEST_ASSERT_TRUE(message.partial);
}

static void test_tolerates_two_errors_in_later_batch_sync(void)
{
    pocsag_receiver_t receiver;
    pocsag_message_t message;
    pocsag_receiver_reset(&receiver);
    uint8_t bits[24U + 35U * 32U];
    uint32_t count = 0;
    for (uint8_t i = 0; i < 24U; ++i)
        bits[count++] = (uint8_t)((i & 1U) == 0U);
    char long_text[61];
    char expected[46];
    memset(long_text, 'A', sizeof(long_text) - 1U);
    long_text[sizeof(long_text) - 1U] = '\0';
    memset(expected, 'A', sizeof(expected) - 1U);
    expected[sizeof(expected) - 1U] = '\0';
    append_word(bits, &count, TEST_SYNC_WORD);
    append_word(bits, &count, protect_codeword(make_address_word(0x12340U, 3U)));
    append_word(bits, &count, protect_codeword(make_alphanumeric_word(long_text, 0U)));
    for (uint8_t word = 1U; word < 15U; ++word)
        append_word(bits, &count,
                    protect_codeword(make_alphanumeric_word(long_text, word * 20U)));
    append_word(bits, &count, TEST_SYNC_WORD ^ (1UL << 23) ^ (1UL << 4));
    append_word(bits, &count,
                protect_codeword(make_alphanumeric_word(long_text, 15U * 20U)));
    for (uint8_t word = 1U; word < 16U; ++word)
        append_word(bits, &count, protect_codeword(TEST_IDLE_WORD));

    TEST_ASSERT_TRUE(feed_stream(&receiver, bits, count, 833U));
    TEST_ASSERT_TRUE(pocsag_receiver_take_message(&receiver, &message));
    TEST_ASSERT_EQUAL_STRING(expected, message.text);
}

static void test_app_state_refreshes_config_only_on_fresh_entry(void)
{
    pocsag_receiver_app_state_t state;
    memset(&state, 0, sizeof(state));

    pocsag_receiver_app_state_enter(&state, false, 433920000U, 7U, 1U);
    TEST_ASSERT_EQUAL_UINT32(433920000U, state.saved_custom_frequency_hz);
    TEST_ASSERT_EQUAL_UINT8(7U, state.saved_frequency_index);
    TEST_ASSERT_EQUAL_UINT8(1U, state.saved_modulation_index);

    pocsag_receiver_app_state_enter(&state, true, 868350000U, 12U, 3U);
    TEST_ASSERT_EQUAL_UINT32(433920000U, state.saved_custom_frequency_hz);
    TEST_ASSERT_EQUAL_UINT8(7U, state.saved_frequency_index);
    TEST_ASSERT_EQUAL_UINT8(1U, state.saved_modulation_index);

    pocsag_receiver_app_state_enter(&state, false, 868350000U, 12U, 3U);
    TEST_ASSERT_EQUAL_UINT32(868350000U, state.saved_custom_frequency_hz);
    TEST_ASSERT_EQUAL_UINT8(12U, state.saved_frequency_index);
    TEST_ASSERT_EQUAL_UINT8(3U, state.saved_modulation_index);
}

static void test_history_deduplicates_and_evicts_oldest(void)
{
    pocsag_history_t history;
    pocsag_message_t message = {
        .ric = 123U,
        .baud = 1200U,
        .function = 3U,
        .text = "test"
    };
    pocsag_history_reset(&history);

    TEST_ASSERT_TRUE(pocsag_history_add(&history, &message, 439987500U));
    TEST_ASSERT_FALSE(pocsag_history_add(&history, &message, 439987500U));
    TEST_ASSERT_EQUAL_UINT8(1U, history.count);
    TEST_ASSERT_EQUAL_UINT8(2U, pocsag_history_get(&history, 0)->repeat_count);

    for (uint32_t i = 0; i < POCSAG_HISTORY_CAPACITY; ++i)
    {
        message.ric = 200U + i;
        TEST_ASSERT_TRUE(pocsag_history_add(&history, &message, 433920000U));
    }

    TEST_ASSERT_EQUAL_UINT8(POCSAG_HISTORY_CAPACITY, history.count);
    TEST_ASSERT_EQUAL_UINT32(200U + POCSAG_HISTORY_CAPACITY - 1U,
                             pocsag_history_get(&history, 0)->ric);
    TEST_ASSERT_NULL(pocsag_history_get(&history, POCSAG_HISTORY_CAPACITY));
}

static void test_decodes_alphanumeric_longer_than_255(void)
{
    pocsag_receiver_t receiver;
    pocsag_message_t message;
    char long_text[261];
    uint8_t bits[24U + 6U * (32U + 16U * 32U)];
    uint32_t count = 0;
    uint16_t message_word = 0;
    memset(long_text, 'A', sizeof(long_text) - 1U);
    long_text[sizeof(long_text) - 1U] = '\0';
    pocsag_receiver_reset(&receiver);

    for (uint8_t i = 0; i < 24U; ++i)
        bits[count++] = (uint8_t)((i & 1U) == 0U);
    for (uint8_t batch = 0; batch < 6U; ++batch)
    {
        append_word(bits, &count, TEST_SYNC_WORD);
        for (uint8_t word = 0; word < 16U; ++word)
        {
            uint32_t encoded;
            if (batch == 0U && word == 0U)
                encoded = protect_codeword(make_address_word(0x12340U, 3U));
            else if (message_word < 91U)
                encoded = protect_codeword(
                    make_alphanumeric_word(long_text, message_word * 20U));
            else
                encoded = protect_codeword(TEST_IDLE_WORD);
            append_word(bits, &count, encoded);
            if (batch != 0U || word != 0U)
                message_word++;
        }
    }
    TEST_ASSERT_TRUE(feed_stream(&receiver, bits, count, 833U));
    TEST_ASSERT_TRUE(pocsag_receiver_take_message(&receiver, &message));
    TEST_ASSERT_EQUAL_UINT16(260U, strlen(message.text));
    TEST_ASSERT_EQUAL_STRING(long_text, message.text);
}

static void test_history_clean_copy_upgrades_partial_metadata(void)
{
    pocsag_history_t history;
    pocsag_message_t message = {
        .ric = 123456U,
        .baud = 1600U,
        .function = 5U,
        .protocol = PAGER_PROTOCOL_FLEX,
        .levels = 2U,
        .cycle = 2U,
        .frame = 9U,
        .phase = 'A',
        .partial = true,
        .text = "RECOVER"
    };
    pocsag_history_reset(&history);
    TEST_ASSERT_TRUE(pocsag_history_add(&history, &message, 929612500U));
    message.partial = false;
    message.frame = 10U;
    TEST_ASSERT_FALSE(pocsag_history_add(&history, &message, 929612500U));

    const pocsag_message_t *entry = pocsag_history_get(&history, 0);
    TEST_ASSERT_EQUAL_UINT8(1U, history.count);
    TEST_ASSERT_EQUAL_UINT8(2U, entry->repeat_count);
    TEST_ASSERT_FALSE(entry->partial);
    TEST_ASSERT_EQUAL_UINT8(10U, entry->frame);
}

static void test_history_binary_hash_distinguishes_truncated_payloads(void)
{
    pocsag_history_t history;
    pocsag_message_t message = {
        .ric = 123456U,
        .baud = 1600U,
        .function = 6U,
        .protocol = PAGER_PROTOCOL_FLEX,
        .partial = true,
        .content_hash = 1U,
        .text = "000001 000002"
    };
    pocsag_history_reset(&history);
    TEST_ASSERT_TRUE(pocsag_history_add(&history, &message, 929612500U));
    message.content_hash = 2U;
    TEST_ASSERT_TRUE(pocsag_history_add(&history, &message, 929612500U));
    TEST_ASSERT_EQUAL_UINT8(2U, history.count);
}

static void test_newest_selection_resets_detail_offset(void)
{
    pocsag_receiver_app_state_t state;
    memset(&state, 0, sizeof(state));
    state.selected_message = 4U;
    state.detail_offset = 63U;
    pocsag_receiver_app_state_select_newest(&state);
    TEST_ASSERT_EQUAL_UINT8(0U, state.selected_message);
    TEST_ASSERT_EQUAL_UINT16(0U, state.detail_offset);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_decodes_numeric_at_all_supported_baud_rates);
    RUN_TEST(test_decodes_alphanumeric_message);
    RUN_TEST(test_corrects_two_bit_errors_and_rejects_uncorrectable_codewords);
    RUN_TEST(test_preserves_message_when_next_address_terminates_it);
    RUN_TEST(test_tolerates_two_sync_errors);
    RUN_TEST(test_uncorrectable_numeric_word_becomes_erasures);
    RUN_TEST(test_uncorrectable_alpha_word_preserves_character_alignment);
    RUN_TEST(test_tolerates_two_errors_in_later_batch_sync);
    RUN_TEST(test_app_state_refreshes_config_only_on_fresh_entry);
    RUN_TEST(test_history_deduplicates_and_evicts_oldest);
    RUN_TEST(test_decodes_alphanumeric_longer_than_255);
    RUN_TEST(test_history_clean_copy_upgrades_partial_metadata);
    RUN_TEST(test_history_binary_hash_distinguishes_truncated_payloads);
    RUN_TEST(test_newest_selection_resets_detail_offset);
    return UNITY_END();
}
