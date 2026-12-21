/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_hcs.h"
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

static void add_bit(uint8_t *bytes, uint16_t bit, bool value)
{
    if (value)
        bytes[bit / 8u] |= 1u << (7u - bit % 8u);
}

static uint8_t make_361(uint8_t *bytes, uint32_t hop, uint32_t serial,
                        uint8_t button, bool vlow)
{
    memset(bytes, 0, 9);
    const uint32_t fix = ((uint32_t)button << 28) | serial;
    for (uint8_t i = 0; i < 32u; i++) {
        add_bit(bytes, i, ((hop >> i) & 1u) != 0u);
        add_bit(bytes, i + 32u, ((fix >> i) & 1u) != 0u);
    }
    add_bit(bytes, 64, vlow);
    uint8_t crc = 0;
    for (uint8_t i = 0; i < 65u; i++) {
        const uint8_t bit = (bytes[i / 8u] >> (7u - i % 8u)) & 1u;
        const uint8_t crc_bit = ((crc >> 1) ^ bit) & 1u;
        crc = crc_bit | (((crc_bit ^ crc) << 1) & 2u);
    }
    add_bit(bytes, 65, ((crc >> 1) & 1u) != 0u);
    add_bit(bytes, 66, (crc & 1u) != 0u);
    return 67;
}

static uint8_t crc_362(const uint8_t *bytes)
{
    uint8_t crc0 = 0;
    uint8_t crc1 = 0;
    for (uint8_t i = 0; i < 65u; i++) {
        const uint8_t bit = (bytes[i / 8u] >> (7u - i % 8u)) & 1u;
        const uint8_t next1 = crc0 ^ bit;
        const uint8_t next0 = crc0 ^ bit ^ crc1;
        crc0 = next0;
        crc1 = next1;
    }
    return (crc1 << 1) | crc0;
}

