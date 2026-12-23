/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_elero.h"
#include "subghz_blocks_math.h"
#include "m1_sub_ghz_decenc.h"
#ifdef M1_CAPTURE_INTEGRATION
#include "flipper_subghz.h"
#endif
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

static void test_whiten(uint8_t *data, uint8_t count)
{
    uint8_t key_msb = 1;
    uint8_t key_lsb = 0xFF;
    for (uint8_t i = 0; i < count; i++) {
        data[i] ^= key_lsb;
        for (uint8_t bit = 0; bit < 8u; bit++) {
            const uint8_t previous = key_msb;
            key_msb = (key_lsb & 1u) ^ ((key_lsb >> 5) & 1u);
            key_lsb = (key_lsb >> 1) | (previous << 7);
        }
    }
}

static void test_decode_command(uint8_t msg[8])
{
    static const uint8_t table[16] = {
        0x0A, 0x03, 0x01, 0x0C, 0x0D, 0x07, 0x0F, 0x06,
        0x00, 0x08, 0x0B, 0x0E, 0x09, 0x02, 0x05, 0x04,
    };
    for (uint8_t i = 0; i < 8u; i++)
        msg[i] = (table[msg[i] >> 4] << 4) | table[msg[i] & 15u];
    uint8_t key = 0xFE;
    for (uint8_t i = 0; i < 2u; i++) {
        const uint8_t low = (msg[i] - key) & 15u;
        msg[i] = ((msg[i] & 0xF0u) - (key & 0xF0u)) | low;
        key -= 0x22u;
    }
    const uint8_t xor0 = msg[0];
    const uint8_t xor1 = msg[1];
    for (uint8_t i = 0; i < 8u; i += 2u) {
        msg[i] ^= xor0;
        msg[i + 1u] ^= xor1;
    }
    key = 0xBA;
    for (uint8_t i = 2; i < 8u; i++) {
        const uint8_t low = (msg[i] - key) & 15u;
        msg[i] = ((msg[i] & 0xF0u) - (key & 0xF0u)) | low;
        key -= 0x22u;
    }
}

static void encode_command(const uint8_t plain[8], uint8_t encoded[8])
{
    memset(encoded, 0, 8);
    for (uint8_t i = 2; i < 8u; i++) {
        for (uint16_t value = 0; value <= 255u; value++) {
            uint8_t trial[8];
            memcpy(trial, encoded, 8);
            trial[i] = value;
            test_decode_command(trial);
            if (trial[i] == plain[i]) {
                encoded[i] = value;
                break;
            }
        }
    }
}

