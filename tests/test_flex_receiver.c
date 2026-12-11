#include "unity.h"
#include "flex_receiver.h"

#include <string.h>

#define TEST_CAPTURE_CAPACITY 8U
#define TEST_PHASE_WORDS 88U

static pager_message_t captured[TEST_CAPTURE_CAPACITY];
static uint8_t captured_count;
static int test_vector_length_override = -1;
static int test_message_start_override = -1;
static uint16_t test_sync_code_override;
static bool test_clock_fields;
static uint8_t test_cycle;
static uint8_t test_frame;

void setUp(void)
{
    memset(captured, 0, sizeof(captured));
    captured_count = 0;
    test_vector_length_override = -1;
    test_message_start_override = -1;
    test_sync_code_override = 0U;
    test_clock_fields = false;
    test_cycle = 2U;
    test_frame = 9U;
}

void tearDown(void) { }

static void capture_message(void *context, const pager_message_t *message)
{
    (void)context;
    if (captured_count < TEST_CAPTURE_CAPACITY)
        captured[captured_count++] = *message;
}

static uint32_t reverse_bits(uint32_t value)
{
    value = ((value >> 1) & 0x55555555UL) | ((value & 0x55555555UL) << 1);
    value = ((value >> 2) & 0x33333333UL) | ((value & 0x33333333UL) << 2);
    value = ((value >> 4) & 0x0F0F0F0FUL) | ((value & 0x0F0F0F0FUL) << 4);
    value = ((value >> 8) & 0x00FF00FFUL) | ((value & 0x00FF00FFUL) << 8);
    return (value >> 16) | (value << 16);
}

static uint32_t encode_word(uint32_t data21)
{
    const uint32_t reversed = reverse_bits(data21) >> 11;
    uint32_t remainder = reversed << 10;
    for (int8_t bit = 30; bit >= 10; --bit)
    {
        if ((remainder & (1UL << bit)) != 0U)
            remainder ^= 0x769UL << (bit - 10);
    }
    uint32_t codeword = ((reversed << 10) | (remainder & 0x3FFUL)) << 1;
    if (__builtin_popcount(codeword) & 1U)
        codeword |= 1U;
    return codeword;
}

static uint32_t with_checksum(uint32_t data21)
{
    const uint32_t sum = (data21 & 0x0FU) + ((data21 >> 4) & 0x0FU) +
        ((data21 >> 8) & 0x0FU) + ((data21 >> 12) & 0x0FU) +
        ((data21 >> 16) & 0x0FU) + ((data21 >> 20) & 1U);
    return (data21 & ~0x0FUL) | ((0x0FU - (sum & 0x0FU)) & 0x0FU);
}

static uint8_t text_signature(const char *text)
{
    uint32_t sum = 0;
    while (*text != '\0')
        sum += (uint8_t)*text++;
    return (uint8_t)((~sum) & 0x7FU);
}

static uint8_t make_alpha_page_with_checksum(const char *text, uint8_t fragment,
                               bool continuation, uint8_t message_number,
                               uint8_t signature, uint32_t *output,
                               uint8_t capacity, bool valid_checksum)
{
    if (capacity < 2U)
        return 0;
    const size_t length = strlen(text);
    size_t character = 0;
    uint8_t count = 0;
    output[count++] = ((uint32_t)(fragment & 3U) << 11) |
        ((uint32_t)continuation << 10) |
        ((uint32_t)(message_number & 0x3FU) << 13) | (1UL << 19);

    while (count < capacity)
    {
        uint32_t word = 0;
        for (uint8_t slot = 0; slot < 3U; ++slot)
        {
            uint8_t value;
            if (count == 1U && slot == 0U && fragment == 3U)
                value = signature;
            else
                value = character < length ? (uint8_t)text[character++] & 0x7FU : 0x03U;
            word |= (uint32_t)value << (slot * 7U);
        }
        output[count++] = word;
        if (character >= length)
            break;
    }
    if (character < length)
        return 0;

    uint32_t checksum = 0;
    for (uint8_t i = 0; i < count; ++i)
    {
        checksum += output[i] & 0xFFU;
        checksum += (output[i] >> 8) & 0xFFU;
        checksum += (output[i] >> 16) & 0x1FU;
    }
    if (!valid_checksum)
        checksum++;
    output[0] |= (~checksum) & 0x3FFU;
    for (uint8_t i = 0; i < count; ++i)
        output[i] = encode_word(output[i]);
    return count;
}

