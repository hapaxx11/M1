/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_auto_burst.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

#define MAX_PULSES 1024u

typedef struct {
    bool level;
    uint32_t duration;
} TestPulse;

static TestPulse pulses[MAX_PULSES];
static uint16_t pulse_count;

void setUp(void)
{
    pulse_count = 0;
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_auto_burst_reset();
}

void tearDown(void) {}

static void emit(bool level, uint32_t duration)
{
    if (pulse_count > 0u && pulses[pulse_count - 1u].level == level) {
        pulses[pulse_count - 1u].duration += duration;
        return;
    }
    TEST_ASSERT_LESS_THAN_UINT16(MAX_PULSES, pulse_count);
    pulses[pulse_count].level = level;
    pulses[pulse_count].duration = duration;
    pulse_count++;
}

static void half(bool level, uint16_t te)
{
    emit(level, te);
}

static void manchester_bit(bool bit, uint16_t te)
{
    half(bit, te);
    half(!bit, te);
}

static void bits64(uint64_t value, uint8_t count, uint16_t te)
{
    for (uint8_t i = 0; i < count; i++)
        manchester_bit(((value >> (count - 1u - i)) & 1u) != 0u, te);
}

static uint8_t feed_renault(RenaultOneButtonDecoder *decoder,
                            SubGhzAutoBurstSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (renault_one_button_feed(decoder, pulses[i].level,
                                    pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static uint8_t feed_isuzu(IsuzuStaticDecoder *decoder, SubGhzAutoBurstSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (isuzu_static_feed(decoder, pulses[i].level,
                              pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void renault_copy(uint64_t data, uint8_t check, uint8_t lead)
{
    emit(true, 8700);
    for (uint8_t i = 0; i < lead; i++)
        manchester_bit(false, 473);
    bits64(data, 64, 473);
    bits64(check, 8, 473);
    half(true, 473);
    emit(false, 14000);
}

static void isuzu_copy(uint64_t data, uint8_t tail, uint32_t gap)
{
    bits64(data, 64, 523);
    bits64(tail, 2, 523);
    emit(false, gap);
}

static void test_renault_valid_frame_and_fields(void)
{
    RenaultOneButtonDecoder decoder;
    renault_one_button_init(&decoder);
    renault_copy(0x30A84DCF9013E860ULL, 0x11, 3);
    SubGhzAutoBurstSignal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_renault(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x30A84DCF9013E860ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX64(0x11, signal.key2);
    TEST_ASSERT_EQUAL_HEX32(0x0A84DC, signal.serial);
    TEST_ASSERT_EQUAL_UINT16(72, signal.bit_count);
}

static void test_renault_rejections_and_repeated_copies(void)
{
    RenaultOneButtonDecoder decoder;
    SubGhzAutoBurstSignal signal;
    renault_one_button_init(&decoder);
    renault_copy(0x30A84DCF9013E860ULL, 0x51, 3);
    TEST_ASSERT_EQUAL_UINT8(0, feed_renault(&decoder, &signal));

    pulse_count = 0;
    renault_one_button_reset(&decoder);
    renault_copy(0x30A84DCF9013E860ULL, 0x11, 1);
    TEST_ASSERT_EQUAL_UINT8(0, feed_renault(&decoder, &signal));

    pulse_count = 0;
    renault_one_button_reset(&decoder);
    renault_copy(0x20A84DCF9013E860ULL, 0x21, 3);
    TEST_ASSERT_EQUAL_UINT8(0, feed_renault(&decoder, &signal));

    pulse_count = 0;
    renault_one_button_reset(&decoder);
    for (uint8_t i = 0; i < 4u; i++)
        renault_copy(0x30A84DCF9013E860ULL, 0x11, 3);
    TEST_ASSERT_EQUAL_UINT8(4, feed_renault(&decoder, &signal));
}

static void test_isuzu_requires_matching_nearby_copy(void)
{
    IsuzuStaticDecoder decoder;
    isuzu_static_init(&decoder);
    for (uint8_t i = 0; i < 3u; i++)
        isuzu_copy(0x01100183250E81FFULL, 3, 2100);
    SubGhzAutoBurstSignal signal;
    TEST_ASSERT_EQUAL_UINT8(2, feed_isuzu(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x01100183250E81FFULL, signal.data);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    TEST_ASSERT_EQUAL_UINT16(64, signal.bit_count);
}

static void test_isuzu_rejections(void)
{
    IsuzuStaticDecoder decoder;
    SubGhzAutoBurstSignal signal;
    isuzu_static_init(&decoder);
    isuzu_copy(0x01100183250E81FFULL, 3, 2100);
    isuzu_copy(0x01100183250E81FEULL, 3, 2100);
    TEST_ASSERT_EQUAL_UINT8(0, feed_isuzu(&decoder, &signal));

    pulse_count = 0;
    isuzu_static_reset(&decoder);
    isuzu_copy(0x01100183250E81FFULL, 3, 400000);
    isuzu_copy(0x01100183250E81FFULL, 3, 2100);
    TEST_ASSERT_EQUAL_UINT8(0, feed_isuzu(&decoder, &signal));

    pulse_count = 0;
    isuzu_static_reset(&decoder);
    for (uint8_t i = 0; i < 2u; i++)
        isuzu_copy(0x01100183250E81FFULL, 2, 2100);
    TEST_ASSERT_EQUAL_UINT8(0, feed_isuzu(&decoder, &signal));
}

static void copy_to_adapter(void)
{
    TEST_ASSERT_LESS_OR_EQUAL_UINT16(PACKET_PULSE_COUNT_MAX, pulse_count);
    for (uint16_t i = 0; i < pulse_count; i++) {
        if (i > 0u)
            TEST_ASSERT_NOT_EQUAL(pulses[i - 1u].level, pulses[i].level);
        subghz_decenc_ctl.pulse_times[i] = pulses[i].duration;
    }
}

static void test_registry_adapters_and_capture_width(void)
{
    renault_copy(0x30A84DCF9013E860ULL, 0x11, 3);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_renault_one_button(RENAULT_ONE_BUTTON, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x30A84DCF9013E860ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX64(0x11, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_HEX32(0x0A84DC, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(RENAULT_ONE_BUTTON, 0));
    TEST_ASSERT_EQUAL_UINT8(0, subghz_capture_key2_len(ISUZU_STATIC, 0));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_renault_valid_frame_and_fields);
    RUN_TEST(test_renault_rejections_and_repeated_copies);
    RUN_TEST(test_isuzu_requires_matching_nearby_copy);
    RUN_TEST(test_isuzu_rejections);
    RUN_TEST(test_registry_adapters_and_capture_width);
    return UNITY_END();
}
