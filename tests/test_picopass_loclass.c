/* See COPYING.txt for license details. */

#include "unity.h"
#include "picopass_loclass.h"
#include "picopass_cipher.h"
#include <string.h>

static const uint8_t test_key[8] = {0x5B, 0x7C, 0x62, 0xC4, 0x91, 0xC1, 0x1B, 0x39};
static const uint8_t test_csns[9][8] = {
    {0x01, 0x0A, 0x0F, 0xFF, 0xF7, 0xFF, 0x12, 0xE0},
    {0x0C, 0x06, 0x0C, 0xFE, 0xF7, 0xFF, 0x12, 0xE0},
    {0x10, 0x97, 0x83, 0x7B, 0xF7, 0xFF, 0x12, 0xE0},
    {0x13, 0x97, 0x82, 0x7A, 0xF7, 0xFF, 0x12, 0xE0},
    {0x07, 0x0E, 0x0D, 0xF9, 0xF7, 0xFF, 0x12, 0xE0},
    {0x14, 0x96, 0x84, 0x76, 0xF7, 0xFF, 0x12, 0xE0},
    {0x17, 0x96, 0x85, 0x71, 0xF7, 0xFF, 0x12, 0xE0},
    {0xCE, 0xC5, 0x0F, 0x77, 0xF7, 0xFF, 0x12, 0xE0},
    {0xD2, 0x5A, 0x82, 0xF8, 0xF7, 0xFF, 0x12, 0xE0},
};
static PicopassLoclassRecord records[9];

void setUp(void)
{
    memset(records, 0, sizeof(records));
    for(uint8_t i = 0; i < 9; i++) {
        uint8_t div_key[8];
        memcpy(records[i].csn, test_csns[i], 8);
        records[i].cc_nr[0] = 0xFE;
        memset(&records[i].cc_nr[1], 0xFF, 7);
        records[i].cc_nr[8] = i;
        records[i].cc_nr[9] = 0x20U + i;
        records[i].cc_nr[10] = 0x40U + i;
        records[i].cc_nr[11] = 0x60U + i;
        picopass_iclass_calc_div_key_elite(records[i].csn, test_key, div_key);
        picopass_iclass_calc_mac(records[i].cc_nr, div_key, records[i].mac);
    }
}

void tearDown(void) {}

static void test_master_key_derivation_matches_reference(void)
{
    const uint8_t first16[16] = {
        0xF1, 0x35, 0x59, 0xA1, 0x0D, 0x5A, 0x26, 0x7F,
        0x18, 0x60, 0x0B, 0x96, 0x8A, 0xC0, 0x25, 0xC1,
    };
    uint8_t key[8];
    TEST_ASSERT_TRUE(picopass_iclass_calculate_master_key(first16, key));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(test_key, key, 8);
}

static void test_incremental_recovery_and_final_verification(void)
{
    PicopassLoclassSolver solver;
    uint8_t key[8];
    TEST_ASSERT_EQUAL_UINT(24, sizeof(PicopassLoclassRecord));
    TEST_ASSERT_TRUE(picopass_loclass_solver_init(&solver, records, 9));

    /* Byte 69 is outside the master-key prefix and was recovered by an earlier capture. */
    solver.keytable[0x45] = 0x0100U | 0x7BU;
    TEST_ASSERT_EQUAL(PICOPASS_LOCLASS_RUNNING, picopass_loclass_solver_step(&solver, 1));
    TEST_ASSERT_EQUAL_UINT32(1, solver.candidate);

    unsigned iterations = 0;
    while(picopass_loclass_solver_step(&solver, 1024) == PICOPASS_LOCLASS_RUNNING) {
        TEST_ASSERT_TRUE(++iterations < 10000);
    }
    TEST_ASSERT_EQUAL(PICOPASS_LOCLASS_COMPLETE, solver.result);
    TEST_ASSERT_EQUAL_UINT8(16, picopass_loclass_recovered_first16(&solver));
    TEST_ASSERT_TRUE(picopass_loclass_solver_finish(&solver, key));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(test_key, key, 8);

    records[0].mac[0] ^= 1U;
    memset(key, 0xFF, sizeof(key));
    TEST_ASSERT_FALSE(picopass_loclass_solver_finish(&solver, key));
    TEST_ASSERT_EQUAL_UINT8_ARRAY((uint8_t[8]){0}, key, 8);
}

static void test_incomplete_prefix_cannot_produce_key(void)
{
    PicopassLoclassSolver solver;
    uint8_t key[8];
    TEST_ASSERT_TRUE(picopass_loclass_solver_init(&solver, records, 1));
    solver.keytable[0x45] = 0x0100U | 0x7BU;
    while(picopass_loclass_solver_step(&solver, 4096) == PICOPASS_LOCLASS_RUNNING) {}
    TEST_ASSERT_EQUAL(PICOPASS_LOCLASS_COMPLETE, solver.result);
    TEST_ASSERT_FALSE(picopass_loclass_solver_finish(&solver, key));
}