static uint8_t make_alpha_page(const char *text, uint8_t fragment,
                               bool continuation, uint8_t message_number,
                               uint8_t signature, uint32_t *output,
                               uint8_t capacity)
{
    return make_alpha_page_with_checksum(text, fragment, continuation,
                                         message_number, signature, output,
                                         capacity, true);
}

typedef struct {
    uint8_t bytes[1024];
    size_t count;
} test_frame_t;

static void add_byte(test_frame_t *frame, uint8_t value)
{
    frame->bytes[frame->count++] = value;
}

static void add_word(test_frame_t *frame, uint32_t word)
{
    add_byte(frame, (word >> 24) & 0xFFU);
    add_byte(frame, (word >> 16) & 0xFFU);
    add_byte(frame, (word >> 8) & 0xFFU);
    add_byte(frame, word & 0xFFU);
}

static void add_interleaved(test_frame_t *frame, const uint32_t words[8],
                            bool duplicate_symbols)
{
    for (uint8_t bit = 0; bit < 32U; ++bit)
    {
        uint8_t value = 0;
        for (uint8_t word = 0; word < 8U; ++word)
            value |= ((words[word] >> (31U - bit)) & 1U) << (7U - word);
        if (duplicate_symbols)
        {
            uint8_t expanded[2] = {0U, 0U};
            for (uint8_t i = 0; i < 8U; ++i)
            {
                const uint8_t symbol = (value >> (7U - i)) & 1U;
                expanded[i / 4U] |= symbol << (7U - (i % 4U) * 2U);
                expanded[i / 4U] |= symbol << (6U - (i % 4U) * 2U);
            }
            add_byte(frame, expanded[0]);
            add_byte(frame, expanded[1]);
        }
        else
        {
            add_byte(frame, value);
        }
    }
}

static void make_long_address(uint32_t capcode, uint32_t *first, uint32_t *second)
{
    const uint32_t value = capcode - 0x1F9000UL;
    *first = encode_word(value & 0x7FFFUL);
    *second = encode_word(((value >> 15) ^ 0x001FFFFFUL) & 0x001FFFFFUL);
}

