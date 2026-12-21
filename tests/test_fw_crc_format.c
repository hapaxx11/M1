#include "unity.h"
#include "m1_fw_crc_format.h"

void setUp(void) {}
void tearDown(void) {}

void test_c3_release_header_uses_legacy_crc_extension(void)
{
    const uint32_t header[4] = {
        FW_CRC_HEADER_MAGIC,
        0x000FFC00,
        0x0EE82C49,
        0x43334D44,
    };
    fw_crc_plan_t plan;

    fw_crc_plan_from_header(&plan, header);

    TEST_ASSERT_EQUAL(FW_CRC_FORMAT_C3, plan.format);
    TEST_ASSERT_EQUAL_HEX32(0x000FFC00, plan.image_size);
    TEST_ASSERT_EQUAL_HEX32(0x0EE82C49, plan.stored_crc);
    TEST_ASSERT_EQUAL_HEX32(0x000FFC1C, plan.stored_crc_offset);
}

void test_hapax_header_takes_priority_over_stock_slot(void)
{
    const uint32_t header[4] = {
        FW_CRC_HEADER_MAGIC,
        FW_CRC_HEADER_MAGIC,
        0x000FFC00,
        0x12345678,
    };
    fw_crc_plan_t plan;

    fw_crc_plan_from_header(&plan, header);

    TEST_ASSERT_EQUAL(FW_CRC_FORMAT_HAPAX, plan.format);
    TEST_ASSERT_EQUAL_HEX32(0x000FFC00, plan.image_size);
    TEST_ASSERT_EQUAL_HEX32(0x12345678, plan.stored_crc);
    TEST_ASSERT_EQUAL_HEX32(0x000FFC20, plan.stored_crc_offset);
}

void test_stock_header_retains_legacy_crc_region(void)
{
    const uint32_t header[4] = {0x89ABCDEF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF};
    fw_crc_plan_t plan;

    fw_crc_plan_from_header(&plan, header);

    TEST_ASSERT_EQUAL(FW_CRC_FORMAT_STOCK, plan.format);
    TEST_ASSERT_EQUAL_HEX32(0x000FFC14, plan.image_size);
    TEST_ASSERT_EQUAL_HEX32(0x89ABCDEF, plan.stored_crc);
    TEST_ASSERT_EQUAL_HEX32(0x000FFC14, plan.stored_crc_offset);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_c3_release_header_uses_legacy_crc_extension);
    RUN_TEST(test_hapax_header_takes_priority_over_stock_slot);
    RUN_TEST(test_stock_header_retains_legacy_crc_region);
    return UNITY_END();
}
