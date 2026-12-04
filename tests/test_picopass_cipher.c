/* See COPYING.txt for license details. */

#include "unity.h"
#include "picopass.h"
#include "picopass_cipher.h"
#include "picopass_des.h"

void setUp(void) {}
void tearDown(void) {}

void test_picopass_des_matches_loclass_vector(void)
{
    const uint8_t csn[8] = {0xBB, 0xBB, 0xAA, 0xAA, 0xBB, 0xBB, 0xEE, 0xEE};
    const uint8_t key[8] = {0x6C, 0x8D, 0x44, 0xF9, 0x2A, 0x2D, 0x01, 0xBF};
    const uint8_t expected[8] = {0xD6, 0xAD, 0x3C, 0xA6, 0x19, 0x65, 0x9E, 0x6B};
    uint8_t actual[8];
    uint8_t decrypted[8];
    des_context context;

    des_setkey_enc(&context, key);
    des_crypt_ecb(&context, csn, actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, actual, sizeof(expected));
    des_setkey_dec(&context, key);
    des_crypt_ecb(&context, actual, decrypted);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(csn, decrypted, sizeof(csn));
}

void test_picopass_standard_diversification_matches_loclass(void)
{
    const uint8_t csn[8] = {0xBB, 0xBB, 0xAA, 0xAA, 0xBB, 0xBB, 0xEE, 0xEE};
    const uint8_t master[8] = {0x6C, 0x8D, 0x44, 0xF9, 0x2A, 0x2D, 0x01, 0xBF};
    const uint8_t expected[8] = {0xCD, 0x58, 0x8A, 0xC8, 0x3A, 0xFF, 0x19, 0xDB};
    uint8_t actual[8];

    picopass_iclass_calc_div_key(csn, master, actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, actual, sizeof(expected));
}

void test_picopass_elite_diversification_matches_loclass(void)
{
    const uint8_t csn[8] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
    const uint8_t master[8] = {0x5B, 0x7C, 0x62, 0xC4, 0x91, 0xC1, 0x1B, 0x39};
    const uint8_t expected[8] = {0xCF, 0xA7, 0xD7, 0xB6, 0x44, 0xD0, 0x0A, 0xAB};
    uint8_t actual[8];

    picopass_iclass_calc_div_key_elite(csn, master, actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, actual, sizeof(expected));
}

void test_picopass_reader_mac_matches_paper_vector(void)
{
    const uint8_t ccnr[12] = {0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
    const uint8_t div_key[8] = {0xE0, 0x33, 0xCA, 0x41, 0x9A, 0xEE, 0x43, 0xF9};
    const uint8_t expected[4] = {0x1D, 0x49, 0xC9, 0xDA};
    uint8_t actual[4];

    picopass_iclass_calc_mac(ccnr, div_key, actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, actual, sizeof(expected));
}

void test_picopass_tag_mac_matches_loclass(void)
{
    const uint8_t ccnr[12] = {0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
    const uint8_t div_key[8] = {0xE0, 0x33, 0xCA, 0x41, 0x9A, 0xEE, 0x43, 0xF9};
    const uint8_t expected[4] = {0x5A, 0xA2, 0xAF, 0x92};
    uint8_t actual[4];

    picopass_iclass_calc_tag_mac(ccnr, div_key, actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, actual, sizeof(expected));
}

void test_picopass_security_mode_matches_flipper(void)
{
    TEST_ASSERT_TRUE(picopass_security_requires_auth(0));
    TEST_ASSERT_FALSE(picopass_security_requires_auth(PICOPASS_FUSE_CRYPT0));
    TEST_ASSERT_TRUE(picopass_security_requires_auth(PICOPASS_FUSE_CRYPT1));
    TEST_ASSERT_TRUE(picopass_security_requires_auth(PICOPASS_FUSE_CRYPT10));
}

void test_picopass_key_material_must_be_real(void)
{
    const uint8_t no_key_ff[8] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    const uint8_t no_key_zero[8] = {0};
    const uint8_t div_key[8] = {0xE0, 0x33, 0xCA, 0x41, 0x9A, 0xEE, 0x43, 0xF9};

    TEST_ASSERT_FALSE(picopass_diversified_key_present(no_key_ff));
    TEST_ASSERT_FALSE(picopass_diversified_key_present(no_key_zero));
    TEST_ASSERT_TRUE(picopass_diversified_key_present(div_key));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_picopass_des_matches_loclass_vector);
    RUN_TEST(test_picopass_standard_diversification_matches_loclass);
    RUN_TEST(test_picopass_elite_diversification_matches_loclass);
    RUN_TEST(test_picopass_reader_mac_matches_paper_vector);
    RUN_TEST(test_picopass_tag_mac_matches_loclass);
    RUN_TEST(test_picopass_security_mode_matches_flipper);
    RUN_TEST(test_picopass_key_material_must_be_real);
    return UNITY_END();
}
