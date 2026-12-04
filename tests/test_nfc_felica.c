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
        16, 0x06, 1, 2, 3, 4, 5, 6, 7, 8, 1, 0x0B, 0x00, 1, 1, 0x12,
    };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, command, sizeof(expected));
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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_felica_read_command_has_standard_little_endian_fields);
    RUN_TEST(test_felica_read_response_validates_status_and_copies_block);
    return UNITY_END();
}
