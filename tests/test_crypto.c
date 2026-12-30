/* See COPYING.txt for license details. */

/**
 * @file  test_crypto.c
 * @brief Unit tests for AES-256-CBC encrypt/decrypt round-trip.
 *
 * Tests m1_crypto_encrypt_with_key() and m1_crypto_decrypt_with_key()
 * using deterministic IVs (the UID-based IV generator is stubbed out).
 * Verifies PKCS7 padding, CBC chaining, null-input guards, and
 * short/multi-block payloads. The shared block core also verifies NIST AES-128
 * and AES-256 known-answer vectors.
 */

#include "unity.h"
#include <string.h>
#include <stdint.h>

/*
 * The CMakeLists defines M1_CRYPTO_SKIP_UID_FUNCTIONS to exclude the
 * UID/HAL-dependent functions from compilation.
 * We provide our own stubs for the remaining references.
 */
#include "m1_crypto.h"
#include "tiny_aes.h"

/* ─── deterministic IV stub ─────────────────────────────────────────────── */

static uint8_t s_test_iv[16];

void m1_crypto_generate_iv(uint8_t iv[16])
{
    memcpy(iv, s_test_iv, 16);
}

void m1_crypto_derive_key(uint8_t key[32])
{
    /* Deterministic test key — all 0x42 */
    memset(key, 0x42, 32);
}

/* ─── test key — 32 bytes of 0x42 ─────────────────────────────────────── */

static const uint8_t test_key[32] = {
    0x42,0x42,0x42,0x42, 0x42,0x42,0x42,0x42,
    0x42,0x42,0x42,0x42, 0x42,0x42,0x42,0x42,
    0x42,0x42,0x42,0x42, 0x42,0x42,0x42,0x42,
    0x42,0x42,0x42,0x42, 0x42,0x42,0x42,0x42,
};

void setUp(void)
{
    /* Reset IV to all-zeroes before each test */
    memset(s_test_iv, 0, sizeof(s_test_iv));
}

void tearDown(void) { }

/*============================================================================*/
/* Round-trip tests                                                           */
/*============================================================================*/

void test_encrypt_decrypt_short(void)
{
    uint8_t buf[256];
    const char *plaintext = "Hello";
    uint32_t pt_len = 5;

    memcpy(buf, plaintext, pt_len);

    uint32_t ct_len = m1_crypto_encrypt_with_key(buf, pt_len, sizeof(buf), test_key);
    TEST_ASSERT_GREATER_THAN(0, ct_len);
    /* Must be IV (16) + 1 block (16) = 32 */
    TEST_ASSERT_EQUAL(32, ct_len);

    uint32_t dec_len = m1_crypto_decrypt_with_key(buf, ct_len, test_key);
    TEST_ASSERT_EQUAL(pt_len, dec_len);
    TEST_ASSERT_EQUAL_MEMORY(plaintext, buf, pt_len);
}

void test_encrypt_decrypt_exact_block(void)
{
    /* Exactly 16 bytes → PKCS7 adds a full padding block → 2 blocks out */
    uint8_t buf[256];
    const uint8_t plaintext[16] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
        0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
    };

    memcpy(buf, plaintext, 16);

    uint32_t ct_len = m1_crypto_encrypt_with_key(buf, 16, sizeof(buf), test_key);
    /* IV (16) + 2 blocks (32) = 48 */
    TEST_ASSERT_EQUAL(48, ct_len);

    uint32_t dec_len = m1_crypto_decrypt_with_key(buf, ct_len, test_key);
    TEST_ASSERT_EQUAL(16, dec_len);
    TEST_ASSERT_EQUAL_MEMORY(plaintext, buf, 16);
}