static void test_invalid_inputs_and_unsupported_record_are_rejected(void)
{
    PicopassLoclassSolver solver;
    PicopassLoclassRecord unsupported;
    const uint8_t csn[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    memset(&unsupported, 0, sizeof(unsupported));
    memcpy(unsupported.csn, csn, 8);

    TEST_ASSERT_FALSE(picopass_loclass_solver_init(NULL, records, 8));
    TEST_ASSERT_FALSE(picopass_loclass_solver_init(&solver, NULL, 8));
    TEST_ASSERT_FALSE(picopass_loclass_solver_init(&solver, records, 0));
    TEST_ASSERT_FALSE(picopass_loclass_solver_init(&solver, records, 19));
    TEST_ASSERT_EQUAL(PICOPASS_LOCLASS_ERROR, picopass_loclass_solver_step(NULL, 1));
    TEST_ASSERT_FALSE(picopass_loclass_solver_finish(NULL, NULL));

    TEST_ASSERT_TRUE(picopass_loclass_solver_init(&solver, &unsupported, 1));
    TEST_ASSERT_EQUAL(PICOPASS_LOCLASS_ERROR, picopass_loclass_solver_step(&solver, 1));
}

static void test_capture_collects_keyroll_pairs_and_detects_standard_key(void)
{
    PicopassLoclassCapture capture;
    picopass_loclass_capture_init(&capture);
    TEST_ASSERT_EQUAL_UINT8(0, capture.count);
    TEST_ASSERT_FALSE(picopass_loclass_capture_complete(&capture));
    TEST_ASSERT_FALSE(picopass_loclass_capture_complete(NULL));
    TEST_ASSERT_NOT_NULL(picopass_loclass_csn(8));
    TEST_ASSERT_NULL(picopass_loclass_csn(9));

    for(uint8_t i = 0; i < 9; i++) {
        uint8_t standard_div_key[8];
        picopass_iclass_calc_div_key(records[i].csn, test_key, standard_div_key);
        for(uint8_t j = 0; j < 2; j++) {
            TEST_ASSERT_EQUAL(PICOPASS_LOCLASS_CAPTURE_STORED,
                picopass_loclass_capture_add(&capture, records[i].csn,
                    records[i].cc_nr, &records[i].cc_nr[8], records[i].mac,
                    standard_div_key));
        }
    }
    TEST_ASSERT_EQUAL_UINT8(PICOPASS_LOCLASS_MAX_RECORDS, capture.count);
    TEST_ASSERT_TRUE(picopass_loclass_capture_complete(&capture));
    PicopassLoclassRecord series[PICOPASS_LOCLASS_CSN_COUNT];
    TEST_ASSERT_TRUE(picopass_loclass_capture_series(&capture, 0, series));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(capture.records[0].csn, series[0].csn, 8);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(capture.records[16].mac, series[8].mac, 4);
    TEST_ASSERT_TRUE(picopass_loclass_capture_series(&capture, 1, series));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(capture.records[1].csn, series[0].csn, 8);
    TEST_ASSERT_FALSE(picopass_loclass_capture_series(&capture, 2, series));
    TEST_ASSERT_EQUAL(PICOPASS_LOCLASS_CAPTURE_FULL,
        picopass_loclass_capture_add(&capture, records[0].csn, records[0].cc_nr,
            &records[0].cc_nr[8], records[0].mac, NULL));

    uint8_t elite_div_key[8];
    PicopassLoclassCapture standard;
    picopass_loclass_capture_init(&standard);
    picopass_iclass_calc_div_key_elite(records[0].csn, test_key, elite_div_key);
    TEST_ASSERT_EQUAL(PICOPASS_LOCLASS_CAPTURE_STANDARD_KEY,
        picopass_loclass_capture_add(&standard, records[0].csn, records[0].cc_nr,
            &records[0].cc_nr[8], records[0].mac, elite_div_key));
    TEST_ASSERT_EQUAL(PICOPASS_LOCLASS_CAPTURE_INVALID,
        picopass_loclass_capture_add(NULL, NULL, NULL, NULL, NULL, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_master_key_derivation_matches_reference);
    RUN_TEST(test_incremental_recovery_and_final_verification);
    RUN_TEST(test_incomplete_prefix_cannot_produce_key);
    RUN_TEST(test_invalid_inputs_and_unsupported_record_are_rejected);
    RUN_TEST(test_capture_collects_keyroll_pairs_and_detects_standard_key);
    return UNITY_END();
}
