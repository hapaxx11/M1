/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_nfcv_listener.h"

#include <string.h>

static const uint8_t uid[NFCV_LISTENER_UID_SIZE] = {
    0x10, 0x32, 0x54, 0x76, 0x01, 0x02, 0x04, 0xE0,
};
static uint8_t blocks[16];
static uint8_t valid[1];
static uint8_t security[4];
static nfcv_listener_t session;

void setUp(void)
{
    for (uint8_t i = 0U; i < sizeof(blocks); i++) blocks[i] = i + 1U;
    valid[0] = 0x0FU;
    memset(security, 0, sizeof(security));
    memset(&session, 0, sizeof(session));
    session.uid = uid;
    session.blocks = blocks;
    session.block_count = 4U;
    session.block_size = 4U;
    session.valid_bits = valid;
    session.valid_bits_bytes = sizeof(valid);
    session.security = security;
    session.security_count = sizeof(security);
    session.system_flags = 0x0FU;
    session.dsfid = 0x12U;
    session.afi = 0x34U;
    session.ic_ref = 0x56U;
}

void tearDown(void) {}

static size_t handle(const void *request, size_t request_length,
                     uint8_t *response, size_t capacity, bool *wait)
{
    return nfcv_listener_handle_request(&session, request, request_length,
                                        response, capacity, wait);
}

void test_inventory_filters_afi_and_masked_uid(void)
{
    uint8_t request[] = {0x04U, 0x01U, 0x00U};
    uint8_t response[16];
    TEST_ASSERT_EQUAL_size_t(10U, handle(request, sizeof(request), response,
                                         sizeof(response), NULL));
    const uint8_t expected[] = {0x00U, 0x12U,
                                0x10, 0x32, 0x54, 0x76, 0x01, 0x02, 0x04, 0xE0};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, response, sizeof(expected));

    uint8_t masked[] = {0x14U, 0x01U, 0x34U, 0x04U, 0x00U};
    TEST_ASSERT_EQUAL_size_t(10U, handle(masked, sizeof(masked), response,
                                         sizeof(response), NULL));
    masked[4] = 0x01U;
    TEST_ASSERT_EQUAL_size_t(0U, handle(masked, sizeof(masked), response,
                                        sizeof(response), NULL));
    masked[2] = 0x35U;
    TEST_ASSERT_EQUAL_size_t(0U, handle(masked, sizeof(masked), response,
                                        sizeof(response), NULL));
}