static uint8_t make_362(uint8_t *bytes, uint32_t hop, uint32_t serial,
                        uint8_t button, bool vlow, uint8_t queue)
{
    memset(bytes, 0, 9);
    const uint32_t fix = ((uint32_t)button << 28) | serial;
    for (uint8_t i = 0; i < 32u; i++) {
        add_bit(bytes, i, ((hop >> i) & 1u) != 0u);
        add_bit(bytes, i + 32u, ((fix >> i) & 1u) != 0u);
    }
    add_bit(bytes, 64, vlow);
    const uint8_t crc = crc_362(bytes);
    add_bit(bytes, 65, (crc & 1u) != 0u);
    add_bit(bytes, 66, ((crc >> 1) & 1u) != 0u);
    add_bit(bytes, 67, (queue & 1u) != 0u);
    add_bit(bytes, 68, ((queue >> 1) & 1u) != 0u);
    return 69;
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

static void emit_pwm_data(TestPulse *pulses, uint16_t *count,
                          const uint8_t *bytes, uint8_t bits, uint16_t te)
{
    for (uint8_t bit = 0; bit < bits; bit++) {
        const bool value = ((bytes[bit / 8u] >> (7u - bit % 8u)) & 1u) != 0u;
        emit(pulses, count, true, value ? te : te * 2u);
        emit(pulses, count, false, value ? te * 2u : te);
    }
}

static uint16_t wire_361_pwm(TestPulse *pulses, const uint8_t *bytes,
                             uint16_t te, uint8_t pre, bool sync)
{
    uint16_t count = 0;
    for (uint8_t i = 0; i < pre; i++) {
        emit(pulses, &count, true, te);
        emit(pulses, &count, false, !sync && i + 1u == pre ? te * 10u : te * 2u);
    }
    if (sync) {
        emit(pulses, &count, true, te * 10u);
        emit(pulses, &count, false, te * 10u);
    }
    emit_pwm_data(pulses, &count, bytes, 67, te);
    emit(pulses, &count, false, 50000);
    return count;
}

static uint16_t wire_361_piwm(TestPulse *pulses, const uint8_t *bytes, uint16_t te)
{
    uint16_t count = 0;
    for (uint8_t i = 0; i < 12u; i++)
        emit(pulses, &count, (i & 1u) == 0u, (i & 1u) == 0u ? te : te * 2u);
    emit(pulses, &count, true, te * 10u);
    emit(pulses, &count, false, te * 10u);
    for (uint8_t bit = 0; bit < 67u; bit++) {
        const bool value = ((bytes[bit / 8u] >> (7u - bit % 8u)) & 1u) != 0u;
        emit(pulses, &count, (bit & 1u) == 0u, value ? te : te * 2u);
    }
    emit(pulses, &count, false, 50000);
    return count;
}

static uint16_t wire_362_pwm(TestPulse *pulses, const uint8_t *bytes, uint16_t te)
{
    uint16_t count = 0;
    for (uint8_t i = 0; i < 12u; i++) {
        emit(pulses, &count, true, te);
        emit(pulses, &count, false, i == 11u ? te * 3u : te);
    }
    emit_pwm_data(pulses, &count, bytes, 69, te);
    emit(pulses, &count, false, 50000);
    return count;
}

static uint16_t wire_362_mc(TestPulse *pulses, const uint8_t *bytes, uint16_t te,
                            bool bad_start)
{
    uint16_t count = 0;
    for (uint8_t i = 0; i < 12u; i++) {
        emit(pulses, &count, true, te);
        emit(pulses, &count, false, i == 11u ? te * 4u : te);
    }
    emit(pulses, &count, true, bad_start ? te * 3u : te);
    emit(pulses, &count, false, te);
    for (uint8_t bit = 0; bit < 69u; bit++) {
        const bool value = ((bytes[bit / 8u] >> (7u - bit % 8u)) & 1u) != 0u;
        emit(pulses, &count, value, te);
        emit(pulses, &count, !value, te);
    }
    emit(pulses, &count, true, te);
    emit(pulses, &count, false, 50000);
    return count;
}

static bool decode(const TestPulse *pulses, uint16_t count, bool hcs362,
                   HcsSignal *signal)
{
    uint16_t durations[MAX_WIRE_PULSES];
    for (uint16_t i = 0; i < count; i++)
        durations[i] = pulses[i].duration;
    return hcs362 ? hcs362_decode(durations, count, signal)
                  : hcs361_decode(durations, count, signal);
}

static void assert_fields(const HcsSignal *signal, const uint8_t *bytes,
                          uint32_t serial, uint8_t button, uint8_t bits)
{
    uint64_t data = 0;
    for (uint8_t i = 0; i < 8u; i++)
        data = (data << 8) | bytes[i];
    TEST_ASSERT_EQUAL_HEX64(data, signal->data);
    TEST_ASSERT_EQUAL_HEX32(serial, signal->serial);
    TEST_ASSERT_EQUAL_UINT8(button, signal->button);
    TEST_ASSERT_EQUAL_UINT8(bits, signal->bit_count);
}

static void test_hcs361_decodes_all_six_variants(void)
{
    uint8_t bytes[9];
    make_361(bytes, 0xD6D58B8A, 0x00A0145B, 0x2, false);
    for (uint8_t variant = 0; variant < 6u; variant++) {
        TestPulse pulses[MAX_WIRE_PULSES];
        const uint16_t tes[] = {400, 200, 200, 100, 400, 200};
        const uint16_t count = variant < 2u
            ? wire_361_pwm(pulses, bytes, tes[variant], 6, true)
            : variant < 4u
                ? wire_361_pwm(pulses, bytes, tes[variant], 10, false)
                : wire_361_piwm(pulses, bytes, tes[variant]);
        HcsSignal signal = {0};
        const bool ok = decode(pulses, count, false, &signal);
        TEST_ASSERT_TRUE(ok);
        assert_fields(&signal, bytes, 0x00A0145B, 0x2, 67);
    }
}

static void test_hcs361_accepts_battery_low_crc_variant(void)
{
    uint8_t bytes[9];
    make_361(bytes, 0x12345678, 0x01234567, 0x2, false);
    bytes[8] ^= 0x80u;
    TestPulse pulses[MAX_WIRE_PULSES];
    const uint16_t count = wire_361_pwm(pulses, bytes, 200, 10, false);
    HcsSignal signal;
    TEST_ASSERT_TRUE(decode(pulses, count, false, &signal));
    TEST_ASSERT_EQUAL_UINT8(1, signal.extra >> 2);
}

static void test_hcs362_decodes_pwm_and_manchester(void)
{
    uint8_t bytes[9];
    make_362(bytes, 0x875C5D67, 0x00109C11, 0x6, true, 2);
    for (uint8_t variant = 0; variant < 3u; variant++) {
        TestPulse pulses[MAX_WIRE_PULSES];
        const uint16_t count = variant == 0u ? wire_362_pwm(pulses, bytes, 200)
            : variant == 1u ? wire_362_pwm(pulses, bytes, 188)
                            : wire_362_mc(pulses, bytes, 216, false);
        HcsSignal signal = {0};
        const bool ok = decode(pulses, count, true, &signal);
        TEST_ASSERT_TRUE(ok);
        assert_fields(&signal, bytes, 0x00109C11, 0x6, 69);
        TEST_ASSERT_EQUAL_UINT8(bytes[8] >> 3, signal.extra);
    }
}

static void test_hcs_registry_adapters_and_persistence(void)
{
    uint8_t bytes[9];
    make_361(bytes, 0x12345678, 0x01234567, 0x2, false);
    TestPulse pulses[MAX_WIRE_PULSES];
    uint16_t count = wire_361_pwm(pulses, bytes, 200, 10, false);
    for (uint16_t i = 0; i < count; i++)
        subghz_decenc_ctl.pulse_times[i] = pulses[i].duration;
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_hcs361(MICROCHIP_HCS361, count));
    TEST_ASSERT_EQUAL_HEX32(0x01234567, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(MICROCHIP_HCS361, 1));

    make_362(bytes, 0x875C5D67, 0x00109C11, 0x6, false, 0);
    count = wire_362_mc(pulses, bytes, 214, false);
    for (uint16_t i = 0; i < count; i++)
        subghz_decenc_ctl.pulse_times[i] = pulses[i].duration;
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_hcs362(MICROCHIP_HCS362, count));
    TEST_ASSERT_EQUAL_HEX32(0x00109C11, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(MICROCHIP_HCS362, 1));
}

