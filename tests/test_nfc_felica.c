/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_felica.h"
#include <string.h>

static const uint8_t idm[FELICA_IDM_SIZE] = {1, 2, 3, 4, 5, 6, 7, 8};

void setUp(void) {}
void tearDown(void) {}

void test_felica_read_command_has_standard_little_endian_fields(void)
{
    uint8_t command[FELICA_READ_COMMAND_SIZE];
    TEST_ASSERT_EQUAL_size_t(FELICA_READ_COMMAND_SIZE,
        felica_build_read_without_encryption(command, sizeof(command), idm, 0x000B, 0x12));
    const uint8_t expected[FELICA_READ_COMMAND_SIZE] = {
        0x06, 1, 2, 3, 4, 5, 6, 7, 8, 1, 0x0B, 0x00, 1, 0x80, 0x12,
    };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, command, sizeof(expected));
}

void test_felica_id_block_uses_momentum_storage_index(void)
{
    uint8_t command[FELICA_READ_COMMAND_SIZE];
    TEST_ASSERT_EQUAL_UINT8(130U, FELICA_ID_BLOCK_INDEX);
    TEST_ASSERT_EQUAL_size_t(sizeof(command),
        felica_build_read_without_encryption(command, sizeof(command), idm, 0x000B,
                                             FELICA_ID_BLOCK_INDEX));
    TEST_ASSERT_EQUAL_HEX8(0x80, command[13]);
    TEST_ASSERT_EQUAL_HEX8(0x82, command[14]);
}

void test_felica_read_response_validates_status_and_copies_block(void)
{
    uint8_t response[FELICA_READ_RESPONSE_SIZE] = {0};
    response[0] = FELICA_READ_RESPONSE_SIZE;
    response[1] = 0x07;
    memcpy(&response[2], idm, FELICA_IDM_SIZE);
    response[12] = 1;
    for (uint8_t i = 0; i < FELICA_BLOCK_SIZE; i++) response[13 + i] = i + 1;
    uint8_t block[FELICA_BLOCK_SIZE];
    TEST_ASSERT_TRUE(felica_parse_read_without_encryption(response, sizeof(response), idm, block));
    for (uint8_t i = 0; i < FELICA_BLOCK_SIZE; i++) TEST_ASSERT_EQUAL_UINT8(i + 1, block[i]);
    response[10] = 1;
    TEST_ASSERT_FALSE(felica_parse_read_without_encryption(response, sizeof(response), idm, block));
    response[10] = 0;
    response[2] ^= 1;
    TEST_ASSERT_FALSE(felica_parse_read_without_encryption(response, sizeof(response), idm, block));
}

void test_felica_system_request_and_response_match_standard_layout(void)
{
    uint8_t request[FELICA_SYSTEM_REQUEST_SIZE];
    TEST_ASSERT_EQUAL_size_t(sizeof(request),
        felica_build_system_code_request(request, sizeof(request), idm));
    TEST_ASSERT_EQUAL_HEX8(10, request[0]);
    TEST_ASSERT_EQUAL_HEX8(0x0C, request[1]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(idm, &request[2], sizeof(idm));

    uint8_t response[16] = {0};
    response[0] = sizeof(response);
    response[1] = 0x0D;
    memcpy(&response[2], idm, sizeof(idm));
    response[10] = 2;
    response[11] = 0x12;
    response[12] = 0x34;
    response[13] = 0xAB;
    response[14] = 0xCD;
    uint16_t codes[2];
    size_t count = 0;
    TEST_ASSERT_TRUE(felica_parse_system_code_response(response, sizeof(response), idm,
                                                       codes, 2, &count));
    TEST_ASSERT_EQUAL_size_t(2, count);
    TEST_ASSERT_EQUAL_HEX16(0x1234, codes[0]);
    TEST_ASSERT_EQUAL_HEX16(0xABCD, codes[1]);
}

void test_felica_system_response_rejects_bad_identity_count_and_truncation(void)
{
    uint8_t response[14] = {0};
    response[0] = sizeof(response);
    response[1] = 0x0D;
    memcpy(&response[2], idm, sizeof(idm));
    response[10] = 1;
    uint16_t codes[1];
    size_t count = 0;
    TEST_ASSERT_FALSE(felica_parse_system_code_response(response, 12, idm, codes, 1, &count));
    response[2] ^= 1;
    TEST_ASSERT_FALSE(felica_parse_system_code_response(response, sizeof(response), idm,
                                                        codes, 1, &count));
    response[2] ^= 1;
    TEST_ASSERT_FALSE(felica_parse_system_code_response(response, sizeof(response), idm,
                                                        NULL, 0, &count));
}

void test_felica_list_service_layout_and_end_marker(void)
{
    uint8_t request[FELICA_LIST_REQUEST_SIZE];
    TEST_ASSERT_EQUAL_size_t(sizeof(request),
        felica_build_list_service_request(request, sizeof(request), idm, 0x1234));
    TEST_ASSERT_EQUAL_HEX8(12, request[0]);
    TEST_ASSERT_EQUAL_HEX8(0x0A, request[1]);
    TEST_ASSERT_EQUAL_HEX8(0x34, request[10]);
    TEST_ASSERT_EQUAL_HEX8(0x12, request[11]);

    uint8_t response[FELICA_LIST_AREA_RESPONSE_SIZE] = {0};
    response[0] = FELICA_LIST_SERVICE_RESPONSE_SIZE;
    response[1] = 0x0B;
    memcpy(&response[2], idm, sizeof(idm));
    response[10] = 0xFF;
    response[11] = 0xFF;
    felica_service_node_t node;
    TEST_ASSERT_TRUE(felica_parse_list_service_response(response,
                        FELICA_LIST_SERVICE_RESPONSE_SIZE, idm, &node));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, node.code);
    TEST_ASSERT_FALSE(node.is_area);

    response[0] = FELICA_LIST_AREA_RESPONSE_SIZE;
    response[10] = 0x00;
    response[11] = 0x08;
    response[12] = 0xBF;
    response[13] = 0x0F;
    TEST_ASSERT_TRUE(felica_parse_list_service_response(response, sizeof(response), idm, &node));
    TEST_ASSERT_TRUE(node.is_area);
    TEST_ASSERT_EQUAL_HEX16(0x0800, node.code);
    TEST_ASSERT_EQUAL_HEX16(0x0FBF, node.end);
    TEST_ASSERT_FALSE(felica_parse_list_service_response(response, 13, idm, &node));
}