static void build_frame(test_frame_t *frame, uint16_t baud, uint32_t capcode,
                        bool long_address, uint8_t type,
                        const uint32_t *page, uint8_t page_count)
{
    static const uint8_t sync1_prefix[] = {0xAA, 0xAA, 0xAA, 0xAA};
    static const uint8_t sync2[] = {0xAE, 0xD8, 0x45, 0x12, 0x7B};
    const uint16_t sync_code = test_sync_code_override != 0U ? test_sync_code_override :
        (baud == 1600U ? 0x870CU : 0x7B18U);
    const uint8_t sync_high = (uint8_t)(sync_code >> 8);
    const uint8_t sync_low = (uint8_t)sync_code;
    memset(frame, 0, sizeof(*frame));
    for (size_t i = 0; i < sizeof(sync1_prefix); ++i)
        add_byte(frame, sync1_prefix[i]);
    add_byte(frame, sync_high);
    add_byte(frame, sync_low);
    add_byte(frame, 0xA6);
    add_byte(frame, 0xC6);
    add_byte(frame, 0xAA);
    add_byte(frame, 0xAA);
    add_byte(frame, (uint8_t)~sync_high);
    add_byte(frame, (uint8_t)~sync_low);
    add_byte(frame, 0xA6);
    add_byte(frame, 0xC6);
    add_word(frame, encode_word(with_checksum(((uint32_t)test_cycle << 4) |
                                              ((uint32_t)test_frame << 8))));
    for (size_t i = 0; i < sizeof(sync2); ++i)
        add_byte(frame, sync2[i]);
    if (baud == 3200U)
    {
        for (size_t i = 0; i < sizeof(sync2); ++i)
            add_byte(frame, sync2[i]);
    }

    uint32_t words[TEST_PHASE_WORDS];
    for (uint8_t i = 0; i < TEST_PHASE_WORDS; ++i)
        words[i] = (i & 1U) ? 0U : 0xFFFFFFFFUL;
    const uint8_t address_start = test_clock_fields ? 3U : 1U;
    const uint8_t vector_start = address_start + (long_address ? 2U : 1U);
    if (test_clock_fields)
    {
        words[1] = encode_word(with_checksum((2UL << 4) | (13UL << 7)));
        words[2] = encode_word(with_checksum((5UL << 4) | (4UL << 7) | (1UL << 20)));
    }
    const uint8_t message_start = test_message_start_override >= 0 ?
        (uint8_t)test_message_start_override : vector_start + (long_address ? 2U : 1U);
    words[0] = encode_word(with_checksum(
        ((uint32_t)(address_start - 1U) << 8) | ((uint32_t)vector_start << 10)));
    if (long_address)
    {
        make_long_address(capcode, &words[address_start], &words[address_start + 1U]);
    }
    else
    {
        words[address_start] = encode_word((capcode + 0x8000UL) & 0x1FFFFFUL);
    }

    uint32_t vector;
    if (type == 2U)
    {
        vector = (2UL << 4) | (1UL << 7);
    }
    else
    {
        const uint8_t vector_length = test_vector_length_override >= 0 ?
            (uint8_t)test_vector_length_override :
            (type == 3U || type == 4U || type == 7U ? page_count - 1U : page_count);
        vector = ((uint32_t)type << 4) | ((uint32_t)message_start << 7) |
            ((uint32_t)vector_length << 14);
    }
    words[vector_start] = encode_word(with_checksum(vector));
    if (long_address && (type == 5U || type == 0U || type == 3U || type == 4U || type == 7U))
    {
        words[vector_start + 1U] = page[0];
        for (uint8_t i = 1U; i < page_count; ++i)
            words[message_start + i - 1U] = page[i];
    }
    else
    {
        for (uint8_t i = 0; i < page_count; ++i)
            words[message_start + i] = page[i];
    }

    for (uint8_t block = 0; block < 11U; ++block)
        add_interleaved(frame, &words[block * 8U], baud == 3200U);
    for (uint8_t i = 0; i < 4U; ++i)
        add_byte(frame, 0xAA);
}

static void feed_frame(flex_receiver_t *receiver, const test_frame_t *frame,
                       uint16_t baud, uint32_t now_ms)
{
    for (size_t i = 0; i < frame->count * 8U; ++i)
    {
        const bool wire_bit = ((frame->bytes[i / 8U] >> (7U - i % 8U)) & 1U) != 0U;
        const uint16_t period = i < 18U * 8U || baud == 1600U ? 625U : 313U;
        const bool level = i < 14U * 8U ? !wire_bit : wire_bit;
        flex_receiver_feed(receiver, level, period, now_ms);
    }
}

static uint8_t frame_bit(const test_frame_t *frame, size_t index)
{
    return (frame->bytes[index / 8U] >> (7U - index % 8U)) & 1U;
}

