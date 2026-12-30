/* See COPYING.txt for license details. */

#include "unity.h"
#include "lfrfid_raw_file.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_raw_header_matches_momentum_little_endian_layout(void)
{
    const lfrfid_raw_header_t header = {
        .frequency = 125000.0f,
        .duty_cycle = 0.5f,
        .max_buffer_size = 2048,
    };
    uint8_t encoded[LFRFID_RAW_FILE_HEADER_SIZE];
    TEST_ASSERT_EQUAL(LFRFID_RAW_FILE_HEADER_SIZE,
                      lfrfid_raw_header_encode(&header, encoded));
    const uint8_t prefix[8] = {'R', 'I', 'F', 'L', 1, 0, 0, 0};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(prefix, encoded, sizeof(prefix));

    lfrfid_raw_header_t decoded;
    TEST_ASSERT_TRUE(lfrfid_raw_header_decode(&decoded, encoded, sizeof(encoded)));
    TEST_ASSERT_EQUAL_FLOAT(header.frequency, decoded.frequency);
    TEST_ASSERT_EQUAL_FLOAT(header.duty_cycle, decoded.duty_cycle);
    TEST_ASSERT_EQUAL_UINT32(header.max_buffer_size, decoded.max_buffer_size);
}

void test_raw_header_rejects_bad_magic_version_and_bounds(void)
{
    const lfrfid_raw_header_t header = {125000.0f, 0.5f, 2048};
    uint8_t encoded[LFRFID_RAW_FILE_HEADER_SIZE];
    lfrfid_raw_header_t decoded;
    lfrfid_raw_header_encode(&header, encoded);
    TEST_ASSERT_FALSE(lfrfid_raw_header_decode(&decoded, encoded, 19));
    encoded[0] ^= 1;
    TEST_ASSERT_FALSE(lfrfid_raw_header_decode(&decoded, encoded, sizeof(encoded)));
    encoded[0] ^= 1;
    encoded[4] = 2;
    TEST_ASSERT_FALSE(lfrfid_raw_header_decode(&decoded, encoded, sizeof(encoded)));
    encoded[4] = 1;
    memset(encoded + 16, 0, 4);
    TEST_ASSERT_FALSE(lfrfid_raw_header_decode(&decoded, encoded, sizeof(encoded)));
}

void test_raw_varint_known_vectors_and_roundtrip(void)
{
    const uint32_t values[] = {0, 1, 127, 128, 300, UINT32_MAX};
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        uint8_t encoded[LFRFID_RAW_VARINT_MAX_SIZE];
        size_t length = lfrfid_raw_varint_encode(values[i], encoded);
        uint32_t decoded = 0;
        size_t used = 0;
        TEST_ASSERT_TRUE(lfrfid_raw_varint_decode(encoded, length, &decoded, &used));
        TEST_ASSERT_EQUAL_UINT32(values[i], decoded);
        TEST_ASSERT_EQUAL(length, used);
    }
    uint8_t encoded[LFRFID_RAW_VARINT_MAX_SIZE];
    TEST_ASSERT_EQUAL(2, lfrfid_raw_varint_encode(300, encoded));
    const uint8_t expected[2] = {0xAC, 0x02};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, encoded, sizeof(expected));
}

void test_raw_varint_rejects_truncation_and_overflow(void)
{
    const uint8_t truncated[] = {0x80};
    const uint8_t unterminated[] = {0x80, 0x80, 0x80, 0x80, 0x80};
    const uint8_t overflow[] = {0xFF, 0xFF, 0xFF, 0xFF, 0x10};
    uint32_t value;
    size_t used;
    TEST_ASSERT_FALSE(lfrfid_raw_varint_decode(truncated, sizeof(truncated), &value, &used));
    TEST_ASSERT_FALSE(lfrfid_raw_varint_decode(unterminated, sizeof(unterminated), &value, &used));
    TEST_ASSERT_FALSE(lfrfid_raw_varint_decode(overflow, sizeof(overflow), &value, &used));
}

