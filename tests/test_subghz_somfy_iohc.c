/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_somfy_iohc.h"
#include "subghz_blocks_math.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

#define MAX_WIRE_PULSES 1024u

typedef struct {
    bool level;
    uint32_t duration;
} TestPulse;

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
}

void tearDown(void) {}

static uint8_t make_message(uint8_t *message, bool one_way)
{
    memset(message, 0, SOMFY_IOHC_MAX_MESSAGE_BYTES);
    const uint8_t msg_len = 16;
    const uint8_t total = msg_len + 3u;
    message[0] = msg_len | (one_way ? 0x20u : 0u);
    message[1] = 0x02;
    message[2] = 0x65;
    message[3] = 0x43;
    message[4] = 0x21;
    message[5] = 0x12;
    message[6] = 0x34;
    message[7] = 0x56;
    message[8] = 0x61;
    message[9] = 0x12;
    message[10] = 0x34;
    for (uint8_t i = 11; i < total - 2u; i++)
        message[i] = 0xA0u + i;
    const uint16_t crc = subghz_protocol_blocks_crc16lsb(message, total - 2u,
                                                          0x8408u, 0);
    message[total - 2u] = crc;
    message[total - 1u] = crc >> 8;
    return total;
}

static void emit(TestPulse *pulses, uint16_t *count, bool level, uint32_t duration)
{
    TEST_ASSERT_LESS_THAN_UINT16(MAX_WIRE_PULSES, *count);
    if (*count > 0u && pulses[*count - 1u].level == level) {
        pulses[*count - 1u].duration += duration;
        return;
    }
    pulses[*count].level = level;
    pulses[*count].duration = duration;
    (*count)++;
}

static void emit_msb(TestPulse *pulses, uint16_t *count, uint8_t value,
                     uint16_t bit_us)
{
    for (uint8_t i = 0; i < 8u; i++)
        emit(pulses, count, ((value >> (7u - i)) & 1u) != 0u, bit_us);
}

static void emit_uart(TestPulse *pulses, uint16_t *count, uint8_t value,
                      uint16_t bit_us, bool stop)
{
    emit(pulses, count, false, bit_us);
    for (uint8_t i = 0; i < 8u; i++)
        emit(pulses, count, ((value >> i) & 1u) != 0u, bit_us);
    emit(pulses, count, stop, bit_us);
}

static uint16_t make_wire(TestPulse *pulses, const uint8_t *message,
                          uint8_t message_count, uint16_t bit_us,
                          int16_t broken_stop, bool broken_sync)
{
    uint16_t count = 0;
    for (uint8_t i = 0; i < 8u; i++)
        emit_msb(pulses, &count, 0x55, bit_us);
    emit_uart(pulses, &count, 0xFF, bit_us, true);
    emit_uart(pulses, &count, broken_sync ? 0x32u : 0x33u, bit_us, true);
    for (uint8_t i = 0; i < message_count; i++)
        emit_uart(pulses, &count, message[i], bit_us, i != broken_stop);
    emit(pulses, &count, false, 80000);
    return count;
}

static bool decode_pulses(const TestPulse *pulses, uint16_t count,
                          SomfyIohcSignal *signal)
{
    uint16_t durations[MAX_WIRE_PULSES];
    for (uint16_t i = 0; i < count; i++)
        durations[i] = pulses[i].duration;
    return somfy_iohc_decode_pcm(durations, count, signal);
}

static void assert_signal_fields(const SomfyIohcSignal *signal,
                                 const uint8_t *message, uint8_t count,
                                 bool one_way)
{
    TEST_ASSERT_EQUAL_HEX32(0x123456, signal->serial);
    TEST_ASSERT_EQUAL_UINT8(0x61, signal->button);
    TEST_ASSERT_EQUAL_UINT16(one_way ? 0x1234 : 0, signal->counter);
    TEST_ASSERT_EQUAL_UINT16(count * 8u, signal->bit_count);
    uint64_t data = 0;
    uint64_t extra = 0;
    for (uint8_t i = 0; i < 8u; i++) {
        data = (data << 8) | message[i];
        extra = (extra << 8) | message[count - 8u + i];
    }
    TEST_ASSERT_EQUAL_HEX64(data, signal->data);
    TEST_ASSERT_EQUAL_HEX64(extra, signal->extra);
}

static void test_somfy_iohc_decodes_one_way_and_clock_tolerance(void)
{
    uint8_t message[SOMFY_IOHC_MAX_MESSAGE_BYTES];
    const uint8_t count = make_message(message, true);
    SomfyIohcSignal direct;
    TEST_ASSERT_TRUE(somfy_iohc_decode_message(message, count, &direct));
    assert_signal_fields(&direct, message, count, true);
    const uint16_t clocks[] = {25, 26, 27};
    for (uint8_t i = 0; i < 3u; i++) {
        TestPulse pulses[MAX_WIRE_PULSES];
        const uint16_t pulses_count = make_wire(pulses, message, count,
                                                clocks[i], -1, false);
        SomfyIohcSignal signal;
        TEST_ASSERT_TRUE(decode_pulses(pulses, pulses_count, &signal));
        assert_signal_fields(&signal, message, count, true);
    }
}