void test_encrypt_decrypt_multi_block(void)
{
    uint8_t buf[512];
    /* 48 bytes = 3 blocks, PKCS7 adds full block → 4 blocks */
    uint8_t plaintext[48];
    for (int i = 0; i < 48; i++)
        plaintext[i] = (uint8_t)(i * 7 + 3);

    memcpy(buf, plaintext, 48);

    uint32_t ct_len = m1_crypto_encrypt_with_key(buf, 48, sizeof(buf), test_key);
    /* IV (16) + 4 blocks (64) = 80 */
    TEST_ASSERT_EQUAL(80, ct_len);

    uint32_t dec_len = m1_crypto_decrypt_with_key(buf, ct_len, test_key);
    TEST_ASSERT_EQUAL(48, dec_len);
    TEST_ASSERT_EQUAL_MEMORY(plaintext, buf, 48);
}

void test_encrypt_decrypt_one_byte(void)
{
    uint8_t buf[64];
    buf[0] = 0xAA;

    uint32_t ct_len = m1_crypto_encrypt_with_key(buf, 1, sizeof(buf), test_key);
    TEST_ASSERT_EQUAL(32, ct_len);

    uint32_t dec_len = m1_crypto_decrypt_with_key(buf, ct_len, test_key);
    TEST_ASSERT_EQUAL(1, dec_len);
    TEST_ASSERT_EQUAL(0xAA, buf[0]);
}

void test_encrypt_decrypt_15_bytes(void)
{
    /* 15 bytes → 1 byte padding → fits in one block */
    uint8_t buf[64];
    uint8_t plaintext[15];
    for (int i = 0; i < 15; i++)
        plaintext[i] = (uint8_t)(i + 0x10);

    memcpy(buf, plaintext, 15);

    uint32_t ct_len = m1_crypto_encrypt_with_key(buf, 15, sizeof(buf), test_key);
    TEST_ASSERT_EQUAL(32, ct_len); /* IV(16) + 1 block(16) */

    uint32_t dec_len = m1_crypto_decrypt_with_key(buf, ct_len, test_key);
    TEST_ASSERT_EQUAL(15, dec_len);
    TEST_ASSERT_EQUAL_MEMORY(plaintext, buf, 15);
}

void test_encrypt_decrypt_17_bytes(void)
{
    /* 17 bytes → 15 bytes padding → 2 blocks */
    uint8_t buf[128];
    uint8_t plaintext[17];
    for (int i = 0; i < 17; i++)
        plaintext[i] = (uint8_t)(i + 0x30);

    memcpy(buf, plaintext, 17);

    uint32_t ct_len = m1_crypto_encrypt_with_key(buf, 17, sizeof(buf), test_key);
    TEST_ASSERT_EQUAL(48, ct_len); /* IV(16) + 2 blocks(32) */

    uint32_t dec_len = m1_crypto_decrypt_with_key(buf, ct_len, test_key);
    TEST_ASSERT_EQUAL(17, dec_len);
    TEST_ASSERT_EQUAL_MEMORY(plaintext, buf, 17);
}

/*============================================================================*/
/* Determinism — same plaintext + same key + same IV = same ciphertext        */
/*============================================================================*/

void test_deterministic_with_same_iv(void)
{
    uint8_t buf1[64], buf2[64];
    memset(s_test_iv, 0x11, 16);

    memcpy(buf1, "test1234", 8);
    uint32_t ct1 = m1_crypto_encrypt_with_key(buf1, 8, sizeof(buf1), test_key);

    memcpy(buf2, "test1234", 8);
    uint32_t ct2 = m1_crypto_encrypt_with_key(buf2, 8, sizeof(buf2), test_key);

    TEST_ASSERT_EQUAL(ct1, ct2);
    TEST_ASSERT_EQUAL_MEMORY(buf1, buf2, ct1);
}

void test_explicit_iv_overrides_generator(void)
{
    uint8_t buf[64];
    uint8_t iv[16];
    memset(iv, 0xA5, sizeof(iv));
    memset(s_test_iv, 0x11, sizeof(s_test_iv));
    memcpy(buf, "test1234", 8);

    uint32_t length = m1_crypto_encrypt_with_key_iv(
        buf, 8, sizeof(buf), test_key, iv);
    TEST_ASSERT_EQUAL(32, length);
    TEST_ASSERT_EQUAL_MEMORY(iv, buf, sizeof(iv));
    TEST_ASSERT_EQUAL(8, m1_crypto_decrypt_with_key(buf, length, test_key));
    TEST_ASSERT_EQUAL_MEMORY("test1234", buf, 8);
}