void test_raw_pair_wire_order_and_roundtrip(void)
{
    uint8_t encoded[LFRFID_RAW_PAIR_MAX_SIZE];
    size_t length;
    TEST_ASSERT_TRUE(lfrfid_raw_pair_encode(true, 300, encoded, &length));
    const uint8_t expected[] = {0x01, 0xAC, 0x02};
    TEST_ASSERT_EQUAL(sizeof(expected), length);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, encoded, sizeof(expected));

    bool level;
    uint32_t duration;
    size_t used;
    TEST_ASSERT_TRUE(lfrfid_raw_pair_decode(encoded, length, &level, &duration, &used));
    TEST_ASSERT_TRUE(level);
    TEST_ASSERT_EQUAL_UINT32(300, duration);
    TEST_ASSERT_EQUAL(length, used);
}

void test_raw_pair_rejects_invalid_level_duration_and_truncation(void)
{
    uint8_t encoded[LFRFID_RAW_PAIR_MAX_SIZE];
    size_t length;
    bool level;
    uint32_t duration;
    size_t used;
    TEST_ASSERT_FALSE(lfrfid_raw_pair_encode(false, 0, encoded, &length));
    const uint8_t bad_level[] = {2, 1};
    const uint8_t zero_duration[] = {1, 0};
    TEST_ASSERT_FALSE(lfrfid_raw_pair_decode(bad_level, sizeof(bad_level), &level, &duration, &used));
    TEST_ASSERT_FALSE(lfrfid_raw_pair_decode(zero_duration, sizeof(zero_duration), &level, &duration, &used));
    TEST_ASSERT_TRUE(lfrfid_raw_pair_encode(true, 300, encoded, &length));
    TEST_ASSERT_FALSE(lfrfid_raw_pair_decode(encoded, 1, &level, &duration, &used));
}

typedef struct {
    bool levels[2];
    uint32_t durations[2];
    size_t count;
    size_t capacity;
} raw_pulse_sink_t;

static bool collect_raw_pulse(bool level, uint32_t duration, void *context)
{
    raw_pulse_sink_t *sink = context;
    if (sink->count >= sink->capacity) return false;
    sink->levels[sink->count] = level;
    sink->durations[sink->count] = duration;
    sink->count++;
    return true;
}

void test_raw_chunk_decodes_all_pairs_and_propagates_capacity_errors(void)
{
    const uint8_t encoded[] = {1, 0xAC, 0x02, 0, 64};
    raw_pulse_sink_t sink = {.capacity = 2};
    TEST_ASSERT_TRUE(lfrfid_raw_chunk_decode(encoded, sizeof(encoded), collect_raw_pulse, &sink));
    TEST_ASSERT_EQUAL(2, sink.count);
    TEST_ASSERT_TRUE(sink.levels[0]);
    TEST_ASSERT_FALSE(sink.levels[1]);
    TEST_ASSERT_EQUAL_UINT32(300, sink.durations[0]);
    TEST_ASSERT_EQUAL_UINT32(64, sink.durations[1]);

    sink.count = 0;
    sink.capacity = 1;
    TEST_ASSERT_FALSE(lfrfid_raw_chunk_decode(encoded, sizeof(encoded), collect_raw_pulse, &sink));
    TEST_ASSERT_EQUAL(1, sink.count);
}

void test_raw_chunk_rejects_truncated_final_pair(void)
{
    const uint8_t encoded[] = {1, 0xAC, 0x02, 0};
    raw_pulse_sink_t sink = {.capacity = 2};
    TEST_ASSERT_FALSE(lfrfid_raw_chunk_decode(encoded, sizeof(encoded), collect_raw_pulse, &sink));
    TEST_ASSERT_EQUAL(1, sink.count);
}

static bool count_raw_pulse(bool level, uint32_t duration, void *context)
{
    (void)level;
    (void)duration;
    uint32_t *count = context;
    (*count)++;
    return true;
}