void test_felica_listener_reads_two_saved_blocks(void)
{
    uint8_t blocks[32];
    for (uint8_t i = 0; i < sizeof(blocks); i++) blocks[i] = i + 1U;
    felica_listener_memory_t memory = {
        .blocks = blocks, .block_count = 2, .valid_bits = NULL, .valid_bits_bytes = 0,
    };
    uint8_t request[] = {
        0x06, 1, 2, 3, 4, 5, 6, 7, 8, 1, 0x0B, 0x00, 2,
        0x80, 0x00, 0x80, 0x01,
    };
    uint8_t response[44];
    TEST_ASSERT_EQUAL_size_t(sizeof(response),
        felica_listener_handle_request(request, sizeof(request), idm, &memory,
                                       response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x07, response[0]);
    TEST_ASSERT_EQUAL_HEX8(0, response[9]);
    TEST_ASSERT_EQUAL_HEX8(0, response[10]);
    TEST_ASSERT_EQUAL_HEX8(2, response[11]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(blocks, &response[12], sizeof(blocks));
}

void test_felica_listener_writes_blocks_and_marks_them_valid(void)
{
    uint8_t blocks[32] = {0};
    uint8_t valid[] = {0};
    felica_listener_memory_t memory = {
        .blocks = blocks, .block_count = 2, .valid_bits = valid, .valid_bits_bytes = 1,
    };
    uint8_t request[49] = {
        0x08, 1, 2, 3, 4, 5, 6, 7, 8, 1, 0x09, 0x00, 2,
        0x80, 0x00, 0x80, 0x01,
    };
    for (uint8_t i = 0; i < 32; i++) request[17 + i] = 0xA0U + i;
    uint8_t response[11];
    TEST_ASSERT_EQUAL_size_t(sizeof(response),
        felica_listener_handle_request(request, sizeof(request), idm, &memory,
                                       response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0x09, response[0]);
    TEST_ASSERT_EQUAL_HEX8(0, response[9]);
    TEST_ASSERT_EQUAL_HEX8(0, response[10]);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(&request[17], blocks, 32);
    TEST_ASSERT_EQUAL_HEX8(0x03, valid[0]);
}

void test_felica_listener_rejects_bad_requests_without_overwriting(void)
{
    uint8_t blocks[16];
    memset(blocks, 0x5A, sizeof(blocks));
    felica_listener_memory_t memory = {
        .blocks = blocks, .block_count = 1, .valid_bits = NULL, .valid_bits_bytes = 0,
    };
    uint8_t request[] = {
        0x06, 1, 2, 3, 4, 5, 6, 7, 8, 1, 0x0B, 0x00, 1, 0x80, 0x02,
    };
    uint8_t response[28];
    TEST_ASSERT_EQUAL_size_t(12,
        felica_listener_handle_request(request, sizeof(request), idm, &memory,
                                       response, sizeof(response)));
    TEST_ASSERT_EQUAL_HEX8(0xFF, response[9]);
    TEST_ASSERT_EQUAL_HEX8(0, response[11]);
    for (uint8_t i = 0; i < sizeof(blocks); i++) TEST_ASSERT_EQUAL_HEX8(0x5A, blocks[i]);

    request[1] ^= 1U;
    TEST_ASSERT_EQUAL_size_t(0, felica_listener_handle_request(request, sizeof(request),
                                                               idm, &memory,
                                                               response, sizeof(response)));
    request[1] ^= 1U;
    TEST_ASSERT_EQUAL_size_t(12, felica_listener_handle_request(request, sizeof(request) - 1U,
                                                                idm, &memory,
                                                                response, sizeof(response)));
    request[0] = 0x02;
    TEST_ASSERT_EQUAL_size_t(0, felica_listener_handle_request(request, sizeof(request),
                                                               idm, &memory,
                                                               response, sizeof(response)));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_felica_read_command_has_standard_little_endian_fields);
    RUN_TEST(test_felica_id_block_uses_momentum_storage_index);
    RUN_TEST(test_felica_read_response_validates_status_and_copies_block);
    RUN_TEST(test_felica_system_request_and_response_match_standard_layout);
    RUN_TEST(test_felica_system_response_rejects_bad_identity_count_and_truncation);
    RUN_TEST(test_felica_list_service_layout_and_end_marker);
    RUN_TEST(test_felica_listener_reads_two_saved_blocks);
    RUN_TEST(test_felica_listener_writes_blocks_and_marks_them_valid);
    RUN_TEST(test_felica_listener_rejects_bad_requests_without_overwriting);
    return UNITY_END();
}
