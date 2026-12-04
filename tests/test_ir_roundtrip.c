/* See COPYING.txt for license details. */

#include "unity.h"
#include "../Infrared/irmp.h"
#include "../Infrared/irsnd.h"
#include "../Infrared/ir_ota_format.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static void feed_current_frame(uint32_t trailing_space)
{
    const uint16_t *frame = m1_get_ir_ota_buffer_ptr();
    const uint8_t length = m1_get_ir_ota_frame_len();
    TEST_ASSERT_NOT_NULL(frame);
    TEST_ASSERT_GREATER_THAN_UINT8(0, length);

    uint8_t first = 0;
    uint8_t last = length;
    while (first < last && (!(frame[first] & IR_OTA_PULSE_BIT_MASK) ||
                            (frame[first] & IR_OTA_SPACE_BIT_MASK) <= 1U))
        first++;
    while (last > first && (!(frame[last - 1] & IR_OTA_PULSE_BIT_MASK) ||
                            (frame[last - 1] & IR_OTA_SPACE_BIT_MASK) <= 1U))
        last--;

    uint32_t pending = 0;
    uint8_t pending_high = 0;
    for (uint8_t i = first; i < last; i++) {
        uint16_t duration = frame[i] & IR_OTA_SPACE_BIT_MASK;
        if (duration <= 1U)
            continue;
        uint8_t high = (frame[i] & IR_OTA_PULSE_BIT_MASK) ? 1 : 0;
        if (pending && high != pending_high) {
            irmp_data_sampler(pending, pending_high);
            pending = 0;
        }
        pending += duration;
        pending_high = high;
    }
    if (pending)
        irmp_data_sampler(pending, pending_high);
    irmp_data_sampler(trailing_space, 1);
}

static void decode_generated(IRMP_DATA input, IRMP_DATA *output)
{
    TIM_HandleTypeDef timer = {0};
    TIM_TypeDef peripheral = {0};
    timer.Instance = &peripheral;
    irsnd_init(&timer, 0);
    TEST_ASSERT_TRUE(irsnd_generate_tx_data(input));
    TEST_ASSERT_TRUE(m1_make_ir_ota_multiframes());
    TEST_ASSERT_TRUE(m1_check_ir_ota_frame_status());

    irmp_init();
    feed_current_frame(input.protocol == IRMP_DENON_PROTOCOL ? 65000 : 20000);
    m1_ir_ota_frame_post_process(input.protocol);
    if (input.protocol == IRMP_DENON_PROTOCOL) {
        TEST_ASSERT_GREATER_THAN_UINT8(1, m1_make_ir_ota_multiframes());
        TEST_ASSERT_TRUE(m1_make_ir_ota_multiframes());
        TEST_ASSERT_TRUE(m1_check_ir_ota_frame_status());
        feed_current_frame(20000);
        m1_ir_ota_frame_post_process(input.protocol);
    }
    memset(output, 0, sizeof(*output));
    TEST_ASSERT_TRUE(irmp_get_data(output));
}

static void check_with_flags(uint8_t protocol, uint16_t address, uint16_t command, uint8_t flags)
{
    IRMP_DATA input = {.protocol = protocol, .address = address, .command = command, .flags = flags};
    IRMP_DATA output;
    decode_generated(input, &output);
    TEST_ASSERT_EQUAL_UINT8(protocol, output.protocol);
    TEST_ASSERT_EQUAL_HEX16(address, output.address);
    TEST_ASSERT_EQUAL_HEX16(command, output.command);
    TEST_ASSERT_EQUAL_UINT8(flags & IRMP_FLAG_SIRC_VARIANT_MASK,
                            output.flags & IRMP_FLAG_SIRC_VARIANT_MASK);
}

static void check(uint8_t protocol, uint16_t address, uint16_t command)
{
    check_with_flags(protocol, address, command, 0);
}