static uint8_t feed_frame_4fsk_phases(flex_receiver_t *receiver,
                                      const test_frame_t frames[4],
                                      uint16_t baud, uint32_t now_ms)
{
    for (size_t i = 0; i < 18U * 8U; ++i)
    {
        const bool wire_bit = frame_bit(&frames[0], i) != 0U;
        const bool level = i < 14U * 8U ? !wire_bit : wire_bit;
        flex_receiver_feed_symbol(receiver, level ? 3U : 0U, now_ms);
    }

    for (size_t i = 18U * 8U; i < (baud == 1600U ? 23U : 28U) * 8U; ++i)
    {
        flex_receiver_feed_symbol(receiver, frame_bit(&frames[0], i) ? 3U : 0U,
                                  now_ms);
    }

    uint8_t symbol_mask = 0U;
    const size_t data_offset = baud == 1600U ? 23U : 28U;
    const size_t stride = baud == 3200U ? 2U : 1U;
    for (size_t bit = 0; bit < 2816U; ++bit)
    {
        const size_t index = data_offset * 8U + bit * stride;
        const uint8_t first = frame_bit(&frames[0], index);
        const uint8_t second = frame_bit(&frames[1], index);
        const uint8_t symbol = first ? (second ? 2U : 3U) : second;
        symbol_mask |= (uint8_t)(1U << symbol);
        flex_receiver_feed_symbol(receiver, symbol, now_ms);

        if (baud == 3200U)
        {
            const uint8_t third = frame_bit(&frames[2], index);
            const uint8_t fourth = frame_bit(&frames[3], index);
            const uint8_t other = third ? (fourth ? 2U : 3U) : fourth;
            symbol_mask |= (uint8_t)(1U << other);
            flex_receiver_feed_symbol(receiver, other, now_ms);
        }
    }
    return symbol_mask;
}

static void test_alpha_1600_and_duplicate(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t page[8];
    const uint8_t count = make_alpha_page("HELLO", 3U, false, 1U,
                                          text_signature("HELLO"), page, 8U);
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 5U, page, count);
    feed_frame(&receiver, &frame, 1600U, 1000U);

    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_EQUAL_UINT8(PAGER_PROTOCOL_FLEX, captured[0].protocol);
    TEST_ASSERT_EQUAL_UINT32(123456UL, captured[0].ric);
    TEST_ASSERT_EQUAL_UINT16(1600U, captured[0].baud);
    TEST_ASSERT_EQUAL_UINT8(2U, captured[0].levels);
    TEST_ASSERT_EQUAL_STRING("HELLO", captured[0].text);
    TEST_ASSERT_FALSE(captured[0].partial);

    feed_frame(&receiver, &frame, 1600U, 3000U);
    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
}

static void test_bch_error_correction(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t page[8];
    const uint8_t count = make_alpha_page("ECC", 3U, false, 1U,
                                          text_signature("ECC"), page, 8U);
    page[1] ^= 1UL << 15;
    test_frame_t frame;
    build_frame(&frame, 1600U, 1234UL, false, 5U, page, count);
    feed_frame(&receiver, &frame, 1600U, 1000U);

    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_EQUAL_STRING("ECC", captured[0].text);
}

static void test_alpha_3200_with_long_capcode(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t page[8];
    const uint8_t count = make_alpha_page("LONG", 3U, false, 2U,
                                          text_signature("LONG"), page, 8U);
    const uint32_t capcode = 0x1F9000UL + 12345UL;
    test_frame_t frame;
    build_frame(&frame, 3200U, capcode, true, 5U, page, count);
    feed_frame(&receiver, &frame, 3200U, 1000U);

    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_EQUAL_UINT32(capcode, captured[0].ric);
    TEST_ASSERT_EQUAL_UINT16(3200U, captured[0].baud);
    TEST_ASSERT_EQUAL_STRING("LONG", captured[0].text);
}

static uint32_t make_numeric_word(const char *digits)
{
    uint32_t word = 0;
    uint8_t bit_offset = 2U;
    for (uint8_t i = 0; i < 4U && digits[i] != '\0'; ++i)
    {
        const uint8_t value = (uint8_t)(digits[i] - '0');
        word |= (uint32_t)value << bit_offset;
        bit_offset += 4U;
    }
    return encode_word(word);
}