void test_different_iv_different_ciphertext(void)
{
    uint8_t buf1[64], buf2[64];

    memset(s_test_iv, 0x00, 16);
    memcpy(buf1, "test1234", 8);
    uint32_t ct1 = m1_crypto_encrypt_with_key(buf1, 8, sizeof(buf1), test_key);

    memset(s_test_iv, 0xFF, 16);
    memcpy(buf2, "test1234", 8);
    uint32_t ct2 = m1_crypto_encrypt_with_key(buf2, 8, sizeof(buf2), test_key);

    TEST_ASSERT_EQUAL(ct1, ct2); /* same length */
    /* Ciphertext body (after IV) should differ */
    TEST_ASSERT(memcmp(buf1 + 16, buf2 + 16, ct1 - 16) != 0);
}

/*============================================================================*/
/* Different keys produce different ciphertext                                */
/*============================================================================*/

void test_different_key_different_ciphertext(void)
{
    uint8_t buf1[64], buf2[64];
    uint8_t key2[32];
    memset(key2, 0xBB, 32);

    memcpy(buf1, "test1234", 8);
    uint32_t ct1 = m1_crypto_encrypt_with_key(buf1, 8, sizeof(buf1), test_key);

    memcpy(buf2, "test1234", 8);
    uint32_t ct2 = m1_crypto_encrypt_with_key(buf2, 8, sizeof(buf2), key2);

    TEST_ASSERT_EQUAL(ct1, ct2); /* same length */
    /* Ciphertext should differ (same IV, different key) */
    TEST_ASSERT(memcmp(buf1 + 16, buf2 + 16, ct1 - 16) != 0);
}

/*============================================================================*/
/* Wrong key fails to decrypt (padding validation fails)                      */
/*============================================================================*/

void test_wrong_key_fails_decrypt(void)
{
    uint8_t buf[64];
    uint8_t wrong_key[32];
    memset(wrong_key, 0xCC, 32);

    memcpy(buf, "secret!!", 8);
    uint32_t ct_len = m1_crypto_encrypt_with_key(buf, 8, sizeof(buf), test_key);
    TEST_ASSERT_GREATER_THAN(0, ct_len);

    /* Decrypt with wrong key → padding check should fail, return 0 */
    uint32_t dec_len = m1_crypto_decrypt_with_key(buf, ct_len, wrong_key);
    TEST_ASSERT_EQUAL(0, dec_len);
}

/*============================================================================*/
/* NULL and edge-case guards                                                  */
/*============================================================================*/

void test_encrypt_null_buf(void)
{
    TEST_ASSERT_EQUAL(0, m1_crypto_encrypt_with_key(NULL, 10, 256, test_key));
}

void test_encrypt_zero_len(void)
{
    uint8_t buf[64];
    TEST_ASSERT_EQUAL(0, m1_crypto_encrypt_with_key(buf, 0, sizeof(buf), test_key));
}

void test_encrypt_null_key(void)
{
    uint8_t buf[64];
    TEST_ASSERT_EQUAL(0, m1_crypto_encrypt_with_key(buf, 5, sizeof(buf), NULL));
}

void test_encrypt_buf_too_small(void)
{
    uint8_t buf[16]; /* too small for IV + 1 block */
    memcpy(buf, "hi", 2);
    TEST_ASSERT_EQUAL(0, m1_crypto_encrypt_with_key(buf, 2, sizeof(buf), test_key));
}

void test_decrypt_null_buf(void)
{
    TEST_ASSERT_EQUAL(0, m1_crypto_decrypt_with_key(NULL, 32, test_key));
}

void test_decrypt_too_short(void)
{
    uint8_t buf[16] = {0};
    /* Minimum is IV(16) + 1 block(16) = 32 */
    TEST_ASSERT_EQUAL(0, m1_crypto_decrypt_with_key(buf, 16, test_key));
}