void test_read_block_returns_saved_data_and_optional_security(void)
{
    uint8_t request[] = {0x00U, 0x20U, 0x02U};
    uint8_t response[6];
    TEST_ASSERT_EQUAL_size_t(5U, handle(request, sizeof(request), response,
                                        sizeof(response), NULL));
    const uint8_t expected[] = {0x00U, 0x09U, 0x0AU, 0x0BU, 0x0CU};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, response, sizeof(expected));

    request[0] = NFCV_LISTENER_REQ_OPTION;
    security[2] = 1U;
    TEST_ASSERT_EQUAL_size_t(6U, handle(request, sizeof(request), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_EQUAL_HEX8(1U, response[1]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&expected[1], &response[2], 4U);
    valid[0] &= (uint8_t)~0x04U;
    TEST_ASSERT_EQUAL_size_t(2U, handle(request, sizeof(request), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_EQUAL_HEX8(0x01U, response[0]);
    TEST_ASSERT_EQUAL_HEX8(0x0FU, response[1]);
}

void test_write_block_updates_validity_and_defers_option_response(void)
{
    uint8_t request[] = {0x40U, 0x21U, 0x03U, 0xA1U, 0xA2U, 0xA3U, 0xA4U};
    uint8_t response[2];
    bool wait = false;
    valid[0] = 0U;
    TEST_ASSERT_EQUAL_size_t(1U, handle(request, sizeof(request), response,
                                        sizeof(response), &wait));
    TEST_ASSERT_TRUE(wait);
    TEST_ASSERT_EQUAL_HEX8(0U, response[0]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&request[3], &blocks[12], 4U);
    TEST_ASSERT_EQUAL_HEX8(0x08U, valid[0]);

    security[3] = 1U;
    request[3] ^= 1U;
    TEST_ASSERT_EQUAL_size_t(2U, handle(request, sizeof(request), response,
                                        sizeof(response), &wait));
    TEST_ASSERT_EQUAL_HEX8(0xA1U, blocks[12]);
}

void test_system_info_preserves_momentum_field_order(void)
{
    uint8_t request[] = {0x00U, 0x2BU};
    uint8_t response[16];
    TEST_ASSERT_EQUAL_size_t(15U, handle(request, sizeof(request), response,
                                         sizeof(response), NULL));
    const uint8_t expected[] = {
        0x00U, 0x0FU, 0x10, 0x32, 0x54, 0x76, 0x01, 0x02, 0x04, 0xE0,
        0x12U, 0x34U, 0x03U, 0x03U, 0x56U,
    };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, response, sizeof(expected));
    TEST_ASSERT_EQUAL_size_t(0U, handle(request, sizeof(request), response, 14U, NULL));
}

void test_address_selection_quiet_and_reset_follow_session_state(void)
{
    uint8_t select[NFCV_LISTENER_UID_SIZE + 2U] = {0x20U, 0x25U};
    memcpy(&select[2], uid, NFCV_LISTENER_UID_SIZE);
    uint8_t response[2];
    TEST_ASSERT_EQUAL_size_t(1U, handle(select, sizeof(select), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_TRUE(session.selected);

    uint8_t selected_read[] = {0x10U, 0x20U, 0x00U};
    uint8_t read_response[6];
    TEST_ASSERT_EQUAL_size_t(0U, handle(selected_read, sizeof(selected_read), read_response,
                                        1U, NULL));
    TEST_ASSERT_EQUAL_size_t(5U, handle(selected_read, sizeof(selected_read), read_response,
                                        sizeof(read_response), NULL));

    uint8_t stay_quiet[NFCV_LISTENER_UID_SIZE + 2U] = {0x20U, 0x02U};
    memcpy(&stay_quiet[2], uid, NFCV_LISTENER_UID_SIZE);
    TEST_ASSERT_EQUAL_size_t(0U, handle(stay_quiet, sizeof(stay_quiet), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_TRUE(session.quiet);
    TEST_ASSERT_EQUAL_size_t(5U, handle(selected_read, sizeof(selected_read), read_response,
                                        sizeof(read_response), NULL));

    uint8_t reset[] = {0x00U, 0x26U};
    TEST_ASSERT_EQUAL_size_t(1U, handle(reset, sizeof(reset), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_FALSE(session.selected);
    TEST_ASSERT_FALSE(session.quiet);
    select[2] ^= 1U;
    TEST_ASSERT_EQUAL_size_t(0U, handle(select, sizeof(select), response,
                                        sizeof(response), NULL));
}

void test_malformed_requests_are_bounded(void)
{
    uint8_t response[6];
    TEST_ASSERT_EQUAL_size_t(0U, handle(NULL, 0U, response, sizeof(response), NULL));
    uint8_t short_request[] = {0x00U};
    TEST_ASSERT_EQUAL_size_t(0U, handle(short_request, sizeof(short_request),
                                        response, sizeof(response), NULL));
    uint8_t read[] = {0x00U, 0x20U, 0x00U, 0x01U};
    TEST_ASSERT_EQUAL_size_t(0U, handle(read, sizeof(read), response,
                                        sizeof(response), NULL));
    read[2] = 4U;
    TEST_ASSERT_EQUAL_size_t(2U, handle(read, 3U, response, sizeof(response), NULL));
    TEST_ASSERT_EQUAL_size_t(0U, nfcv_listener_handle_request(
        NULL, read, 3U, response, sizeof(response), NULL));
}

void test_read_multi_blocks_checks_all_validity_and_capacity(void)
{
    uint8_t request[] = {0x40U, 0x23U, 0x01U, 0x01U};
    uint8_t response[11];
    security[2] = 1U;
    TEST_ASSERT_EQUAL_size_t(sizeof(response), handle(request, sizeof(request), response,
                                                       sizeof(response), NULL));
    const uint8_t expected[] = {
        0x00U, 0x00U, 0x05U, 0x06U, 0x07U, 0x08U,
        0x01U, 0x09U, 0x0AU, 0x0BU, 0x0CU,
    };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, response, sizeof(expected));
    TEST_ASSERT_EQUAL_size_t(0U, handle(request, sizeof(request), response, 10U, NULL));
    valid[0] &= (uint8_t)~0x04U;
    TEST_ASSERT_EQUAL_size_t(2U, handle(request, sizeof(request), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_EQUAL_HEX8(0x01U, response[0]);
}

void test_write_multi_blocks_uses_relative_data_and_atomic_lock_check(void)
{
    uint8_t request[] = {
        0x40U, 0x24U, 0x01U, 0x01U,
        0xA1U, 0xA2U, 0xA3U, 0xA4U, 0xB1U, 0xB2U, 0xB3U, 0xB4U,
    };
    uint8_t response[2];
    bool wait = false;
    valid[0] = 0U;
    TEST_ASSERT_EQUAL_size_t(1U, handle(request, sizeof(request), response,
                                        sizeof(response), &wait));
    TEST_ASSERT_TRUE(wait);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&request[4], &blocks[4], 8U);
    TEST_ASSERT_EQUAL_HEX8(0x06U, valid[0]);

    security[2] = 1U;
    request[4] = 0xFFU;
    TEST_ASSERT_EQUAL_size_t(2U, handle(request, sizeof(request), response,
                                        sizeof(response), &wait));
    TEST_ASSERT_TRUE(wait);
    TEST_ASSERT_EQUAL_HEX8(0xA1U, blocks[4]);
    request[2] = 3U;
    TEST_ASSERT_EQUAL_size_t(2U, handle(request, sizeof(request), response,
                                        sizeof(response), NULL));
}

void test_lock_block_and_security_readback(void)
{
    uint8_t lock[] = {0x40U, 0x22U, 0x02U};
    uint8_t response[4];
    bool wait = false;
    TEST_ASSERT_EQUAL_size_t(1U, handle(lock, sizeof(lock), response,
                                        sizeof(response), &wait));
    TEST_ASSERT_TRUE(wait);
    TEST_ASSERT_EQUAL_HEX8(1U, security[2]);
    TEST_ASSERT_EQUAL_size_t(2U, handle(lock, sizeof(lock), response,
                                        sizeof(response), &wait));
    TEST_ASSERT_TRUE(wait);

    uint8_t read_security[] = {0x00U, 0x2CU, 0x01U, 0x02U};
    TEST_ASSERT_EQUAL_size_t(4U, handle(read_security, sizeof(read_security), response,
                                        sizeof(response), NULL));
    const uint8_t expected[] = {0x00U, 0x00U, 0x01U, 0x00U};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, response, sizeof(expected));
}

void test_afi_dsfid_write_and_lock_are_enforced(void)
{
    uint8_t response[2];
    bool wait = false;
    uint8_t write_afi[] = {0x40U, 0x27U, 0x78U};
    TEST_ASSERT_EQUAL_size_t(1U, handle(write_afi, sizeof(write_afi), response,
                                        sizeof(response), &wait));
    TEST_ASSERT_TRUE(wait);
    TEST_ASSERT_EQUAL_HEX8(0x78U, session.afi);
    uint8_t lock_afi[] = {0x00U, 0x28U};
    TEST_ASSERT_EQUAL_size_t(1U, handle(lock_afi, sizeof(lock_afi), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_TRUE(session.afi_locked);
    TEST_ASSERT_EQUAL_size_t(2U, handle(write_afi, sizeof(write_afi), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_EQUAL_size_t(2U, handle(lock_afi, sizeof(lock_afi), response,
                                        sizeof(response), NULL));

    uint8_t write_dsfid[] = {0x00U, 0x29U, 0x9AU};
    TEST_ASSERT_EQUAL_size_t(1U, handle(write_dsfid, sizeof(write_dsfid), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_EQUAL_HEX8(0x9AU, session.dsfid);
    uint8_t lock_dsfid[] = {0x00U, 0x2AU};
    TEST_ASSERT_EQUAL_size_t(1U, handle(lock_dsfid, sizeof(lock_dsfid), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_TRUE(session.dsfid_locked);
    TEST_ASSERT_EQUAL_size_t(2U, handle(write_dsfid, sizeof(write_dsfid), response,
                                        sizeof(response), NULL));
    TEST_ASSERT_EQUAL_size_t(2U, handle(lock_dsfid, sizeof(lock_dsfid), response,
                                        sizeof(response), NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_inventory_filters_afi_and_masked_uid);
    RUN_TEST(test_read_block_returns_saved_data_and_optional_security);
    RUN_TEST(test_write_block_updates_validity_and_defers_option_response);
    RUN_TEST(test_system_info_preserves_momentum_field_order);
    RUN_TEST(test_address_selection_quiet_and_reset_follow_session_state);
    RUN_TEST(test_malformed_requests_are_bounded);
    RUN_TEST(test_read_multi_blocks_checks_all_validity_and_capacity);
    RUN_TEST(test_write_multi_blocks_uses_relative_data_and_atomic_lock_check);
    RUN_TEST(test_lock_block_and_security_readback);
    RUN_TEST(test_afi_dsfid_write_and_lock_are_enforced);
    return UNITY_END();
}
