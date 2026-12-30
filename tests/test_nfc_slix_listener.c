/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_slix_listener.h"

#include <string.h>

static const uint8_t uid[8] = {0x01, 0x02, 0x03, 0x04, 0x08, 0x01, 0x04, 0xE0};
static uint8_t blocks[320];
static nfcv_listener_t nfcv;
static nfc_slix_listener_t slix;
static uint8_t passwords[NFC_SLIX_PASSWORD_COUNT][4];
static nfc_slix_nxp_info_t nxp;
static uint8_t signature[NFC_SLIX_SIGNATURE_SIZE];

static uint32_t test_random(void)
{
    return 0x1234U;
}

void setUp(void)
{
    memset(blocks, 0, sizeof(blocks));
    memset(&nfcv, 0, sizeof(nfcv));
    nfcv.uid = uid;
    nfcv.blocks = blocks;
    nfcv.block_count = 2U;
    nfcv.block_size = 4U;
    nfcv.custom_context = &slix;
    nfcv.custom_handler = nfc_slix_listener_handle;

    memset(&slix, 0, sizeof(slix));
    nfc_slix_passwords_init(passwords);
    memset(&nxp, 0, sizeof(nxp));
    for (uint8_t i = 0U; i < sizeof(signature); i++) signature[i] = i + 1U;
    slix.nfcv = &nfcv;
    slix.passwords = passwords;
    slix.nxp_info = &nxp;
    slix.signature = signature;
    slix.random_word = test_random;
    slix.password_features = nfc_slix_password_features(uid, sizeof(uid));
    slix.nxp_info_valid = true;
    slix.signature_valid = true;
}

void tearDown(void) {}

static size_t call(const uint8_t *request, size_t length,
                   uint8_t *response, size_t capacity)
{
    return nfcv_listener_handle_request(&nfcv, request, length, response, capacity, NULL);
}

