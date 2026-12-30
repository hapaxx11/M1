/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_slix.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_slix_models_match_momentum_in_both_uid_orders(void)
{
    static const struct {
        uint8_t icode_type;
        uint8_t indicator;
        const char *name;
    } cases[] = {
        {1, 2, "SLIX"},
        {1, 1, "SLIX2"},
        {2, 0, "SLIX-S"},
        {3, 0, "SLIX-L"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        uint8_t normalized[8] = {0xE0, 0x04, cases[i].icode_type, cases[i].indicator << 3};
        TEST_ASSERT_EQUAL_STRING(cases[i].name, nfc_slix_type_name(normalized, sizeof(normalized)));
        uint8_t wire[8];
        for (size_t byte = 0; byte < sizeof(wire); byte++)
            wire[byte] = normalized[sizeof(wire) - byte - 1U];
        TEST_ASSERT_EQUAL_STRING(cases[i].name, nfc_slix_type_name(wire, sizeof(wire)));
    }
}

void test_slix_rejects_other_manufacturers_types_and_layouts(void)
{
    uint8_t uid[8] = {0xE0, 0x04, 0x01, 0x10};
    TEST_ASSERT_NULL(nfc_slix_type_name(NULL, sizeof(uid)));
    TEST_ASSERT_NULL(nfc_slix_type_name(uid, sizeof(uid) - 1U));
    uid[1] = 0x02;
    TEST_ASSERT_NULL(nfc_slix_type_name(uid, sizeof(uid)));
    uid[1] = 0x04;
    uid[2] = 0x7F;
    TEST_ASSERT_NULL(nfc_slix_type_name(uid, sizeof(uid)));
    uid[2] = 0x01;
    uid[3] = 0;
    TEST_ASSERT_NULL(nfc_slix_type_name(uid, sizeof(uid)));
    memset(uid, 0, sizeof(uid));
    TEST_ASSERT_NULL(nfc_slix_type_name(uid, sizeof(uid)));
}

void test_slix_signature_support_and_bounded_response_parse(void)
{
    uint8_t slix2[8] = {0xE0, 0x04, 0x01, 0x08};
    uint8_t slix[8] = {0xE0, 0x04, 0x01, 0x10};
    TEST_ASSERT_TRUE(nfc_slix2_present(slix2, sizeof(slix2)));
    TEST_ASSERT_FALSE(nfc_slix2_present(slix, sizeof(slix)));
    TEST_ASSERT_FALSE(nfc_slix2_present(NULL, 8));
    TEST_ASSERT_TRUE(nfc_slix_privacy_supported(slix2, sizeof(slix2)));
    TEST_ASSERT_FALSE(nfc_slix_privacy_supported(slix, sizeof(slix)));
    uint8_t slix_l[8] = {0xE0, 0x04, 0x03};
    TEST_ASSERT_TRUE(nfc_slix_privacy_supported(slix_l, sizeof(slix_l)));
    TEST_ASSERT_FALSE(nfc_slix_privacy_supported(NULL, 8));

    uint8_t response[NFC_SLIX_SIGNATURE_SIZE + 1U] = {0};
    uint8_t signature[NFC_SLIX_SIGNATURE_SIZE];
    for (size_t i = 0; i < NFC_SLIX_SIGNATURE_SIZE; i++) response[i + 1U] = (uint8_t)i;
    TEST_ASSERT_TRUE(nfc_slix_signature_parse(response, sizeof(response), signature));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(response + 1, signature, sizeof(signature));
    response[0] = 1;
    TEST_ASSERT_FALSE(nfc_slix_signature_parse(response, sizeof(response), signature));
    response[0] = 0;
    TEST_ASSERT_FALSE(nfc_slix_signature_parse(response, sizeof(response) - 1U, signature));
    TEST_ASSERT_FALSE(nfc_slix_signature_parse(NULL, sizeof(response), signature));
    TEST_ASSERT_FALSE(nfc_slix_signature_parse(response, sizeof(response), NULL));
}

void test_slix_nxp_info_and_saved_booleans_are_bounded(void)
{
    uint8_t response[8] = {0, 0x12, 0x34, NFC_SLIX_LOCK_EAS | NFC_SLIX_LOCK_PPL, 1, 2, 3, 4};
    nfc_slix_nxp_info_t info;
    TEST_ASSERT_TRUE(nfc_slix_nxp_info_parse(response, sizeof(response), &info));
    TEST_ASSERT_EQUAL_HEX8(0x12, info.pointer);
    TEST_ASSERT_EQUAL_HEX8(0x34, info.condition);
    TEST_ASSERT_EQUAL_HEX8(NFC_SLIX_LOCK_EAS | NFC_SLIX_LOCK_PPL, info.lock_bits);
    response[0] = 1;
    TEST_ASSERT_FALSE(nfc_slix_nxp_info_parse(response, sizeof(response), &info));
    response[0] = 0;
    TEST_ASSERT_FALSE(nfc_slix_nxp_info_parse(response, sizeof(response) - 1U, &info));
    TEST_ASSERT_FALSE(nfc_slix_nxp_info_parse(NULL, sizeof(response), &info));
    TEST_ASSERT_FALSE(nfc_slix_nxp_info_parse(response, sizeof(response), NULL));

    bool value = false;
    TEST_ASSERT_TRUE(nfc_slix_bool_parse("true", &value));
    TEST_ASSERT_TRUE(value);
    TEST_ASSERT_TRUE(nfc_slix_bool_parse("false", &value));
    TEST_ASSERT_FALSE(value);
    TEST_ASSERT_FALSE(nfc_slix_bool_parse("yes", &value));
    TEST_ASSERT_FALSE(nfc_slix_bool_parse(NULL, &value));
    TEST_ASSERT_FALSE(nfc_slix_bool_parse("true", NULL));
}

void test_slix_privacy_unlock_uses_randomized_set_password(void)
{
    uint8_t response[3] = {0, 0x34, 0x12};
    uint16_t random_number = 0;
    TEST_ASSERT_TRUE(nfc_slix_random_number_parse(response, sizeof(response), &random_number));
    TEST_ASSERT_EQUAL_HEX16(0x1234, random_number);
    const uint8_t password[4] = {0x0F, 0x0F, 0x0F, 0x0F};
    uint8_t payload[5];
    TEST_ASSERT_TRUE(nfc_slix_set_password_payload(password, random_number, 0x04, payload));
    const uint8_t expected[5] = {0x04, 0x3B, 0x1D, 0x3B, 0x1D};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, payload, sizeof(payload));
    TEST_ASSERT_FALSE(nfc_slix_set_password_payload(NULL, random_number, 0x04, payload));
    TEST_ASSERT_FALSE(nfc_slix_set_password_payload(password, random_number, 0x04, NULL));
    TEST_ASSERT_FALSE(nfc_slix_set_password_payload(password, random_number, 0, payload));
    TEST_ASSERT_FALSE(nfc_slix_set_password_payload(password, random_number, 0x20, payload));
    nfc_slix_nxp_info_t info = {.pointer = 10, .condition = 0x22};
    TEST_ASSERT_TRUE(nfc_slix_write_protected(&info, 9));
    TEST_ASSERT_TRUE(nfc_slix_write_protected(&info, 10));
    TEST_ASSERT_FALSE(nfc_slix_write_protected(&info, 79));
    TEST_ASSERT_FALSE(nfc_slix_write_protected(NULL, 0));
    info.condition = 0;
    TEST_ASSERT_FALSE(nfc_slix_write_protected(&info, 0));
    response[0] = 1;
    TEST_ASSERT_FALSE(nfc_slix_random_number_parse(response, sizeof(response), &random_number));
    response[0] = 0;
    TEST_ASSERT_FALSE(nfc_slix_random_number_parse(response, sizeof(response) - 1U,
                                                    &random_number));
    TEST_ASSERT_FALSE(nfc_slix_random_number_parse(NULL, 3, &random_number));
    TEST_ASSERT_FALSE(nfc_slix_random_number_parse(response, 3, NULL));
}

