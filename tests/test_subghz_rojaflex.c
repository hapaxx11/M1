/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_rojaflex.h"
#include "subghz_blocks_math.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>

#define MAX_WIRE_PULSES 512u

typedef struct {
    bool level;
    uint32_t duration;
} TestPulse;

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
}

void tearDown(void) {}

static uint8_t make_frame(uint8_t *frame, uint32_t serial, uint8_t channel,
                          uint8_t command, uint8_t value, uint8_t token,
                          bool with_crc)
{
    frame[0] = 8;
    frame[1] = serial >> 20;
    frame[2] = serial >> 12;
    frame[3] = serial >> 4;
    frame[4] = ((serial & 15u) << 4) | (channel & 15u);
    frame[5] = command;
    frame[6] = value;
    frame[7] = token;
    uint8_t sum = 0;
    for (uint8_t i = 1; i < 8u; i++)
        sum += frame[i];
    frame[8] = sum;
    if (!with_crc)
        return 9;
    const uint16_t crc = subghz_protocol_blocks_crc16(frame, 9, 0x8005u, 0xFFFFu);
    frame[9] = crc >> 8;
    frame[10] = crc;
    return 11;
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

static void emit_bytes(TestPulse *pulses, uint16_t *count, const uint8_t *bytes,
                       uint8_t byte_count, uint16_t bit_us)
{
    for (uint8_t i = 0; i < byte_count; i++) {
        for (uint8_t bit = 0; bit < 8u; bit++)
            emit(pulses, count, ((bytes[i] >> (7u - bit)) & 1u) != 0u, bit_us);
    }
}

static uint16_t make_wire(TestPulse *pulses, const uint8_t *frame,
                          uint8_t frame_bytes, uint16_t bit_us, bool bad_sync)
{
    const uint8_t prefix[] = {0xAA, 0xAA, 0xAA, 0xAA,
                              0xD3, 0x91, 0xD3, 0x91};
    uint16_t count = 0;
    emit_bytes(pulses, &count, prefix, 4, bit_us);
    emit_bytes(pulses, &count, prefix + 4, bad_sync ? 3u : 4u, bit_us);
    if (bad_sync)
        emit_bytes(pulses, &count, (const uint8_t[]){0x80}, 1, bit_us);
    emit_bytes(pulses, &count, frame, frame_bytes, bit_us);
    emit(pulses, &count, false, 80000);
    return count;
}

static bool decode_pulses(const TestPulse *pulses, uint16_t count,
                          RojaFlexSignal *signal)
{
    uint16_t durations[MAX_WIRE_PULSES];
    for (uint16_t i = 0; i < count; i++)
        durations[i] = pulses[i].duration;
    return rojaflex_decode_pcm(durations, count, signal);
}

static void assert_fields(const RojaFlexSignal *signal, const uint8_t *frame,
                          uint8_t count, uint32_t serial, uint8_t command,
                          RojaFlexModel model)
{
    TEST_ASSERT_EQUAL_HEX32(serial, signal->serial);
    TEST_ASSERT_EQUAL_UINT8(command, signal->button);
    TEST_ASSERT_EQUAL_UINT16(count * 8u, signal->bit_count);
    TEST_ASSERT_EQUAL(model, signal->model);
    uint64_t data = 0;
    uint64_t extra = 0;
    for (uint8_t i = 0; i < count; i++) {
        if (i < 8u)
            data = (data << 8) | frame[i];
        else
            extra = (extra << 8) | frame[i];
    }
    TEST_ASSERT_EQUAL_HEX64(data, signal->data);
    TEST_ASSERT_EQUAL_HEX64(extra, signal->extra);
}

static void test_rojaflex_decodes_remote_shutter_bridge_and_other(void)
{
    const uint16_t clocks[] = {96, 100, 104};
    const uint8_t commands[] = {0x0A, 0x1A, 0x8A, 0x9A, 0xDA, 0xEA};
    for (uint8_t cmd = 0; cmd < 6u; cmd++) {
        for (uint8_t clock = 0; clock < 3u; clock++) {
            uint8_t frame[11];
            const uint8_t count = make_frame(frame, 0x1A2B3C4, cmd,
                                             commands[cmd], 1, commands[cmd], true);
            TestPulse pulses[MAX_WIRE_PULSES];
            const uint16_t pulse_count = make_wire(pulses, frame, count,
                                                   clocks[clock], false);
            RojaFlexSignal signal;
            TEST_ASSERT_TRUE(decode_pulses(pulses, pulse_count, &signal));
            assert_fields(&signal, frame, count, 0x1A2B3C4, commands[cmd],
                          RojaFlexModelRemote);
        }
    }

    struct {
        uint32_t serial;
        uint8_t command;
        bool crc;
        RojaFlexModel model;
    } variants[] = {
        {0x0123456, 0x1A, false, RojaFlexModelBridge},
        {0x0000001, 0xB5, true, RojaFlexModelShutter},
        {0x0ABCDEF, 0x01, true, RojaFlexModelOther},
    };
    for (uint8_t i = 0; i < 3u; i++) {
        uint8_t frame[11];
        const uint8_t count = make_frame(frame, variants[i].serial, 2,
                                         variants[i].command, 1, 0x1A,
                                         variants[i].crc);
        TestPulse pulses[MAX_WIRE_PULSES];
        const uint16_t pulse_count = make_wire(pulses, frame, count, 100, false);
        RojaFlexSignal signal;
        TEST_ASSERT_TRUE(decode_pulses(pulses, pulse_count, &signal));
        assert_fields(&signal, frame, count, variants[i].serial,
                      variants[i].command, variants[i].model);
    }
}

static void test_rojaflex_recovers_crc_frames_with_trailing_zero_bits(void)
{
    uint16_t endings = 0;
    for (uint16_t token = 0; token <= 255u; token++) {
        uint8_t frame[11];
        make_frame(frame, 0x0123456, 1, 0x8A, 1, token, true);
        if ((frame[10] & 1u) != 0u)
            continue;
        endings++;
        TestPulse pulses[MAX_WIRE_PULSES];
        const uint16_t count = make_wire(pulses, frame, 11, 100, false);
        RojaFlexSignal signal;
        TEST_ASSERT_TRUE(decode_pulses(pulses, count, &signal));
        TEST_ASSERT_EQUAL_UINT16(88, signal.bit_count);
    }
    TEST_ASSERT_GREATER_THAN_UINT16(100, endings);
}

static void test_rojaflex_exact_tx_rx(void)
{
    for (uint8_t with_crc = 0; with_crc < 2u; with_crc++) {
        uint8_t frame[11];
        const uint8_t count = make_frame(frame, 0x0123456, 5, 0x1A, 1, 0x1A,
                                         with_crc != 0u);
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "RojaFlex-Remote");
        params.bit_count = count * 8u;
        for (uint8_t i = 0; i < count; i++) {
            if (i < 8u)
                params.key_value = (params.key_value << 8) | frame[i];
            else
                params.key2 = (params.key2 << 8) | frame[i];
        }
        params.key2_present = true;
        const uint32_t required = rojaflex_required_pairs(&params, 1u);
        TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
        SubGhzRawPair out[256];
        TEST_ASSERT_EQUAL_UINT32(required,
            rojaflex_encode(&params, out, 256u, 1u));
        uint16_t durations[512];
        uint32_t pulse_count = 0;
        for (uint32_t i = 0; i < required; i++) {
            if (out[i].high_us)
                durations[pulse_count++] = out[i].high_us;
            if (out[i].low_us)
                durations[pulse_count++] = out[i].low_us;
        }
        RojaFlexSignal signal;
        TEST_ASSERT_TRUE(rojaflex_decode_pcm(durations, pulse_count, &signal));
        assert_fields(&signal, frame, count, 0x0123456, 0x1A,
                      with_crc ? RojaFlexModelRemote : RojaFlexModelBridge);
        TEST_ASSERT_EQUAL_UINT32(0u,
            rojaflex_encode(&params, out, required - 1u, 1u));
        params.key2_present = false;
        TEST_ASSERT_EQUAL_UINT32(0u, rojaflex_required_pairs(&params, 1u));
    }
}