static void test_somfy_iohc_mode_zero_has_no_counter(void)
{
    uint8_t message[SOMFY_IOHC_MAX_MESSAGE_BYTES];
    const uint8_t count = make_message(message, false);
    TestPulse pulses[MAX_WIRE_PULSES];
    const uint16_t pulse_count = make_wire(pulses, message, count, 26, -1, false);
    SomfyIohcSignal signal;
    TEST_ASSERT_TRUE(decode_pulses(pulses, pulse_count, &signal));
    assert_signal_fields(&signal, message, count, false);
}

static void test_somfy_iohc_exact_tx_rx(void)
{
    for (uint8_t one_way = 0; one_way < 2u; one_way++) {
        uint8_t message[SOMFY_IOHC_MAX_MESSAGE_BYTES];
        const uint8_t count = make_message(message, one_way != 0u);
        SubGhzKeyExtension extension = {.raw = message, .raw_len = count};
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "Somfy-IOHC");
        params.bit_count = count * 8u;
        params.extension = &extension;
        const uint32_t required = somfy_iohc_required_pairs(&params, 1u);
        TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
        SubGhzRawPair out[512];
        TEST_ASSERT_EQUAL_UINT32(required,
            somfy_iohc_encode(&params, out, 512u, 1u));
        uint16_t durations[1024];
        uint32_t pulse_count = 0;
        for (uint32_t i = 0; i < required; i++) {
            if (out[i].high_us)
                durations[pulse_count++] = out[i].high_us;
            if (out[i].low_us)
                durations[pulse_count++] = out[i].low_us;
        }
        SomfyIohcSignal signal;
        TEST_ASSERT_TRUE(somfy_iohc_decode_pcm(durations, pulse_count, &signal));
        assert_signal_fields(&signal, message, count, one_way != 0u);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(message, signal.raw, count);
        TEST_ASSERT_EQUAL_UINT32(0u,
            somfy_iohc_encode(&params, out, required - 1u, 1u));
        params.extension = NULL;
        TEST_ASSERT_EQUAL_UINT32(0u, somfy_iohc_required_pairs(&params, 1u));
    }
}

static void test_somfy_iohc_registry_adapter_commits_capture_fields(void)
{
    uint8_t message[SOMFY_IOHC_MAX_MESSAGE_BYTES];
    const uint8_t count = make_message(message, true);
    TestPulse pulses[MAX_WIRE_PULSES];
    const uint16_t pulse_count = make_wire(pulses, message, count, 26, -1, false);
    for (uint16_t i = 0; i < pulse_count; i++)
        subghz_decenc_ctl.pulse_times[i] = pulses[i].duration;
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_somfy_iohc(SOMFY_IOHC, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x123456, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT32(0x1234, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(0x61, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT16(count * 8u, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT16(26, subghz_decenc_ctl.ndecodeddelay);
    TEST_ASSERT_EQUAL_UINT8(count, subghz_decenc_ctl.capture_frame_len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(message, subghz_decenc_ctl.capture_frame, count);
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(SOMFY_IOHC, 0x123456));
}

static void test_somfy_iohc_rejects_crc_length_stop_sync_and_rate_errors(void)
{
    uint8_t message[SOMFY_IOHC_MAX_MESSAGE_BYTES];
    const uint8_t count = make_message(message, true);
    TestPulse pulses[MAX_WIRE_PULSES];
    SomfyIohcSignal signal;

    message[8] ^= 1u;
    TEST_ASSERT_FALSE(somfy_iohc_decode_message(message, count, &signal));
    uint16_t pulse_count = make_wire(pulses, message, count, 26, -1, false);
    TEST_ASSERT_FALSE(decode_pulses(pulses, pulse_count, &signal));

    make_message(message, true);
    message[0] = (message[0] & 0xE0u) | 7u;
    TEST_ASSERT_FALSE(somfy_iohc_decode_message(message, count, &signal));
    make_message(message, true);
    pulse_count = make_wire(pulses, message, count, 26, 5, false);
    TEST_ASSERT_FALSE(decode_pulses(pulses, pulse_count, &signal));
    pulse_count = make_wire(pulses, message, count, 26, -1, true);
    TEST_ASSERT_FALSE(decode_pulses(pulses, pulse_count, &signal));
    pulse_count = make_wire(pulses, message, count, 40, -1, false);
    TEST_ASSERT_FALSE(decode_pulses(pulses, pulse_count, &signal));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_somfy_iohc_decodes_one_way_and_clock_tolerance);
    RUN_TEST(test_somfy_iohc_mode_zero_has_no_counter);
    RUN_TEST(test_somfy_iohc_exact_tx_rx);
    RUN_TEST(test_somfy_iohc_registry_adapter_commits_capture_fields);
    RUN_TEST(test_somfy_iohc_rejects_crc_length_stop_sync_and_rate_errors);
    return UNITY_END();
}
