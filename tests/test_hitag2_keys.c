/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "subghz_hitag2_keys.h"
#include "subghz_hitag2_hell.h"

void setUp(void) {}
void tearDown(void) {}

static void test_key_file_parse_and_format(void)
{
    uint32_t uid;
    SubGhzHitag2KeyRecord record;
    TEST_ASSERT_TRUE(subghz_hitag2_key_parse_line(
        "13E9EC28 E99BDE9C2813 262145 0102A0FF", &uid, &record));
    TEST_ASSERT_EQUAL_HEX32(0x13E9EC28, uid);
    TEST_ASSERT_TRUE(record.has_key);
    TEST_ASSERT_EQUAL_UINT32(1, record.epoch);
    TEST_ASSERT_TRUE(record.has_seed);
    TEST_ASSERT_EQUAL_HEX32(0x0102A0FF, record.seed);
    TEST_ASSERT_EQUAL_HEX8(0xE9, record.key[0]);
    TEST_ASSERT_EQUAL_HEX8(0x13, record.key[5]);

    char line[64];
    subghz_hitag2_key_format_line(line, sizeof(line), uid, &record);
    TEST_ASSERT_EQUAL_STRING("13E9EC28 E99BDE9C2813 1 0102A0FF", line);
    TEST_ASSERT_FALSE(subghz_hitag2_key_parse_line(
        "13E9EC28 E99BDE9C2813 3", &uid, &record));
    TEST_ASSERT_FALSE(subghz_hitag2_key_parse_line(
        "00000000 E99BDE9C2813 3 -", &uid, &record));
    TEST_ASSERT_FALSE(subghz_hitag2_key_parse_line(
        "13E9EC28 E99BDE9C2813 x -", &uid, &record));
    TEST_ASSERT_FALSE(subghz_hitag2_key_parse_line(
        "13E9EC28 E99BDE9C2813 3 - extra", &uid, &record));
}

static void test_verified_fiat_and_renault_key_orders(void)
{
    const uint8_t standard[6] = {0xE9, 0x9B, 0xDE, 0x9C, 0x28, 0x13};
    const uint32_t uid = 0x12345678, counter = 0x13D;
    const uint8_t button = 8;
    const uint32_t hop = subghz_hitag2_hell_authenticator(
        subghz_hitag2_key_from_bytes(standard), uid, counter, button);
    SubGhzHitag2KeyRecord record = {.has_key = true, .epoch = 0};
    subghz_hitag2_key_rotate(standard, record.key);

    uint8_t key[6];
    uint32_t epoch;
    TEST_ASSERT_TRUE(subghz_hitag2_key_verify(
        &record, HITAG2_KEY_ORDER_FIAT_BCM, uid, counter & 0x3FF,
        button, hop, 1, key, &epoch));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(record.key, key, 6);
    TEST_ASSERT_EQUAL_UINT32(0, epoch);

    TEST_ASSERT_TRUE(subghz_hitag2_key_verify(
        &record, HITAG2_KEY_ORDER_STANDARD, uid, counter & 0x3FF,
        button, hop, 1, key, &epoch));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(standard, key, 6);
    TEST_ASSERT_FALSE(subghz_hitag2_key_verify(
        &record, HITAG2_KEY_ORDER_STANDARD, uid, counter & 0x3FF,
        button, hop ^ 1, 1, key, &epoch));
}

static void test_epoch_search_and_protocol_mapping(void)
{
    const uint8_t standard[6] = {0x4D, 0x34, 0x3F, 0xD4, 0xE7, 0xB6};
    const uint32_t uid = 0x12345678, counter = 0x13D, epoch = 3;
    const uint32_t hop = subghz_hitag2_hell_authenticator(
        subghz_hitag2_key_from_bytes(standard), uid,
        (epoch << 10) | counter, 4);
    SubGhzHitag2KeyRecord record = {.has_key = true, .epoch = 0};
    memcpy(record.key, standard, 6);
    uint8_t key[6];
    uint32_t found_epoch;
    TEST_ASSERT_TRUE(subghz_hitag2_key_verify(
        &record, HITAG2_KEY_ORDER_STANDARD, uid, counter, 4, hop,
        8, key, &found_epoch));
    TEST_ASSERT_EQUAL_UINT32(epoch, found_epoch);
    TEST_ASSERT_EQUAL(HITAG2_KEY_ORDER_FIAT_BCM,
                      subghz_hitag2_key_protocol_order("Fiat V2"));
    TEST_ASSERT_EQUAL(HITAG2_KEY_ORDER_STANDARD,
                      subghz_hitag2_key_protocol_order("Renault V1"));
    TEST_ASSERT_EQUAL(HITAG2_KEY_ORDER_STANDARD,
                      subghz_hitag2_key_protocol_order("Hitag2"));
    TEST_ASSERT_EQUAL(HITAG2_KEY_ORDER_UNKNOWN,
                      subghz_hitag2_key_protocol_order("PSA"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_key_file_parse_and_format);
    RUN_TEST(test_verified_fiat_and_renault_key_orders);
    RUN_TEST(test_epoch_search_and_protocol_mapping);
    return UNITY_END();
}