static void test_numeric_and_tone_pages(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    const uint32_t numeric = make_numeric_word("1234");
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 3U, &numeric, 1U);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    TEST_ASSERT_EQUAL_STRING("1234", captured[0].text);
    build_frame(&frame, 1600U, 123456UL, false, 2U, NULL, 0U);
    feed_frame(&receiver, &frame, 1600U, 3000U);

    TEST_ASSERT_EQUAL_UINT8(2U, captured_count);
    TEST_ASSERT_EQUAL_STRING("1234", captured[0].text);
    TEST_ASSERT_EQUAL_STRING("Tone only", captured[1].text);
}

static void test_fragmented_message_join(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    const char *complete = "HELLO WORLD";
    const uint8_t signature = text_signature(complete);
    uint32_t first[8];
    uint32_t last[8];
    const uint8_t first_count = make_alpha_page("HELLO ", 3U, true, 7U,
                                                signature, first, 8U);
    const uint8_t last_count = make_alpha_page("WORLD", 0U, false, 7U,
                                               0U, last, 8U);
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 5U, first, first_count);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    TEST_ASSERT_EQUAL_UINT8(0U, captured_count);
    build_frame(&frame, 1600U, 123456UL, false, 5U, last, last_count);
    feed_frame(&receiver, &frame, 1600U, 3000U);

    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_EQUAL_STRING(complete, captured[0].text);
    TEST_ASSERT_FALSE(captured[0].partial);
}

static void test_clean_copy_upgrades_partial_page(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t partial[8];
    uint32_t clean[8];
    const uint8_t partial_count = make_alpha_page_with_checksum(
        "RECOVER", 3U, false, 1U, text_signature("RECOVER"), partial, 8U, false);
    const uint8_t clean_count = make_alpha_page(
        "RECOVER", 3U, false, 1U, text_signature("RECOVER"), clean, 8U);
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 5U, partial, partial_count);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_TRUE(captured[0].partial);

    build_frame(&frame, 1600U, 123456UL, false, 5U, clean, clean_count);
    feed_frame(&receiver, &frame, 1600U, 2000U);
    TEST_ASSERT_EQUAL_UINT8(2U, captured_count);
    TEST_ASSERT_FALSE(captured[1].partial);
    feed_frame(&receiver, &frame, 1600U, 3000U);
    TEST_ASSERT_EQUAL_UINT8(2U, captured_count);
}

static void test_truncated_binary_pages_remain_distinct(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t page[40];
    for (uint8_t i = 0; i < 40U; ++i)
        page[i] = encode_word((uint32_t)i * 0x101UL + 1UL);
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 6U, page, 40U);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_TRUE(captured[0].partial);

    page[39] = encode_word((39U * 0x101UL + 1UL) ^ 0x100UL);
    build_frame(&frame, 1600U, 123456UL, false, 6U, page, 40U);
    feed_frame(&receiver, &frame, 1600U, 2000U);
    TEST_ASSERT_EQUAL_UINT8(2U, captured_count);
}

static void test_rejects_oversized_long_alpha_vector(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t page[8];
    const uint8_t count = make_alpha_page("SAFE", 3U, false, 1U,
                                          text_signature("SAFE"), page, 8U);
    test_vector_length_override = 89;
    test_frame_t frame;
    build_frame(&frame, 1600U, 0x1F9000UL + 12345UL, true, 5U, page, count);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    TEST_ASSERT_EQUAL_UINT8(0U, captured_count);
    TEST_ASSERT_EQUAL_UINT32(0U, receiver.message.ric);
}