void test_privacy_suppresses_inventory_until_unlock(void)
{
    uint8_t inventory[] = {0x04U, 0x01U, 0x00U};
    uint8_t response[10];
    nfcv.privacy = true;
    TEST_ASSERT_EQUAL_size_t(0U, call(inventory, sizeof(inventory), response,
                                      sizeof(response)));

    uint8_t random_request[] = {0x00U, 0xB2U, 0x04U};
    TEST_ASSERT_EQUAL_size_t(3U, call(random_request, sizeof(random_request),
                                      response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX16(0x1234U, slix.random);

    const uint8_t password[4] = {0x0FU, 0x0FU, 0x0FU, 0x0FU};
    uint8_t encoded[5];
    TEST_ASSERT_TRUE(nfc_slix_set_password_payload(password, slix.random, 0x04U, encoded));
    uint8_t unlock[] = {0x00U, 0xB3U, 0x04U, encoded[0], encoded[1], encoded[2],
                        encoded[3], encoded[4]};
    TEST_ASSERT_EQUAL_size_t(1U, call(unlock, sizeof(unlock), response,
                                      sizeof(response)));
    TEST_ASSERT_FALSE(nfcv.privacy);
    TEST_ASSERT_NOT_EQUAL(0U, slix.password_match & (1U << NFC_SLIX_PASSWORD_PRIVACY));
    TEST_ASSERT_EQUAL_size_t(10U, call(inventory, sizeof(inventory), response,
                                       sizeof(response)));
}

void test_password_roundtrip_and_raw_write_require_match(void)
{
    const uint8_t password[4] = {0x01U, 0x02U, 0x03U, 0x04U};
    memcpy(passwords[NFC_SLIX_PASSWORD_READ], password, 4U);
    uint8_t encoded[5];
    TEST_ASSERT_TRUE(nfc_slix_set_password_payload(password, 0x1234U, 0x01U, encoded));
    uint8_t request[] = {0x00U, 0xB3U, 0x04U, encoded[0], encoded[1], encoded[2],
                         encoded[3], encoded[4]};
    uint8_t response[2];
    slix.random = 0x1234U;
    TEST_ASSERT_EQUAL_size_t(1U, call(request, sizeof(request), response,
                                      sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x01U, slix.password_match);

    request[4] ^= 1U;
    slix.password_match = 0U;
    TEST_ASSERT_EQUAL_size_t(0U, call(request, sizeof(request), response,
                                      sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0U, slix.password_match);

    uint8_t write[] = {0x00U, 0xB4U, 0x04U, 0x01U, 0x09U, 0x08U, 0x07U, 0x06U};
    TEST_ASSERT_EQUAL_size_t(0U, call(write, sizeof(write), response,
                                      sizeof(response)));
    slix.password_match = 1U << NFC_SLIX_PASSWORD_READ;
    TEST_ASSERT_EQUAL_size_t(1U, call(write, sizeof(write), response,
                                      sizeof(response)));
    const uint8_t expected[4] = {0x09U, 0x08U, 0x07U, 0x06U};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, passwords[NFC_SLIX_PASSWORD_READ], 4U);
    TEST_ASSERT_EQUAL_HEX8(0U, slix.password_match);
}

void test_enable_privacy_uses_xor_password(void)
{
    uint8_t encoded[5];
    const uint8_t password[4] = {0x0FU, 0x0FU, 0x0FU, 0x0FU};
    TEST_ASSERT_TRUE(nfc_slix_set_password_payload(password, 0x1234U, 0x04U, encoded));
    uint8_t request[] = {0x00U, 0xBAU, 0x04U, encoded[1], encoded[2], encoded[3], encoded[4]};
    uint8_t response[1];
    slix.random = 0x1234U;
    TEST_ASSERT_EQUAL_size_t(1U, call(request, sizeof(request), response,
                                      sizeof(response)));
    TEST_ASSERT_TRUE(nfcv.privacy);
}

void test_nxp_info_and_signature_match_reference_layout(void)
{
    nxp.pointer = 0x10U;
    nxp.condition = 0x20U;
    nxp.lock_bits = NFC_SLIX_LOCK_EAS;
    uint8_t request[] = {0x00U, 0xABU, 0x04U};
    uint8_t response[33];
    TEST_ASSERT_EQUAL_size_t(8U, call(request, sizeof(request), response,
                                      sizeof(response)));
    const uint8_t expected_info[] = {0x00U, 0x10U, 0x20U, 0x02U,
                                     0x7FU, 0x35U, 0x00U, 0x00U};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_info, response, sizeof(expected_info));

    request[1] = 0xBDU;
    TEST_ASSERT_EQUAL_size_t(33U, call(request, sizeof(request), response,
                                       sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0U, response[0]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(signature, &response[1], sizeof(signature));
    slix.signature_valid = false;
    TEST_ASSERT_EQUAL_size_t(0U, call(request, sizeof(request), response,
                                      sizeof(response)));
}

void test_protect_page_requires_both_passwords_and_unlocked_ppl(void)
{
    uint8_t request[] = {0x00U, 0xB6U, 0x04U, 0x0CU, 0x22U};
    uint8_t response[2];
    TEST_ASSERT_EQUAL_size_t(0U, call(request, sizeof(request), response,
                                      sizeof(response)));
    slix.password_match = (1U << NFC_SLIX_PASSWORD_READ) |
                          (1U << NFC_SLIX_PASSWORD_WRITE);
    TEST_ASSERT_EQUAL_size_t(1U, call(request, sizeof(request), response,
                                      sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x0CU, nxp.pointer);
    TEST_ASSERT_EQUAL_HEX8(0x22U, nxp.condition);
    nxp.lock_bits = NFC_SLIX_LOCK_PPL;
    request[3] = 0x0DU;
    TEST_ASSERT_EQUAL_size_t(0U, call(request, sizeof(request), response,
                                      sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x0CU, nxp.pointer);
}

void test_custom_requests_validate_manufacturer_length_and_capacity(void)
{
    uint8_t response[3];
    uint8_t wrong_manufacturer[] = {0x00U, 0xB2U, 0x05U};
    TEST_ASSERT_EQUAL_size_t(0U, call(wrong_manufacturer, sizeof(wrong_manufacturer),
                                      response, sizeof(response)));
    uint8_t unsupported[] = {0x00U, 0xA2U, 0x04U};
    TEST_ASSERT_EQUAL_size_t(0U, call(unsupported, sizeof(unsupported), response,
                                      sizeof(response)));
    uint8_t malformed[] = {0x00U, 0xB3U, 0x04U, 0x01U};
    TEST_ASSERT_EQUAL_size_t(0U, call(malformed, sizeof(malformed), response,
                                      sizeof(response)));
    uint8_t random_request[] = {0x00U, 0xB2U, 0x04U};
    TEST_ASSERT_EQUAL_size_t(0U, call(random_request, sizeof(random_request),
                                      response, 2U));
    TEST_ASSERT_EQUAL_size_t(0U, nfc_slix_listener_handle(NULL, 0xB2U,
        random_request, sizeof(random_request), response, sizeof(response)));
}

void test_block_access_enforces_region_passwords_and_multiwrite_rejection(void)
{
    uint8_t security[2] = {0U, 0U};
    nfcv.security = security;
    nfcv.security_count = sizeof(security);
    nfcv.block_access = nfc_slix_listener_block_access;
    nxp.pointer = 1U;
    nxp.condition = 0x30U;
    uint8_t response[10];

    uint8_t read_low[] = {0x00U, 0x20U, 0x00U};
    TEST_ASSERT_EQUAL_size_t(5U, call(read_low, sizeof(read_low), response,
                                      sizeof(response)));
    uint8_t read_high[] = {0x00U, 0x20U, 0x01U};
    TEST_ASSERT_EQUAL_size_t(2U, call(read_high, sizeof(read_high), response,
                                      sizeof(response)));
    slix.password_match = 1U << NFC_SLIX_PASSWORD_READ;
    TEST_ASSERT_EQUAL_size_t(5U, call(read_high, sizeof(read_high), response,
                                      sizeof(response)));

    uint8_t write[] = {0x00U, 0x21U, 0x01U, 0xA1U, 0xA2U, 0xA3U, 0xA4U};
    TEST_ASSERT_EQUAL_size_t(2U, call(write, sizeof(write), response,
                                      sizeof(response)));
    slix.password_match |= 1U << NFC_SLIX_PASSWORD_WRITE;
    TEST_ASSERT_EQUAL_size_t(1U, call(write, sizeof(write), response,
                                      sizeof(response)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&write[3], &blocks[4], 4U);

    slix.password_match = 0U;
    uint8_t lock[] = {0x00U, 0x22U, 0x01U};
    TEST_ASSERT_EQUAL_size_t(2U, call(lock, sizeof(lock), response,
                                      sizeof(response)));
    slix.password_match = (1U << NFC_SLIX_PASSWORD_READ) |
                          (1U << NFC_SLIX_PASSWORD_WRITE);
    TEST_ASSERT_EQUAL_size_t(1U, call(lock, sizeof(lock), response,
                                      sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(1U, security[1]);

    uint8_t write_multi[] = {0x00U, 0x24U, 0x00U, 0x01U,
                             1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U};
    TEST_ASSERT_EQUAL_size_t(2U, call(write_multi, sizeof(write_multi), response,
                                      sizeof(response)));
}

void test_counter_increment_requires_protection_password_and_preserves_payload_semantics(void)
{
    uint8_t counter_security[80] = {0U};
    uint8_t counter_valid[10];
    memset(counter_valid, 0xFF, sizeof(counter_valid));
    nfcv.block_count = 80U;
    nfcv.security = counter_security;
    nfcv.security_count = sizeof(counter_security);
    nfcv.valid_bits = counter_valid;
    nfcv.valid_bits_bytes = sizeof(counter_valid);
    nfcv.block_access = nfc_slix_listener_block_access;
    const size_t offset = 79U * 4U;
    blocks[offset] = 0x34U;
    blocks[offset + 1U] = 0x12U;
    blocks[offset + 3U] = 1U;
    slix.password_match = 0U;
    uint8_t increment[] = {0x00U, 0x21U, 79U, 1U, 0U, 0U, 0U};
    uint8_t response[2];
    TEST_ASSERT_EQUAL_size_t(2U, call(increment, sizeof(increment), response,
                                      sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x34U, blocks[offset]);

    slix.password_match = 1U << NFC_SLIX_PASSWORD_READ;
    bool wait = false;
    TEST_ASSERT_EQUAL_size_t(1U, nfcv_listener_handle_request(
        &nfcv, increment, sizeof(increment), response, sizeof(response), &wait));
    TEST_ASSERT_FALSE(wait);
    TEST_ASSERT_EQUAL_HEX8(0x35U, blocks[offset]);
    TEST_ASSERT_EQUAL_HEX8(0x12U, blocks[offset + 1U]);
    TEST_ASSERT_EQUAL_HEX8(1U, blocks[offset + 3U]);

    uint8_t lock[] = {0x00U, 0x22U, 79U};
    TEST_ASSERT_EQUAL_size_t(2U, call(lock, sizeof(lock), response,
                                      sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0U, counter_security[79]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_privacy_suppresses_inventory_until_unlock);
    RUN_TEST(test_password_roundtrip_and_raw_write_require_match);
    RUN_TEST(test_enable_privacy_uses_xor_password);
    RUN_TEST(test_nxp_info_and_signature_match_reference_layout);
    RUN_TEST(test_protect_page_requires_both_passwords_and_unlocked_ppl);
    RUN_TEST(test_custom_requests_validate_manufacturer_length_and_capacity);
    RUN_TEST(test_block_access_enforces_region_passwords_and_multiwrite_rejection);
    RUN_TEST(test_counter_increment_requires_protection_password_and_preserves_payload_semantics);
    return UNITY_END();
}