static void test_rojaflex_registry_adapter_commits_capture_fields(void)
{
    uint8_t frame[11];
    const uint8_t count = make_frame(frame, 0x0123456, 5, 0x1A, 1, 0x1A, true);
    TestPulse pulses[MAX_WIRE_PULSES];
    const uint16_t pulse_count = make_wire(pulses, frame, count, 100, false);
    for (uint16_t i = 0; i < pulse_count; i++)
        subghz_decenc_ctl.pulse_times[i] = pulses[i].duration;
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_rojaflex(ROJAFLEX, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x0123456, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(0x1A, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT16(88, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT16(100, subghz_decenc_ctl.ndecodeddelay);
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(ROJAFLEX, 0x123456));
}

static void test_rojaflex_rejects_bad_crc_token_sync_length_and_rate(void)
{
    uint8_t frame[11];
    uint8_t count = make_frame(frame, 0x0123456, 5, 0x1A, 1, 0x1A, true);
    TestPulse pulses[MAX_WIRE_PULSES];
    RojaFlexSignal signal;

    frame[6] ^= 1u;
    uint16_t pulse_count = make_wire(pulses, frame, count, 100, false);
    TEST_ASSERT_FALSE(decode_pulses(pulses, pulse_count, &signal));
    count = make_frame(frame, 0x0123456, 5, 0x1A, 1, 0x1A, true);
    pulse_count = make_wire(pulses, frame, count, 100, true);
    TEST_ASSERT_FALSE(decode_pulses(pulses, pulse_count, &signal));
    pulse_count = make_wire(pulses, frame, 5, 100, false);
    TEST_ASSERT_FALSE(decode_pulses(pulses, pulse_count, &signal));
    pulse_count = make_wire(pulses, frame, count, 160, false);
    TEST_ASSERT_FALSE(decode_pulses(pulses, pulse_count, &signal));

    count = make_frame(frame, 0x0123456, 2, 0x1A, 1, 0x1A, false);
    frame[8] ^= 0x40;
    pulse_count = make_wire(pulses, frame, count, 100, false);
    TEST_ASSERT_FALSE(decode_pulses(pulses, pulse_count, &signal));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_rojaflex_decodes_remote_shutter_bridge_and_other);
    RUN_TEST(test_rojaflex_recovers_crc_frames_with_trailing_zero_bits);
    RUN_TEST(test_rojaflex_exact_tx_rx);
    RUN_TEST(test_rojaflex_registry_adapter_commits_capture_fields);
    RUN_TEST(test_rojaflex_rejects_bad_crc_token_sync_length_and_rate);
    return UNITY_END();
}