static void test_long_numeric_page_at_phase_boundary(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t page[2] = {make_numeric_word("1234"), encode_word(0U)};
    test_message_start_override = 87;
    test_frame_t frame;
    build_frame(&frame, 1600U, 0x1F9000UL + 12345UL, true, 3U, page, 2U);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_EQUAL_MEMORY("1234", captured[0].text, 4U);
}

static void test_fragment_timeout_expires_without_new_frame(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t first[8];
    uint32_t last[8];
    const uint8_t first_count = make_alpha_page(
        "HELLO ", 3U, true, 7U, text_signature("HELLO WORLD"), first, 8U);
    const uint8_t last_count = make_alpha_page("WORLD", 0U, false, 7U,
                                               0U, last, 8U);
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 5U, first, first_count);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    TEST_ASSERT_EQUAL_UINT8(0U, captured_count);

    flex_receiver_poll(&receiver, 241001U);
    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_TRUE(captured[0].partial);
    TEST_ASSERT_EQUAL_STRING("HELLO [...]", captured[0].text);

    build_frame(&frame, 1600U, 123456UL, false, 5U, last, last_count);
    feed_frame(&receiver, &frame, 1600U, 242000U);
    TEST_ASSERT_EQUAL_UINT8(2U, captured_count);
    TEST_ASSERT_TRUE(captured[1].partial);
    TEST_ASSERT_EQUAL_STRING("WORLD", captured[1].text);
}

static void test_bracketed_suffixes_remain_distinct(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t first[8];
    uint32_t second[8];
    const uint8_t first_count = make_alpha_page(
        "ALARM [1]", 3U, false, 1U, text_signature("ALARM [1]"), first, 8U);
    const uint8_t second_count = make_alpha_page(
        "ALARM [2]", 3U, false, 2U, text_signature("ALARM [2]"), second, 8U);
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 5U, first, first_count);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    build_frame(&frame, 1600U, 123456UL, false, 5U, second, second_count);
    feed_frame(&receiver, &frame, 1600U, 2000U);
    TEST_ASSERT_EQUAL_UINT8(2U, captured_count);
    TEST_ASSERT_EQUAL_STRING("ALARM [1]", captured[0].text);
    TEST_ASSERT_EQUAL_STRING("ALARM [2]", captured[1].text);
}

static void test_overcapacity_join_is_partial(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    char first_text[201];
    char last_text[101];
    char complete[301];
    memset(first_text, 'A', sizeof(first_text) - 1U);
    memset(last_text, 'B', sizeof(last_text) - 1U);
    first_text[sizeof(first_text) - 1U] = '\0';
    last_text[sizeof(last_text) - 1U] = '\0';
    strcpy(complete, first_text);
    strcat(complete, last_text);
    uint32_t first[90];
    uint32_t last[90];
    const uint8_t first_count = make_alpha_page(
        first_text, 3U, true, 7U, text_signature(complete), first, 90U);
    const uint8_t last_count = make_alpha_page(last_text, 0U, false, 7U,
                                               0U, last, 90U);
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 5U, first, first_count);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    build_frame(&frame, 1600U, 123456UL, false, 5U, last, last_count);
    feed_frame(&receiver, &frame, 1600U, 2000U);
    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_TRUE(captured[0].partial);
}

static void test_expiry_preserves_late_continuation_without_poll(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t first[8];
    uint32_t last[8];
    const uint8_t first_count = make_alpha_page(
        "HELLO ", 3U, true, 7U, text_signature("HELLO WORLD"), first, 8U);
    const uint8_t last_count = make_alpha_page("WORLD", 0U, false, 7U,
                                               0U, last, 8U);
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 5U, first, first_count);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    build_frame(&frame, 1600U, 123456UL, false, 5U, last, last_count);
    feed_frame(&receiver, &frame, 1600U, 241001U);
    TEST_ASSERT_EQUAL_UINT8(2U, captured_count);
    TEST_ASSERT_EQUAL_STRING("HELLO [...]", captured[0].text);
    TEST_ASSERT_EQUAL_STRING("WORLD", captured[1].text);
}

