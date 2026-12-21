/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_ppa.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_ppa_reset();
}

void tearDown(void) {}

static uint32_t linear_mask(uint16_t counter)
{
    static const uint32_t basis[11] = {
        0xCCA3E6u, 0xA7E18Cu, 0x8258B9u, 0xC1ACDCu, 0xB17E11u,
        0x0997F7u, 0x4D6305u, 0x7F81FCu, 0xFE7001u, 0x2E10FFu,
        0x9788FFu,
    };
    uint32_t value = 0;
    for (uint8_t i = 0; i < 11u; i++)
        if ((counter >> i) & 1u) value ^= basis[i];
    return value;
}

static uint64_t rolling_key(uint32_t serial, uint8_t button, uint32_t payload)
{
    const uint32_t slow = ((serial & 0x3FFFFFu) << 6) |
                          ((uint32_t)(button & 3u) << 4) | 5u;
    const uint32_t fast = ((payload & 0xFFFFFFu) << 4) | 8u;
    return ((uint64_t)slow << 28) | fast;
}

static uint32_t encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                       uint32_t capacity)
{
    const uint32_t required = subghz_ppa_required_pairs(params, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(capacity, required);
    return subghz_ppa_encode(params, out, capacity, 1);
}

static uint32_t decode_stream(SubGhzPpaDecoder *decoder,
                              const SubGhzRawPair *pairs, uint32_t pair_count,
                              SubGhzPpaSignal *last)
{
    uint32_t hits = 0;
    for (uint32_t i = 0; i < pair_count; i++) {
        SubGhzPpaSignal signal;
        if (pairs[i].high_us &&
            subghz_ppa_decoder_feed(decoder, true, pairs[i].high_us, &signal)) {
            hits++;
            *last = signal;
        }
        if (pairs[i].low_us &&
            subghz_ppa_decoder_feed(decoder, false, pairs[i].low_us, &signal)) {
            hits++;
            *last = signal;
        }
    }
    return hits;
}

static void test_counter_inverse_is_complete(void)
{
    for (uint16_t counter = 0; counter <= 0x7FFu; counter++) {
        const uint64_t key = rolling_key(0x23F7A0u, 1,
                                         0x173279u ^ linear_mask(counter));
        SubGhzPpaSignal signal;
        TEST_ASSERT_TRUE(subghz_ppa_decode_key(key, 56, &signal));
        TEST_ASSERT_EQUAL_UINT16(counter, signal.counter);
    }
}

static void test_reference_base_masks_and_fields(void)
{
    const struct { uint32_t serial; uint32_t payload; uint16_t counter; } cases[] = {
        { 0x23F7A0u, 0x173279u, 0 },
        { 0x1D21BCu, 0x69C3EFu, 0 },
    };
    for (uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        SubGhzPpaSignal signal;
        TEST_ASSERT_TRUE(subghz_ppa_decode_key(
            rolling_key(cases[i].serial, 2, cases[i].payload), 56, &signal));
        TEST_ASSERT_EQUAL_UINT32(cases[i].serial, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(2, signal.button);
        TEST_ASSERT_EQUAL_UINT16(cases[i].counter, signal.counter);
    }
    TEST_ASSERT_FALSE(subghz_ppa_decode_key(0, 40, &(SubGhzPpaSignal){0}));
    TEST_ASSERT_FALSE(subghz_ppa_decode_key(0, 28, &(SubGhzPpaSignal){0}));
}

static void test_rolling_encode_decode_and_wrap(void)
{
    SubGhzRawPair out[512];
    SubGhzKeyParams params = { .bit_count = 56, .btn = 2 };
    params.key_value = rolling_key(0x23F7A0u, 1, 0x173279u ^ linear_mask(0x7FFu));
    const uint32_t count = encode(&params, out, 512);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);

    SubGhzPpaDecoder decoder;
    SubGhzPpaSignal signal = {0};
    subghz_ppa_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(1, decode_stream(&decoder, out, count, &signal));
    TEST_ASSERT_EQUAL_UINT16(0, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0x23F7A0u, signal.serial);
}

static void test_unknown_mask_preserves_remote_sequence(void)
{
    SubGhzRawPair out[512];
    SubGhzKeyParams params = { .bit_count = 56 };
    params.key_value = rolling_key(0x112233u, 3, 0xABCDEFu);
    const uint32_t count = encode(&params, out, 512);
    SubGhzPpaDecoder decoder;
    SubGhzPpaSignal original = {0}, next = {0};
    TEST_ASSERT_TRUE(subghz_ppa_decode_key(params.key_value, 56, &original));
    subghz_ppa_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(1, decode_stream(&decoder, out, count, &next));
    const uint32_t expected = 0xABCDEFu ^ linear_mask(original.counter) ^
                              linear_mask((original.counter + 1u) & 0x7FFu);
    TEST_ASSERT_EQUAL_UINT64(rolling_key(0x112233u, 3, expected), next.data);
}

static void test_static_encode_decode_and_bad_markers(void)
{
    SubGhzRawPair out[512];
    SubGhzKeyParams params = {
        .bit_count = 28,
        .key_value = (0x0F00F0u << 6) | (1u << 4) | 5u,
        .btn = 3,
    };
    const uint32_t count = encode(&params, out, 512);
    SubGhzPpaDecoder decoder;
    SubGhzPpaSignal signal = {0};
    subghz_ppa_decoder_reset(&decoder);
    TEST_ASSERT_EQUAL_UINT32(1, decode_stream(&decoder, out, count, &signal));
    TEST_ASSERT_EQUAL_UINT8(28, signal.bit_count);
    TEST_ASSERT_FALSE(signal.counter_present);
    TEST_ASSERT_EQUAL_UINT8(3, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0x0F00F0u, signal.serial);

    params.key_value ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_ppa_encode(&params, out, 512, 1));
    params.bit_count = 57;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_ppa_required_pairs(&params, 1));
}