void test_nec_roundtrip(void) { check(IRMP_NEC_PROTOCOL, 0x04, 0x08); }
void test_apple_roundtrip(void) { check(IRMP_APPLE_PROTOCOL, 0x12, 0x34); }
void test_onkyo_roundtrip(void) { check(IRMP_ONKYO_PROTOCOL, 0x1234, 0x5678); }
void test_rca_roundtrip(void) { check(IRMP_RCA_PROTOCOL, 0x0F, 0x00); }
void test_pioneer_roundtrip(void) { check(IRMP_PIONEER_PROTOCOL, 0xA5, 0x5A); }
void test_sircs_roundtrip(void) { check(IRMP_SIRCS_PROTOCOL, 0x01, 0x15); }
void test_sircs15_roundtrip(void) { check_with_flags(IRMP_SIRCS_PROTOCOL, 0xA5, 0x16, IRMP_FLAG_SIRC15); }
void test_sircs20_roundtrip(void) { check_with_flags(IRMP_SIRCS_PROTOCOL, 0x1234, 0x17, IRMP_FLAG_SIRC20); }
void test_samsung_roundtrip(void) { check(IRMP_SAMSUNG_PROTOCOL, 0x1234, 0x0578); }
void test_samsung32_roundtrip(void) { check(IRMP_SAMSUNG32_PROTOCOL, 0x1234, 0x5678); }
void test_samsung48_roundtrip(void) { check(IRMP_SAMSUNG48_PROTOCOL, 0x5678, 0x1234); }
void test_matsushita_roundtrip(void) { check(IRMP_MATSUSHITA_PROTOCOL, 0x123, 0x45); }
void test_kaseikyo_roundtrip(void) { check(IRMP_KASEIKYO_PROTOCOL, 0x1234, 0xABC); }
void test_jvc_roundtrip(void) { check(IRMP_JVC_PROTOCOL, 0x02, 0x34); }
void test_nec42_roundtrip(void) { check(IRMP_NEC42_PROTOCOL, 0x1234, 0x56); }
void test_denon_roundtrip(void) { check(IRMP_DENON_PROTOCOL, 0x12, 0x34); }
void test_rc5_roundtrip(void) { check(IRMP_RC5_PROTOCOL, 0x1F, 0x3F); }
void test_rc6_roundtrip(void) { check(IRMP_RC6_PROTOCOL, 0x12, 0x34); }
void test_rc6a_roundtrip(void) { check(IRMP_RC6A_PROTOCOL, 0x12, 0x34); }
void test_bose_roundtrip(void) { check(IRMP_BOSE_PROTOCOL, 0x00, 0x34); }
void test_lgair_roundtrip(void) { check(IRMP_LGAIR_PROTOCOL, 0x12, 0x3456); }

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_nec_roundtrip);
    RUN_TEST(test_apple_roundtrip);
    RUN_TEST(test_onkyo_roundtrip);
    RUN_TEST(test_rca_roundtrip);
    RUN_TEST(test_pioneer_roundtrip);
    RUN_TEST(test_sircs_roundtrip);
    RUN_TEST(test_sircs15_roundtrip);
    RUN_TEST(test_sircs20_roundtrip);
    RUN_TEST(test_samsung_roundtrip);
    RUN_TEST(test_samsung32_roundtrip);
    RUN_TEST(test_samsung48_roundtrip);
    RUN_TEST(test_matsushita_roundtrip);
    RUN_TEST(test_kaseikyo_roundtrip);
    RUN_TEST(test_jvc_roundtrip);
    RUN_TEST(test_nec42_roundtrip);
    RUN_TEST(test_denon_roundtrip);
    RUN_TEST(test_rc5_roundtrip);
    RUN_TEST(test_rc6_roundtrip);
    RUN_TEST(test_rc6a_roundtrip);
    RUN_TEST(test_bose_roundtrip);
    RUN_TEST(test_lgair_roundtrip);
    return UNITY_END();
}