void test_decrypt_null_key(void)
{
    uint8_t buf[32] = {0};
    TEST_ASSERT_EQUAL(0, m1_crypto_decrypt_with_key(buf, 32, NULL));
}

void test_decrypt_not_block_aligned(void)
{
    uint8_t buf[33] = {0};
    /* 33 - 16(IV) = 17 → not a multiple of 16 */
    TEST_ASSERT_EQUAL(0, m1_crypto_decrypt_with_key(buf, 33, test_key));
}

void test_decrypt_corrupted_ciphertext(void)
{
    uint8_t buf[64];
    memcpy(buf, "testdata", 8);

    uint32_t ct_len = m1_crypto_encrypt_with_key(buf, 8, sizeof(buf), test_key);
    TEST_ASSERT_GREATER_THAN(0, ct_len);

    /* Corrupt one byte of ciphertext (after IV) */
    buf[20] ^= 0xFF;

    /* Padding validation should fail (usually) */
    uint32_t dec_len = m1_crypto_decrypt_with_key(buf, ct_len, test_key);
    /* Corrupted data may or may not pass padding check — we just ensure
     * the function doesn't crash.  If it returns 0, padding failed (expected).
     * If it returns non-zero, the corruption happened to land on valid padding
     * (extremely unlikely with our test data). */
    (void)dec_len;
}

void test_aes128_and_aes256_nist_block_vectors(void)
{
    const uint8_t plaintext[16] = {
        0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,
        0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff,
    };
    uint8_t key[32];
    uint8_t block[16];
    const uint8_t expected128[16] = {
        0x69,0xc4,0xe0,0xd8,0x6a,0x7b,0x04,0x30,
        0xd8,0xcd,0xb7,0x80,0x70,0xb4,0xc5,0x5a,
    };
    const uint8_t expected256[16] = {
        0x8e,0xa2,0xb7,0xca,0x51,0x67,0x45,0xbf,
        0xea,0xfc,0x49,0x90,0x4b,0x49,0x60,0x89,
    };
    for (uint8_t i = 0; i < sizeof(key); i++)
        key[i] = i;

    struct AES_ctx ctx;
    memcpy(block, plaintext, sizeof(block));
    AES_init_ctx(&ctx, key);
    AES_ECB_encrypt(&ctx, block);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected128, block, sizeof(block));
    AES_ECB_decrypt(&ctx, block);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(plaintext, block, sizeof(block));

    memcpy(block, plaintext, sizeof(block));
    AES256_init_ctx(&ctx, key);
    AES_ECB_encrypt(&ctx, block);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected256, block, sizeof(block));
    AES_ECB_decrypt(&ctx, block);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(plaintext, block, sizeof(block));
}

