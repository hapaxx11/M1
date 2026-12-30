/* See COPYING.txt for license details. */

#include "unity.h"
#include "lfrfid_raw_emulate.h"
#include "lfrfid_hal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_PATH "/tmp/m1-raw-emulate-test.rfid"

EncodedTx_Data_t lfrfid_encoded_data;
void *lfrfid_q_hdl;
unsigned int test_raw_refill_notifications;

static Encoded_Data_t s_banks[LFRFID_RAW_BANK_PULSES * 2U];

void setUp(void)
{
    remove(TEST_PATH);
    memset(s_banks, 0, sizeof(s_banks));
    lfrfid_encoded_data.data = s_banks;
    lfrfid_encoded_data.length = 0;
    lfrfid_encoded_data.index = 0;
    test_raw_refill_notifications = 0;
}

void tearDown(void)
{
    lfrfid_raw_emulate_stop();
    remove(TEST_PATH);
}

static void write_u32(FILE *file, uint32_t value)
{
    uint8_t data[] = { value, value >> 8, value >> 16, value >> 24 };
    TEST_ASSERT_EQUAL_size_t(sizeof(data), fwrite(data, 1, sizeof(data), file));
}

static void write_test_file(void)
{
    FILE *file = fopen(TEST_PATH, "wb");
    TEST_ASSERT_NOT_NULL(file);
    lfrfid_raw_header_t header = {
        .frequency = 125000.0f,
        .duty_cycle = 0.5f,
        .max_buffer_size = 4096,
    };
    uint8_t encoded[LFRFID_RAW_FILE_HEADER_SIZE];
    TEST_ASSERT_EQUAL_size_t(sizeof(encoded), lfrfid_raw_header_encode(&header, encoded));
    TEST_ASSERT_EQUAL_size_t(sizeof(encoded), fwrite(encoded, 1, sizeof(encoded), file));

    const uint32_t bank_pairs[] = {1800, 1800, 1};
    for (size_t bank = 0; bank < 3; bank++) {
        uint8_t *chunk = malloc(bank_pairs[bank] * 2U);
        TEST_ASSERT_NOT_NULL(chunk);
        for (uint32_t pair = 0; pair < bank_pairs[bank]; pair++) {
            size_t length = 0;
            TEST_ASSERT_TRUE(lfrfid_raw_pair_encode((pair & 1U) != 0U, 64,
                                                    chunk + pair * 2U, &length));
            TEST_ASSERT_EQUAL_size_t(2, length);
        }
        uint32_t bytes = bank_pairs[bank] * 2U;
        write_u32(file, bytes);
        TEST_ASSERT_EQUAL_size_t(bytes, fwrite(chunk, 1, bytes, file));
        free(chunk);
    }
    TEST_ASSERT_EQUAL_INT(0, fclose(file));
}

void test_wraparound_inserts_idle_instead_of_replaying_final_partial_bank(void)
{
    write_test_file();
    uint32_t pulses = 0;
    TEST_ASSERT_TRUE(lfrfid_raw_emulate_load(TEST_PATH, NULL, &pulses));
    TEST_ASSERT_EQUAL_UINT32(3601, pulses);
    TEST_ASSERT_EQUAL_UINT16(LFRFID_RAW_BANK_PULSES, lfrfid_encoded_data.length);

    TEST_ASSERT_TRUE(lfrfid_raw_emulate_advance());
    TEST_ASSERT_EQUAL_UINT16(1, lfrfid_encoded_data.length);
    TEST_ASSERT_EQUAL_UINT16(64, lfrfid_encoded_data.data[0].time_us);
    lfrfid_raw_emulate_refill();

    TEST_ASSERT_TRUE(lfrfid_raw_emulate_advance());
    TEST_ASSERT_EQUAL_UINT16(1, lfrfid_encoded_data.length);
    TEST_ASSERT_EQUAL_UINT16(100, lfrfid_encoded_data.data[0].time_us);
    TEST_ASSERT_EQUAL_HEX32(0x00040000UL, lfrfid_encoded_data.data[0].bsrr);

    TEST_ASSERT_TRUE(lfrfid_raw_emulate_advance());
    TEST_ASSERT_EQUAL_UINT16(100, lfrfid_encoded_data.data[0].time_us);

    lfrfid_raw_emulate_refill();
    TEST_ASSERT_TRUE(lfrfid_raw_emulate_advance());
    TEST_ASSERT_EQUAL_UINT16(LFRFID_RAW_BANK_PULSES, lfrfid_encoded_data.length);
    TEST_ASSERT_EQUAL_UINT16(64, lfrfid_encoded_data.data[0].time_us);
    TEST_ASSERT_GREATER_THAN_UINT(0, test_raw_refill_notifications);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_wraparound_inserts_idle_instead_of_replaying_final_partial_bank);
    return UNITY_END();
}