static void test_sequence_gap_marks_join_partial(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t first[8];
    uint32_t last[8];
    const uint8_t first_count = make_alpha_page(
        "AA", 3U, true, 7U, text_signature("AA@@WORLD"), first, 8U);
    const uint8_t last_count = make_alpha_page("WORLD", 1U, false, 7U,
                                               0U, last, 8U);
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 5U, first, first_count);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    build_frame(&frame, 1600U, 123456UL, false, 5U, last, last_count);
    feed_frame(&receiver, &frame, 1600U, 2000U);
    TEST_ASSERT_EQUAL_UINT8(1U, captured_count);
    TEST_ASSERT_TRUE(captured[0].partial);
    TEST_ASSERT_EQUAL_STRING("AA[...]WORLD", captured[0].text);
}

static void test_alpha_3200_4fsk(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    test_frame_t frames[4] = {0};
    uint32_t first[8];
    uint32_t second[8];
    const uint8_t first_count = make_alpha_page("FOUR", 3U, false, 1U,
                                                text_signature("FOUR"), first, 8U);
    const uint8_t second_count = make_alpha_page("WAVE", 3U, false, 2U,
                                                 text_signature("WAVE"), second, 8U);
    test_sync_code_override = 0xB068U;
    build_frame(&frames[0], 1600U, 123456UL, false, 5U, first, first_count);
    build_frame(&frames[1], 1600U, 234567UL, false, 5U, second, second_count);
    const uint8_t symbols = feed_frame_4fsk_phases(&receiver, frames, 1600U, 1000U);

    TEST_ASSERT_EQUAL_HEX8(0x0FU, symbols);
    TEST_ASSERT_EQUAL_UINT8(2U, captured_count);
    TEST_ASSERT_EQUAL_STRING("FOUR", captured[0].text);
    TEST_ASSERT_EQUAL_UINT8('A', captured[0].phase);
    TEST_ASSERT_EQUAL_STRING("WAVE", captured[1].text);
    TEST_ASSERT_EQUAL_UINT8('B', captured[1].phase);
    TEST_ASSERT_EQUAL_UINT16(3200U, captured[0].baud);
    TEST_ASSERT_EQUAL_UINT8(4U, captured[0].levels);
}

static void test_alpha_6400_4fsk(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    test_frame_t frames[4] = {0};
    const char *text[] = {"FAST", "SLOW", "HIGH", "LOW"};
    const uint32_t capcodes[] = {123456UL, 234567UL, 345678UL, 456789UL};
    for (uint8_t phase = 0; phase < 4U; ++phase)
    {
        uint32_t page[8];
        const uint8_t count = make_alpha_page(text[phase], 3U, false,
                                              phase + 1U, text_signature(text[phase]),
                                              page, 8U);
        test_sync_code_override = 0xDEA0U;
        build_frame(&frames[phase], 3200U, capcodes[phase], false, 5U, page, count);
    }
    const uint8_t symbols = feed_frame_4fsk_phases(&receiver, frames, 3200U, 1000U);

    TEST_ASSERT_EQUAL_HEX8(0x0FU, symbols);
    TEST_ASSERT_EQUAL_UINT8(4U, captured_count);
    for (uint8_t phase = 0; phase < 4U; ++phase)
    {
        TEST_ASSERT_EQUAL_STRING(text[phase], captured[phase].text);
        TEST_ASSERT_EQUAL_UINT8('A' + phase, captured[phase].phase);
        TEST_ASSERT_EQUAL_UINT32(capcodes[phase], captured[phase].ric);
        TEST_ASSERT_EQUAL_UINT16(6400U, captured[phase].baud);
        TEST_ASSERT_EQUAL_UINT8(4U, captured[phase].levels);
    }
}