static uint8_t make_frame(uint8_t *frame, uint8_t counter, uint8_t channel,
                          uint32_t serial, const uint8_t *destinations,
                          uint8_t destination_count, uint8_t command)
{
    uint8_t count = 0;
    frame[count++] = 0;
    frame[count++] = counter;
    frame[count++] = 0x45;
    frame[count++] = 0x10;
    frame[count++] = 0x05;
    frame[count++] = 0x01;
    frame[count++] = channel;
    for (uint8_t copy = 0; copy < 3u; copy++) {
        frame[count++] = serial >> 16;
        frame[count++] = serial >> 8;
        frame[count++] = serial;
    }
    frame[count++] = destination_count;
    for (uint8_t i = 0; i < destination_count; i++)
        frame[count++] = destinations[i];
    frame[count++] = 0;
    frame[count++] = 3;
    const uint8_t plain[8] = {0, 0, command, 0, 0, 0, 0, 0};
    encode_command(plain, &frame[count]);
    count += 8;
    frame[0] = count - 1u;
    const uint16_t crc = subghz_protocol_blocks_crc16(frame, count, 0x8005u, 0xFFFFu);
    frame[count++] = crc >> 8;
    frame[count++] = crc;
    test_whiten(frame, count);
    return count;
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

static void emit_bits(TestPulse *pulses, uint16_t *count, const uint8_t *bytes,
                      uint16_t bit_count, uint16_t *bit_offset, uint16_t bit_us)
{
    while (bit_count-- > 0u) {
        const uint16_t i = (*bit_offset)++;
        emit(pulses, count, ((bytes[i / 8u] >> (7u - i % 8u)) & 1u) != 0u,
             bit_us);
    }
}

static uint16_t make_wire(TestPulse *pulses, const uint8_t *frame,
                          uint8_t frame_bytes, uint16_t bit_us, int16_t sync_flip)
{
    uint8_t preamble[12];
    memset(preamble, 0x55, sizeof(preamble));
    const uint8_t sync[4] = {0xA7, 0x23, 0xA7, 0x23};
    const uint8_t tail[2] = {0x55, 0x55};
    uint16_t count = 0;
    uint16_t offset = 0;
    emit_bits(pulses, &count, preamble, 96, &offset, bit_us);
    for (uint8_t i = 0; i < 31u; i++) {
        bool level = ((sync[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
        if (i == sync_flip)
            level = !level;
        emit(pulses, &count, level, bit_us);
    }
    offset = 0;
    emit_bits(pulses, &count, frame, frame_bytes * 8u, &offset, bit_us);
    offset = 0;
    emit_bits(pulses, &count, tail, 16, &offset, bit_us);
    emit(pulses, &count, false, 80000);
    return count;
}

static bool decode_pulses(const TestPulse *pulses, uint16_t count,
                          EleroSignal *signal)
{
    uint16_t durations[MAX_WIRE_PULSES];
    for (uint16_t i = 0; i < count; i++)
        durations[i] = pulses[i].duration;
    return elero_decode_pcm(durations, count, signal);
}

static void test_elero_decodes_channels_commands_and_clock_tolerance(void)
{
    const uint8_t destinations[] = {0x11, 0x22, 0x03};
    const uint8_t commands[] = {0x20, 0x10, 0x40};
    const uint16_t clocks[] = {12, 13, 14};
    for (uint8_t ndst = 1; ndst <= 3u; ndst++) {
        for (uint8_t cmd = 0; cmd < 3u; cmd++) {
            for (uint8_t clock = 0; clock < 3u; clock++) {
                uint8_t frame[ELERO_MAX_FRAME_BYTES];
                const uint8_t bytes = make_frame(frame, 0x7A, 0x11, 0x123456,
                                                 destinations, ndst, commands[cmd]);
                EleroSignal direct = {0};
                TEST_ASSERT_TRUE(elero_decode_frame(frame, bytes, &direct));
                TestPulse pulses[MAX_WIRE_PULSES];
                const uint16_t count = make_wire(pulses, frame, bytes, clocks[clock], -1);
                EleroSignal signal = {0};
                TEST_ASSERT_TRUE(decode_pulses(pulses, count, &signal));
                TEST_ASSERT_EQUAL_HEX32(0x123456, signal.serial);
                TEST_ASSERT_EQUAL_UINT8(0x7A, signal.counter);
                TEST_ASSERT_EQUAL_UINT8(commands[cmd], signal.button);
                TEST_ASSERT_EQUAL_UINT16(bytes * 8u, signal.bit_count);
                uint8_t plain[ELERO_MAX_FRAME_BYTES];
                memcpy(plain, frame, bytes);
                test_whiten(plain, bytes);
                uint64_t data = 0;
                uint64_t extra = 0;
                for (uint8_t i = 0; i < 8u; i++) {
                    data = (data << 8) | plain[i];
                    extra = (extra << 8) | plain[bytes - 8u + i];
                }
                TEST_ASSERT_EQUAL_HEX64(data, signal.data);
                TEST_ASSERT_EQUAL_HEX64(extra, signal.extra);
            }
        }
    }
}

static void test_elero_exact_tx_rx(void)
{
    const uint8_t destinations[] = {0x11, 0x22, 0x03};
    for (uint8_t ndst = 1; ndst <= 3u; ndst++) {
        uint8_t whitened[ELERO_MAX_FRAME_BYTES];
        const uint8_t count = make_frame(whitened, 0x7A, 0x11, 0x123456,
                                         destinations, ndst, 0x20);
        uint8_t raw[ELERO_MAX_FRAME_BYTES];
        memcpy(raw, whitened, count);
        test_whiten(raw, count);
        SubGhzKeyExtension extension = {.raw = raw, .raw_len = count};
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "Elero");
        params.bit_count = count * 8u;
        params.extension = &extension;
        const uint32_t required = elero_required_pairs(&params, 1u);
        TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
        SubGhzRawPair out[512];
        TEST_ASSERT_EQUAL_UINT32(required,
            elero_encode(&params, out, 512u, 1u));
        uint16_t durations[1024];
        uint32_t pulse_count = 0;
        for (uint32_t i = 0; i < required; i++) {
            if (out[i].high_us)
                durations[pulse_count++] = out[i].high_us;
            if (out[i].low_us)
                durations[pulse_count++] = out[i].low_us;
        }
        EleroSignal signal;
        TEST_ASSERT_TRUE(elero_decode_pcm(durations, pulse_count, &signal));
        TEST_ASSERT_EQUAL_HEX32(0x123456, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(0x7A, signal.counter);
        TEST_ASSERT_EQUAL_UINT8(0x20, signal.button);
        TEST_ASSERT_EQUAL_UINT16(count * 8u, signal.bit_count);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, signal.raw, count);
        TEST_ASSERT_EQUAL_UINT32(0u,
            elero_encode(&params, out, required - 1u, 1u));
        params.extension = NULL;
        TEST_ASSERT_EQUAL_UINT32(0u, elero_required_pairs(&params, 1u));
    }
}

static void test_elero_registry_adapter_commits_capture_fields(void)
{
    const uint8_t destination[] = {0x11};
    uint8_t frame[ELERO_MAX_FRAME_BYTES];
    const uint8_t bytes = make_frame(frame, 9, 0x11, 0x654321,
                                     destination, 1, 0x40);
    TestPulse pulses[MAX_WIRE_PULSES];
    const uint16_t count = make_wire(pulses, frame, bytes, 13, -1);
    for (uint16_t i = 0; i < count; i++)
        subghz_decenc_ctl.pulse_times[i] = pulses[i].duration;
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_elero(ELERO, count));
    TEST_ASSERT_EQUAL_HEX32(0x654321, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT32(9, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(0x40, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT16(bytes * 8u, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT16(13, subghz_decenc_ctl.ndecodeddelay);
    TEST_ASSERT_EQUAL_UINT8(bytes, subghz_decenc_ctl.capture_frame_len);
    uint8_t raw[ELERO_MAX_FRAME_BYTES];
    memcpy(raw, frame, bytes);
    test_whiten(raw, bytes);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, subghz_decenc_ctl.capture_frame, bytes);
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(ELERO, 0x654321));
}

#ifdef M1_CAPTURE_INTEGRATION
static bool capture_data_ready(void)
{
    return subghz_decenc_ctl.n64_decodedvalue != 0u;
}

static uint64_t capture_value(void)
{
    return subghz_decenc_ctl.n64_decodedvalue;
}

static uint16_t capture_bits(void)
{
    return subghz_decenc_ctl.ndecodedbitlength;
}

static uint16_t capture_delay(void)
{
    return subghz_decenc_ctl.ndecodeddelay;
}

static uint16_t capture_protocol(void)
{
    return subghz_decenc_ctl.ndecodedprotocol;
}

static int16_t capture_rssi(void)
{
    return subghz_decenc_ctl.ndecodedrssi;
}

static void capture_reset(void)
{
}

static void test_elero_live_decode_read_save_reload(void)
{
    const uint8_t destination[] = {0x11};
    uint8_t frame[ELERO_MAX_FRAME_BYTES];
    const uint8_t bytes = make_frame(frame, 9, 0x11, 0x654321,
                                     destination, 1, 0x40);
    TestPulse pulses[MAX_WIRE_PULSES];
    const uint16_t count = make_wire(pulses, frame, bytes, 13, -1);
    for (uint16_t i = 0; i < count; i++)
        subghz_decenc_ctl.pulse_times[i] = pulses[i].duration;
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_elero(ELERO, count));

    subghz_decenc_ctl.subghz_data_ready = capture_data_ready;
    subghz_decenc_ctl.subghz_reset_data = capture_reset;
    subghz_decenc_ctl.subghz_get_decoded_value = capture_value;
    subghz_decenc_ctl.subghz_get_decoded_bitlength = capture_bits;
    subghz_decenc_ctl.subghz_get_decoded_delay = capture_delay;
    subghz_decenc_ctl.subghz_get_decoded_protocol = capture_protocol;
    subghz_decenc_ctl.subghz_get_decoded_rssi = capture_rssi;
    SubGHz_Dec_Info_t info;
    memset(&info, 0, sizeof(info));
    TEST_ASSERT_TRUE(subghz_decenc_read(&info, false));
    TEST_ASSERT_EQUAL_UINT8(bytes, info.capture_frame_len);

    uint8_t raw[ELERO_MAX_FRAME_BYTES];
    const uint8_t raw_len = subghz_capture_raw_bytes(&info, raw);
    TEST_ASSERT_EQUAL_UINT8(bytes, raw_len);
    flipper_subghz_key_capture_t capture = {
        .frequency = 869400000,
        .preset = "FuriHalSubGhzPresetMSK99_97KbAsync",
        .protocol = "Elero",
        .bit_count = info.bit_len,
        .key = info.key,
        .key_2 = info.key2,
        .key_2_len = subghz_capture_key2_len_for_bits(info.protocol, info.serial_number,
                                                       info.bit_len),
        .serial = info.serial_number,
        .button = info.button_id,
        .counter = info.rolling_code,
        .te = info.te,
        .raw_len = raw_len,
        .raw_tail = raw,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_elero_live.sgh" : "/tmp/test_elero_live.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        flipper_subghz_key_file_t loaded;
        TEST_ASSERT_TRUE(flipper_subghz_load_key_file(path, &loaded));
        TEST_ASSERT_EQUAL_UINT8(raw_len, loaded.raw_len);
        TEST_ASSERT_EQUAL_HEX64(info.key2, loaded.key_2);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, loaded.raw_tail, raw_len);
        remove(path);
    }
}
#endif

static void test_elero_rejects_crc_sync_length_and_rate_errors(void)
{
    const uint8_t destination[] = {0x11};
    uint8_t frame[ELERO_MAX_FRAME_BYTES];
    uint8_t bytes = make_frame(frame, 1, 0x11, 0x123456, destination, 1, 0x20);
    TestPulse pulses[MAX_WIRE_PULSES];
    EleroSignal signal;

    frame[12] ^= 1u;
    uint16_t count = make_wire(pulses, frame, bytes, 13, -1);
    TEST_ASSERT_FALSE(decode_pulses(pulses, count, &signal));
    bytes = make_frame(frame, 1, 0x11, 0x123456, destination, 1, 0x20);
    count = make_wire(pulses, frame, bytes - 1u, 13, -1);
    TEST_ASSERT_FALSE(decode_pulses(pulses, count, &signal));
    count = make_wire(pulses, frame, bytes, 20, -1);
    TEST_ASSERT_FALSE(decode_pulses(pulses, count, &signal));
    count = make_wire(pulses, frame, bytes, 13, 5);
    TEST_ASSERT_FALSE(decode_pulses(pulses, count, &signal));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_elero_decodes_channels_commands_and_clock_tolerance);
    RUN_TEST(test_elero_exact_tx_rx);
    RUN_TEST(test_elero_registry_adapter_commits_capture_fields);
#ifdef M1_CAPTURE_INTEGRATION
    RUN_TEST(test_elero_live_decode_read_save_reload);
#endif
    RUN_TEST(test_elero_rejects_crc_sync_length_and_rate_errors);
    return UNITY_END();
}