void test_raw_stream_handles_every_split_and_partial_finish(void)
{
    const uint8_t encoded[] = {1, 0xAC, 0x02, 0, 64};
    for (size_t split = 1; split <= sizeof(encoded); split++) {
        lfrfid_raw_stream_t stream;
        raw_pulse_sink_t sink = {.capacity = 2};
        lfrfid_raw_stream_init(&stream);
        for (size_t offset = 0; offset < sizeof(encoded); offset += split)
            TEST_ASSERT_TRUE(lfrfid_raw_stream_push(&stream, encoded + offset,
                split < sizeof(encoded) - offset ? split : sizeof(encoded) - offset,
                collect_raw_pulse, &sink));
        TEST_ASSERT_TRUE(lfrfid_raw_stream_finish(&stream));
        TEST_ASSERT_EQUAL_UINT32(2, stream.pulse_count);
        TEST_ASSERT_EQUAL(2, sink.count);
        TEST_ASSERT_EQUAL_UINT32(300, sink.durations[0]);
        TEST_ASSERT_EQUAL_UINT32(64, sink.durations[1]);
    }

    lfrfid_raw_stream_t stream;
    lfrfid_raw_stream_init(&stream);
    TEST_ASSERT_TRUE(lfrfid_raw_stream_push(&stream, encoded, 2, count_raw_pulse,
        &(uint32_t){0}));
    TEST_ASSERT_FALSE(lfrfid_raw_stream_finish(&stream));
}

void test_raw_stream_rejects_malformed_pairs_and_callback_failure(void)
{
    const uint8_t bad_level[] = {2, 1};
    const uint8_t zero_duration[] = {1, 0};
    const uint8_t unterminated[] = {0x80, 0x80, 0x80, 0x80, 0x80};
    const uint8_t encoded[] = {1, 0xAC, 0x02, 0, 64};
    lfrfid_raw_stream_t stream;
    uint32_t count = 0;
    lfrfid_raw_stream_init(&stream);
    TEST_ASSERT_FALSE(lfrfid_raw_stream_push(&stream, bad_level, sizeof(bad_level),
        count_raw_pulse, &count));
    lfrfid_raw_stream_init(&stream);
    TEST_ASSERT_FALSE(lfrfid_raw_stream_push(&stream, zero_duration, sizeof(zero_duration),
        count_raw_pulse, &count));
    lfrfid_raw_stream_init(&stream);
    TEST_ASSERT_FALSE(lfrfid_raw_stream_push(&stream, unterminated, sizeof(unterminated),
        count_raw_pulse, &count));

    raw_pulse_sink_t sink = {.capacity = 1};
    lfrfid_raw_stream_init(&stream);
    TEST_ASSERT_FALSE(lfrfid_raw_stream_push(&stream, encoded, sizeof(encoded),
        collect_raw_pulse, &sink));
    TEST_ASSERT_EQUAL(1, sink.count);
}

void test_raw_stream_counts_beyond_legacy_buffer_limit(void)
{
    const uint8_t pair[] = {1, 64};
    lfrfid_raw_stream_t stream;
    uint32_t callbacks = 0;
    lfrfid_raw_stream_init(&stream);
    for (uint32_t i = 0; i < 7201; i++)
        TEST_ASSERT_TRUE(lfrfid_raw_stream_push(&stream, pair, sizeof(pair),
            count_raw_pulse, &callbacks));
    TEST_ASSERT_EQUAL_UINT32(7201, stream.pulse_count);
    TEST_ASSERT_EQUAL_UINT32(7201, callbacks);
    TEST_ASSERT_EQUAL_UINT32(7200, LFRFID_RAW_BANK_PULSES * 2U);
    TEST_ASSERT_TRUE(lfrfid_raw_stream_finish(&stream));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_raw_header_matches_momentum_little_endian_layout);
    RUN_TEST(test_raw_header_rejects_bad_magic_version_and_bounds);
    RUN_TEST(test_raw_varint_known_vectors_and_roundtrip);
    RUN_TEST(test_raw_varint_rejects_truncation_and_overflow);
    RUN_TEST(test_raw_pair_wire_order_and_roundtrip);
    RUN_TEST(test_raw_pair_rejects_invalid_level_duration_and_truncation);
    RUN_TEST(test_raw_chunk_decodes_all_pairs_and_propagates_capacity_errors);
    RUN_TEST(test_raw_chunk_rejects_truncated_final_pair);
    RUN_TEST(test_raw_stream_handles_every_split_and_partial_finish);
    RUN_TEST(test_raw_stream_rejects_malformed_pairs_and_callback_failure);
    RUN_TEST(test_raw_stream_counts_beyond_legacy_buffer_limit);
    return UNITY_END();
}