static void test_frame_timing_and_clock_metadata(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t page[8];
    const uint8_t count = make_alpha_page("TIME", 3U, false, 1U,
                                          text_signature("TIME"), page, 8U);
    test_clock_fields = true;
    test_frame_t frame;
    build_frame(&frame, 1600U, 123456UL, false, 5U, page, count);
    feed_frame(&receiver, &frame, 1600U, 1000U);

    FlexFrameTiming timing;
    TEST_ASSERT_TRUE(flex_receiver_get_frame_timing(&receiver, &timing));
    TEST_ASSERT_EQUAL_UINT8(2U, timing.cycle);
    TEST_ASSERT_EQUAL_UINT8(9U, timing.frame);
    TEST_ASSERT_EQUAL_UINT8(13U, timing.hour);
    TEST_ASSERT_EQUAL_UINT32(1000U, timing.tick_ms);
    TEST_ASSERT_NOT_EQUAL(0U, timing.sequence);
    TEST_ASSERT_TRUE(timing.clock_valid);
    TEST_ASSERT_TRUE(timing.standard_time);
    TEST_ASSERT_FALSE(timing.chase);
}

static void test_clock_metadata_expires_at_hour_rollover(void)
{
    flex_receiver_t receiver;
    flex_receiver_init(&receiver, capture_message, NULL);
    uint32_t page[8];
    const uint8_t count = make_alpha_page("TIME", 3U, false, 1U,
                                          text_signature("TIME"), page, 8U);
    test_frame_t frame;
    test_cycle = 14U;
    test_frame = 127U;
    test_clock_fields = true;
    build_frame(&frame, 1600U, 123456UL, false, 5U, page, count);
    feed_frame(&receiver, &frame, 1600U, 1000U);
    FlexFrameTiming timing;
    TEST_ASSERT_TRUE(flex_receiver_get_frame_timing(&receiver, &timing));
    TEST_ASSERT_TRUE(timing.clock_valid);

    test_cycle = 0U;
    test_frame = 0U;
    test_clock_fields = false;
    build_frame(&frame, 1600U, 123456UL, false, 5U, page, count);
    feed_frame(&receiver, &frame, 1600U, 3000U);
    TEST_ASSERT_TRUE(flex_receiver_get_frame_timing(&receiver, &timing));
    TEST_ASSERT_FALSE(timing.clock_valid);

    test_frame = 1U;
    test_clock_fields = true;
    build_frame(&frame, 1600U, 123456UL, false, 5U, page, count);
    feed_frame(&receiver, &frame, 1600U, 5000U);
    TEST_ASSERT_TRUE(flex_receiver_get_frame_timing(&receiver, &timing));
    TEST_ASSERT_TRUE(timing.clock_valid);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_alpha_1600_and_duplicate);
    RUN_TEST(test_bch_error_correction);
    RUN_TEST(test_alpha_3200_with_long_capcode);
    RUN_TEST(test_numeric_and_tone_pages);
    RUN_TEST(test_fragmented_message_join);
    RUN_TEST(test_clean_copy_upgrades_partial_page);
    RUN_TEST(test_truncated_binary_pages_remain_distinct);
    RUN_TEST(test_rejects_oversized_long_alpha_vector);
    RUN_TEST(test_long_numeric_page_at_phase_boundary);
    RUN_TEST(test_fragment_timeout_expires_without_new_frame);
    RUN_TEST(test_bracketed_suffixes_remain_distinct);
    RUN_TEST(test_overcapacity_join_is_partial);
    RUN_TEST(test_expiry_preserves_late_continuation_without_poll);
    RUN_TEST(test_sequence_gap_marks_join_partial);
    RUN_TEST(test_alpha_3200_4fsk);
    RUN_TEST(test_alpha_6400_4fsk);
    RUN_TEST(test_frame_timing_and_clock_metadata);
    RUN_TEST(test_clock_metadata_expires_at_hour_rollover);
    return UNITY_END();
}