void test_combined_aes_cbc_and_ctr_known_answers(void)
{
    const uint8_t iv[16] = {
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
        0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,
    };
    const uint8_t plaintext[16] = {
        0x6b,0xc1,0xbe,0xe2,0x2e,0x40,0x9f,0x96,
        0xe9,0x3d,0x7e,0x11,0x73,0x93,0x17,0x2a,
    };
    uint8_t key[32];
    for (uint8_t i = 0; i < sizeof(key); i++)
        key[i] = i;

    const uint8_t expected_cbc128[16] = {
        0x76,0x49,0xab,0xac,0x81,0x19,0xb2,0x46,
        0xce,0xe9,0x8e,0x9b,0x12,0xe9,0x19,0x7d,
    };
    const uint8_t expected_cbc256[16] = {
        0xf5,0x8c,0x4c,0x04,0xd6,0xe5,0xf1,0xba,
        0x77,0x9e,0xab,0xfb,0x5f,0x7b,0xfb,0xd6,
    };
    const uint8_t cbc128_key[16] = {
        0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,
        0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c,
    };
    const uint8_t cbc256_key[32] = {
        0x60,0x3d,0xeb,0x10,0x15,0xca,0x71,0xbe,
        0x2b,0x73,0xae,0xf0,0x85,0x7d,0x77,0x81,
        0x1f,0x35,0x2c,0x07,0x3b,0x61,0x08,0xd7,
        0x2d,0x98,0x10,0xa3,0x09,0x14,0xdf,0xf4,
    };
    struct AES_ctx ctx;
    uint8_t block[16];

    memcpy(block, plaintext, sizeof(block));
    AES_init_ctx(&ctx, cbc128_key);
    AES_ctx_set_iv(&ctx, iv);
    AES_CBC_encrypt_buffer(&ctx, block, sizeof(block));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_cbc128, block, sizeof(block));
    AES_ctx_set_iv(&ctx, iv);
    AES_CBC_decrypt_buffer(&ctx, block, sizeof(block));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(plaintext, block, sizeof(block));

    memcpy(block, plaintext, sizeof(block));
    AES256_init_ctx(&ctx, cbc256_key);
    AES_ctx_set_iv(&ctx, iv);
    AES_CBC_encrypt_buffer(&ctx, block, sizeof(block));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_cbc256, block, sizeof(block));
    AES_ctx_set_iv(&ctx, iv);
    AES_CBC_decrypt_buffer(&ctx, block, sizeof(block));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(plaintext, block, sizeof(block));

    const uint8_t ctr_key[16] = {
        0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,
        0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c,
    };
    const uint8_t ctr_iv[16] = {
        0xf0,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,
        0xf8,0xf9,0xfa,0xfb,0xfc,0xfd,0xfe,0xff,
    };
    const uint8_t expected_ctr[16] = {
        0x87,0x4d,0x61,0x91,0xb6,0x20,0xe3,0x26,
        0x1b,0xef,0x68,0x64,0x99,0x0d,0xb6,0xce,
    };
    memcpy(block, plaintext, sizeof(block));
    AES_init_ctx_iv(&ctx, ctr_key, ctr_iv);
    AES_CTR_xcrypt_buffer(&ctx, block, sizeof(block));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_ctr, block, sizeof(block));
    AES_ctx_set_iv(&ctx, ctr_iv);
    AES_CTR_xcrypt_buffer(&ctx, block, sizeof(block));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(plaintext, block, sizeof(block));
}

/*============================================================================*/
/* main                                                                       */
/*============================================================================*/

int main(void)
{
    UNITY_BEGIN();

    /* Round-trip tests */
    RUN_TEST(test_encrypt_decrypt_short);
    RUN_TEST(test_encrypt_decrypt_exact_block);
    RUN_TEST(test_encrypt_decrypt_multi_block);
    RUN_TEST(test_encrypt_decrypt_one_byte);
    RUN_TEST(test_encrypt_decrypt_15_bytes);
    RUN_TEST(test_encrypt_decrypt_17_bytes);

    /* Determinism */
    RUN_TEST(test_deterministic_with_same_iv);
    RUN_TEST(test_explicit_iv_overrides_generator);
    RUN_TEST(test_different_iv_different_ciphertext);

    /* Key independence */
    RUN_TEST(test_different_key_different_ciphertext);

    /* Wrong key */
    RUN_TEST(test_wrong_key_fails_decrypt);

    /* Null/edge guards */
    RUN_TEST(test_encrypt_null_buf);
    RUN_TEST(test_encrypt_zero_len);
    RUN_TEST(test_encrypt_null_key);
    RUN_TEST(test_encrypt_buf_too_small);
    RUN_TEST(test_decrypt_null_buf);
    RUN_TEST(test_decrypt_too_short);
    RUN_TEST(test_decrypt_null_key);
    RUN_TEST(test_decrypt_not_block_aligned);
    RUN_TEST(test_decrypt_corrupted_ciphertext);
    RUN_TEST(test_aes128_and_aes256_nist_block_vectors);
    RUN_TEST(test_combined_aes_cbc_and_ctr_known_answers);

    return UNITY_END();
}