static void test_hcs_rejects_crc_noise_length_and_start_errors(void)
{
    uint8_t bytes[9];
    make_361(bytes, 0x12345678, 0x01234567, 0x2, false);
    bytes[8] ^= 0x20u;
    TestPulse pulses[MAX_WIRE_PULSES];
    uint16_t count = wire_361_pwm(pulses, bytes, 200, 10, false);
    HcsSignal signal;
    TEST_ASSERT_FALSE(decode(pulses, count, false, &signal));

    const uint32_t bad_hops[] = {0xFFFFFBFF, 0x00000007};
    for (uint8_t i = 0; i < 2u; i++) {
        make_361(bytes, bad_hops[i], 0x01234567, 0x2, false);
        count = wire_361_pwm(pulses, bytes, 200, 10, false);
        TEST_ASSERT_FALSE(decode(pulses, count, false, &signal));
    }
    make_361(bytes, 0x12345678, 0x0FFFFFFF, 0x2, false);
    count = wire_361_pwm(pulses, bytes, 200, 10, false);
    TEST_ASSERT_FALSE(decode(pulses, count, false, &signal));

    make_362(bytes, 0x875C5D67, 0x00109C11, 0x6, false, 0);
    bytes[8] ^= 0x20u;
    count = wire_362_mc(pulses, bytes, 214, false);
    TEST_ASSERT_FALSE(decode(pulses, count, true, &signal));
    make_362(bytes, 0x875C5D67, 0x00109C11, 0x6, false, 0);
    count = wire_362_mc(pulses, bytes, 214, true);
    TEST_ASSERT_FALSE(decode(pulses, count, true, &signal));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_hcs361_decodes_all_six_variants);
    RUN_TEST(test_hcs361_accepts_battery_low_crc_variant);
    RUN_TEST(test_hcs362_decodes_pwm_and_manchester);
    RUN_TEST(test_hcs_registry_adapters_and_persistence);
    RUN_TEST(test_hcs_rejects_crc_noise_length_and_start_errors);
    return UNITY_END();
}
