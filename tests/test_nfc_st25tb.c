/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_st25tb.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_st25tb_uid_types_match_momentum(void)
{
    static const struct {
        uint8_t selector;
        uint8_t type;
        const char *name;
    } cases[] = {
        {0x0, NFC_ST25TB_TYPE_X4K, "X4K"},
        {0x3, NFC_ST25TB_TYPE_X4K, "X4K"},
        {0x4, NFC_ST25TB_TYPE_X512, "X512"},
        {0x6, NFC_ST25TB_TYPE_512AC, "512AC"},
        {0x7, NFC_ST25TB_TYPE_04K, "4K"},
        {0xC, NFC_ST25TB_TYPE_512AT, "512AT"},
        {0xF, NFC_ST25TB_TYPE_02K, "2K"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        uint8_t uid[NFC_ST25TB_UID_SIZE] = {0};
        uid[5] = cases[i].selector << 2;
        uint8_t type = NFC_ST25TB_TYPE_UNKNOWN;
        const nfc_st25tb_features_t *features = nfc_st25tb_identify_uid(uid, sizeof(uid), &type);
        TEST_ASSERT_NOT_NULL(features);
        TEST_ASSERT_EQUAL_UINT8(cases[i].type, type);
        TEST_ASSERT_EQUAL_STRING(cases[i].name, features->type_name);
        TEST_ASSERT_EQUAL_PTR(nfc_st25tb_features(type), features);
    }
}

void test_st25tb_features_cover_sizes_and_names(void)
{
    static const uint8_t counts[NFC_ST25TB_TYPE_NUM] = {16, 16, 16, 64, 128, 128};
    for (uint8_t type = 0; type < NFC_ST25TB_TYPE_NUM; type++) {
        const nfc_st25tb_features_t *features = nfc_st25tb_features(type);
        TEST_ASSERT_NOT_NULL(features);
        TEST_ASSERT_EQUAL_UINT8(counts[type], features->blocks_total);
        TEST_ASSERT_NOT_NULL(features->type_name);
    }
    TEST_ASSERT_NULL(nfc_st25tb_features(NFC_ST25TB_TYPE_NUM));
    TEST_ASSERT_NULL(nfc_st25tb_features(NFC_ST25TB_TYPE_UNKNOWN));
}

void test_st25tb_identify_rejects_invalid_uids_without_overreading(void)
{
    uint8_t uid[NFC_ST25TB_UID_SIZE] = {0};
    uint8_t type = 0x55;
    TEST_ASSERT_NULL(nfc_st25tb_identify_uid(NULL, sizeof(uid), &type));
    TEST_ASSERT_NULL(nfc_st25tb_identify_uid(uid, sizeof(uid) - 1, &type));
    TEST_ASSERT_NULL(nfc_st25tb_identify_uid(uid, sizeof(uid), NULL));
    TEST_ASSERT_EQUAL_UINT8(0x55, type);
    uid[5] = 0x08;
    TEST_ASSERT_NULL(nfc_st25tb_identify_uid(uid, sizeof(uid), &type));
    TEST_ASSERT_EQUAL_UINT8(NFC_ST25TB_TYPE_UNKNOWN, type);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_st25tb_uid_types_match_momentum);
    RUN_TEST(test_st25tb_features_cover_sizes_and_names);
    RUN_TEST(test_st25tb_identify_rejects_invalid_uids_without_overreading);
    return UNITY_END();
}