static uint16_t live_count;
static uint32_t live_hits;
static SubGhzPpaSignal live_signal;

static void live_flush(void)
{
    if (live_count == 0) return;
    if (subghz_decode_ppa(PPA, live_count) == 0) {
        live_hits++;
        live_signal.data = subghz_decenc_ctl.n64_decodedvalue;
        live_signal.counter = subghz_decenc_ctl.n32_rollingcode;
        live_signal.button = subghz_decenc_ctl.n8_buttonid;
    }
    live_count = 0;
}

static void live_level(bool level, uint32_t duration)
{
    if (!level && duration >= 1500u) {
        if (live_count < PACKET_PULSE_COUNT_MAX)
            subghz_decenc_ctl.pulse_times[live_count++] = (uint16_t)duration;
        live_flush();
        return;
    }
    if ((live_count & 1u) != (level ? 0u : 1u))
        live_flush();
    if (live_count < PACKET_PULSE_COUNT_MAX)
        subghz_decenc_ctl.pulse_times[live_count++] = (uint16_t)duration;
}

static void test_live_adapter_handles_frame_gaps(void)
{
    SubGhzRawPair out[512];
    SubGhzKeyParams params = {
        .bit_count = 56,
        .key_value = rolling_key(0x23F7A0u, 1,
                                 0x173279u ^ linear_mask(0xFFu)),
    };
    const uint32_t count = encode(&params, out, 512);
    live_count = 0;
    live_hits = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (out[i].high_us) live_level(true, out[i].high_us);
        if (out[i].low_us) live_level(false, out[i].low_us);
    }
    live_flush();
    TEST_ASSERT_EQUAL_UINT32(1, live_hits);
    TEST_ASSERT_EQUAL_UINT16(0x100u, live_signal.counter);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_counter_inverse_is_complete);
    RUN_TEST(test_reference_base_masks_and_fields);
    RUN_TEST(test_rolling_encode_decode_and_wrap);
    RUN_TEST(test_unknown_mask_preserves_remote_sequence);
    RUN_TEST(test_static_encode_decode_and_bad_markers);
    RUN_TEST(test_live_adapter_handles_frame_gaps);
    return UNITY_END();
}