void test_slix_password_features_and_defaults_match_momentum(void)
{
    uint8_t slix[8] = {0xE0, 0x04, 0x01, 0x10};
    uint8_t slix2[8] = {0xE0, 0x04, 0x01, 0x08};
    uint8_t slix_s[8] = {0xE0, 0x04, 0x02};
    uint8_t slix_l[8] = {0xE0, 0x04, 0x03};
    TEST_ASSERT_EQUAL_HEX8(0x10, nfc_slix_password_features(slix, sizeof(slix)));
    TEST_ASSERT_EQUAL_HEX8(0x1F, nfc_slix_password_features(slix2, sizeof(slix2)));
    TEST_ASSERT_EQUAL_HEX8(0x1F, nfc_slix_password_features(slix_s, sizeof(slix_s)));
    TEST_ASSERT_EQUAL_HEX8(0x1C, nfc_slix_password_features(slix_l, sizeof(slix_l)));
    TEST_ASSERT_EQUAL_HEX8(0, nfc_slix_password_features(NULL, 8));

    uint8_t passwords[NFC_SLIX_PASSWORD_COUNT][4];
    nfc_slix_passwords_init(passwords);
    for (uint8_t type = 0; type < NFC_SLIX_PASSWORD_COUNT; type++) {
        for (uint8_t byte = 0; byte < 4; byte++) {
            uint8_t expected = (type == NFC_SLIX_PASSWORD_PRIVACY ||
                                type == NFC_SLIX_PASSWORD_DESTROY) ? 0x0F : 0;
            TEST_ASSERT_EQUAL_HEX8(expected, passwords[type][byte]);
        }
    }
    nfc_slix_passwords_init(NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_slix_models_match_momentum_in_both_uid_orders);
    RUN_TEST(test_slix_rejects_other_manufacturers_types_and_layouts);
    RUN_TEST(test_slix_signature_support_and_bounded_response_parse);
    RUN_TEST(test_slix_nxp_info_and_saved_booleans_are_bounded);
    RUN_TEST(test_slix_privacy_unlock_uses_randomized_set_password);
    RUN_TEST(test_slix_password_features_and_defaults_match_momentum);
    return UNITY_END();
}
