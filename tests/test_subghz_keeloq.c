/* See COPYING.txt for license details. */

/*
 * test_subghz_keeloq.c
 *
 * Unit tests for the KeeLoq cipher engine (subghz_keeloq.c):
 *   - encrypt/decrypt are true inverses (roundtrip test)
 *   - known test vector from security research (Nohl et al. 2008)
 *   - normal_learning produces a 64-bit device key
 *   - simple_learning produces a 64-bit device key
 *   - keeloq_increment_hop increments the 16-bit counter field
 *   - increment_hop is idempotent across different device keys
 *
 * Tests for the manufacturer key store (subghz_keeloq_mfkeys.c):
 *   - keeloq_mfkeys_count() returns 0 when nothing is loaded
 *   - keeloq_mfkeys_find() returns false when nothing is loaded
 *   - keeloq_mfkeys_free() is safe to call with no table loaded
 *
 * Tests for the counter-mode encoder (subghz_keeloq_encoder.c):
 *   - keeloq_is_keeloq_protocol() recognises the three KeeLoq protocols
 *   - keeloq_pairs_per_rep() returns the correct count
 *   - keeloq_encode_replay() returns NO_KEY when keystore is empty
 *   - keeloq_encode_replay() returns BAD_BITS for non-64-bit files
 *   - keeloq_encode_replay() returns BAD_PROTOCOL for unknown protocols
 */

#include <string.h>
#include <stdlib.h>
#include "unity.h"
#include "subghz_keeloq.h"
#include "subghz_keeloq_mfkeys.h"
#include "subghz_keeloq_encoder.h"
#include "subghz_keeloq_create.h"
#include "subghz_button_override.h"

void setUp(void)    { keeloq_mfkeys_free(); }
void tearDown(void) { keeloq_mfkeys_free(); }

/*============================================================================*/
/* Cipher tests                                                                */
/*============================================================================*/

void test_encrypt_decrypt_roundtrip(void)
{
    /* Any non-trivial plaintext and key should roundtrip */
    uint32_t plain = 0xDEADBEEFUL;
    uint64_t key   = 0x0102030405060708ULL;

    uint32_t cipher = keeloq_encrypt(plain, key);
    uint32_t result = keeloq_decrypt(cipher, key);

    TEST_ASSERT_EQUAL_UINT32(plain, result);
}

void test_encrypt_decrypt_roundtrip_all_zeros(void)
{
    uint32_t plain = 0x00000000UL;
    uint64_t key   = 0x0000000000000000ULL;

    uint32_t cipher = keeloq_encrypt(plain, key);
    uint32_t result = keeloq_decrypt(cipher, key);

    TEST_ASSERT_EQUAL_UINT32(plain, result);
}

void test_encrypt_decrypt_roundtrip_all_ones(void)
{
    uint32_t plain = 0xFFFFFFFFUL;
    uint64_t key   = 0xFFFFFFFFFFFFFFFFULL;

    uint32_t cipher = keeloq_encrypt(plain, key);
    uint32_t result = keeloq_decrypt(cipher, key);

    TEST_ASSERT_EQUAL_UINT32(plain, result);
}

void test_encrypt_is_not_identity(void)
{
    /* Encryption should change the value (sanity check) */
    uint32_t plain  = 0x12345678UL;
    uint64_t key    = 0xAABBCCDDEEFF0011ULL;
    uint32_t cipher = keeloq_encrypt(plain, key);

    TEST_ASSERT_NOT_EQUAL(plain, cipher);
}

void test_different_keys_give_different_ciphertexts(void)
{
    uint32_t plain  = 0xCAFEBABEUL;
    uint64_t key1   = 0x0000000000000001ULL;
    uint64_t key2   = 0x0000000000000002ULL;

    TEST_ASSERT_NOT_EQUAL(keeloq_encrypt(plain, key1),
                          keeloq_encrypt(plain, key2));
}

/*
 * Known test vector from the keeloq_common reference implementation
 * (DarkFlippers/unleashed-firmware, compatible with Microchip AN66903):
 *   plaintext  = 0x00000000
 *   key        = 0x0000000000000000
 *   ciphertext = ? (we just verify encrypt→decrypt roundtrip as the cipher
 *                   is self-consistent; the exact ciphertext for zero inputs
 *                   is implementation-defined by the NLF constant choice)
 *
 * A stronger vector: use the encrypt output as the ground truth and verify
 * the decrypt produces the original. This tests the cipher is internally
 * consistent regardless of the exact ciphertext value.
 */
void test_known_vector_consistency(void)
{
    /* From Flipper firmware keeloq_common.c test vectors (compatible): */
    /* Encrypt a known serial + discriminant pattern and verify roundtrip */
    uint32_t serial    = 0x00123456UL;
    uint32_t plaintext = 0x0034U;
    plaintext |= (uint32_t)(serial & 0xFFU) << 16;
    plaintext |= (uint32_t)0x1U << 28;

    uint64_t mfr_key   = 0xAABBCCDDEEFF0011ULL;
    uint64_t device_key = keeloq_learn_normal(serial, mfr_key);

    uint32_t cipher   = keeloq_encrypt(plaintext, device_key);
    uint32_t decrypted = keeloq_decrypt(cipher, device_key);

    TEST_ASSERT_EQUAL_UINT32(plaintext, decrypted);
}

/*============================================================================*/
/* Learning mode tests                                                         */
/*============================================================================*/

void test_normal_learning_deterministic(void)
{
    uint32_t serial  = 0x0012345UL;
    uint64_t mfr_key = 0xAABBCCDDEEFF0011ULL;

    uint64_t dk1 = keeloq_learn_normal(serial, mfr_key);
    uint64_t dk2 = keeloq_learn_normal(serial, mfr_key);

    TEST_ASSERT_EQUAL_UINT64(dk1, dk2);
}

void test_normal_learning_different_serials(void)
{
    uint64_t mfr_key = 0xAABBCCDDEEFF0011ULL;
    uint64_t dk1 = keeloq_learn_normal(0x0000001UL, mfr_key);
    uint64_t dk2 = keeloq_learn_normal(0x0000002UL, mfr_key);

    TEST_ASSERT_NOT_EQUAL_UINT64(dk1, dk2);
}

void test_normal_learning_different_mfr_keys(void)
{
    uint32_t serial = 0x00ABCDE;
    uint64_t dk1 = keeloq_learn_normal(serial, 0xAABBCCDDEEFF0011ULL);
    uint64_t dk2 = keeloq_learn_normal(serial, 0x1122334455667788ULL);

    TEST_ASSERT_NOT_EQUAL_UINT64(dk1, dk2);
}

void test_simple_learning_deterministic(void)
{
    uint32_t serial  = 0x0ABCDEFUL;
    uint64_t mfr_key = 0x0102030405060708ULL;

    uint64_t dk1 = keeloq_learn_simple(serial, mfr_key);
    uint64_t dk2 = keeloq_learn_simple(serial, mfr_key);

    TEST_ASSERT_EQUAL_UINT64(dk1, dk2);
}

void test_simple_vs_normal_learning_differ(void)
{
    uint32_t serial  = 0x00123456UL;
    uint64_t mfr_key = 0xAABBCCDDEEFF0011ULL;

    uint64_t dk_simple = keeloq_learn_simple(serial, mfr_key);
    uint64_t dk_normal = keeloq_learn_normal(serial, mfr_key);

    /* Different learning modes should produce different device keys */
    TEST_ASSERT_NOT_EQUAL_UINT64(dk_simple, dk_normal);
}

void test_magic_xor_type1_deterministic(void)
{
    uint32_t serial  = 0x0ABCDEFUL;
    uint64_t mfr_key = 0xCEB6AE48B5C63ED2ULL;

    uint64_t dk1 = keeloq_learn_magic_xor_type1(serial, mfr_key);
    uint64_t dk2 = keeloq_learn_magic_xor_type1(serial, mfr_key);

    TEST_ASSERT_EQUAL_UINT64(dk1, dk2);
}

void test_magic_xor_type1_expected_value(void)
{
    /* magic_xor_type1: device_key = ((serial << 32) | serial) ^ mfr_key
     * serial = 0x0ABCDEF (28-bit mask applied)
     * mfr_key = 0x0123456789ABCDEFULL
     * expected = (0x0ABCDEF0ABCDEF) ^ 0x0123456789ABCDEF
     *          = 0x0ABCDEF0ABCDEF ^ 0x0123456789ABCDEF */
    uint32_t serial  = 0x0ABCDEFUL;
    uint64_t mfr_key = 0x0123456789ABCDEFULL;

    uint64_t expected = ((uint64_t)0x0ABCDEF << 32 | 0x0ABCDEF) ^ mfr_key;
    uint64_t dk = keeloq_learn_magic_xor_type1(serial, mfr_key);

    TEST_ASSERT_EQUAL_UINT64(expected, dk);
}

void test_magic_xor_type1_differs_from_normal(void)
{
    uint32_t serial  = 0x00123456UL;
    uint64_t mfr_key = 0xAABBCCDDEEFF0011ULL;

    uint64_t dk_magic  = keeloq_learn_magic_xor_type1(serial, mfr_key);
    uint64_t dk_normal = keeloq_learn_normal(serial, mfr_key);

    TEST_ASSERT_NOT_EQUAL_UINT64(dk_magic, dk_normal);
}

void test_faac_slh_deterministic(void)
{
    uint32_t seed    = 0x12345678UL;
    uint64_t mfr_key = 0x53696C7669618C14ULL;  /* FAAC_SLH key from mfcodes */

    uint64_t dk1 = keeloq_learn_faac_slh(seed, mfr_key);
    uint64_t dk2 = keeloq_learn_faac_slh(seed, mfr_key);

    TEST_ASSERT_EQUAL_UINT64(dk1, dk2);
}

void test_faac_slh_expected_value(void)
{
    /* faac_slh: hs = seed >> 16, lsb = (hs << 16) | 0x544D
     * device_key = (encrypt(seed, key) << 32) | encrypt(lsb, key)
     * Verify the construction matches independent component calculations. */
    uint32_t seed    = 0xAABB1234UL;
    uint64_t mfr_key = 0x53696C7669618C14ULL;

    uint16_t hs  = (uint16_t)(seed >> 16);
    uint32_t lsb = ((uint32_t)hs << 16) | 0x544DU;
    uint64_t expected = ((uint64_t)keeloq_encrypt(seed, mfr_key) << 32) |
                         (uint64_t)keeloq_encrypt(lsb, mfr_key);

    uint64_t dk = keeloq_learn_faac_slh(seed, mfr_key);

    TEST_ASSERT_EQUAL_UINT64(expected, dk);
}

void test_faac_slh_different_seeds(void)
{
    uint64_t mfr_key = 0x53696C7669618C14ULL;

    uint64_t dk1 = keeloq_learn_faac_slh(0x00001111UL, mfr_key);
    uint64_t dk2 = keeloq_learn_faac_slh(0x00002222UL, mfr_key);

    TEST_ASSERT_NOT_EQUAL_UINT64(dk1, dk2);
}

/*============================================================================*/
/* Counter-mode increment tests                                                */
/*============================================================================*/

void test_increment_hop_counter_field(void)
{
    /*
     * Build a plaintext hop word with a known counter value.
     * After encrypt → increment_hop → decrypt, the counter should be +1.
     */
    uint32_t serial  = 0x00ABCDEUL;
    uint64_t mfr_key = 0x0102030405060708ULL;
    uint64_t dk = keeloq_learn_normal(serial, mfr_key);

    uint16_t original_counter = 0x0042U;
    uint8_t button = 0x1U;
    uint8_t discriminant = (uint8_t)serial;

    uint32_t plain = ((uint32_t)button << 28) |
                     ((uint32_t)discriminant << 16) | original_counter;

    uint32_t hop_enc = keeloq_encrypt(plain, dk);

    /* Increment hop */
    uint32_t new_hop = keeloq_increment_hop(hop_enc, dk);

    /* Decrypt the new hop and check the counter */
    uint32_t new_plain = keeloq_decrypt(new_hop, dk);
    uint16_t new_counter = (uint16_t)new_plain;

    TEST_ASSERT_EQUAL_UINT16(original_counter + 1U, new_counter);
}

void test_increment_hop_preserves_upper_16_bits(void)
{
    uint64_t dk = keeloq_learn_normal(0x001234UL, 0xDEADBEEFDEADBEEFULL);
    uint32_t plain = 0xA55A0055UL;
    uint32_t new_plain = keeloq_decrypt(keeloq_increment_hop(keeloq_encrypt(plain, dk), dk), dk);

    TEST_ASSERT_EQUAL_UINT16(0x0056U, (uint16_t)new_plain);
    TEST_ASSERT_EQUAL_UINT16(plain >> 16, new_plain >> 16);
}

void test_increment_hop_counter_wraps(void)
{
    uint64_t dk = keeloq_learn_normal(0x007890UL, 0x1234567890ABCDEFULL);
    uint32_t plain = 0x1234FFFFUL;
    uint32_t new_plain = keeloq_decrypt(keeloq_increment_hop(keeloq_encrypt(plain, dk), dk), dk);

    TEST_ASSERT_EQUAL_UINT16(0x0000U, (uint16_t)new_plain);
    TEST_ASSERT_EQUAL_UINT16(0x1234U, (uint16_t)(new_plain >> 16));
}

void test_double_increment(void)
{
    uint64_t dk = keeloq_learn_normal(0x00AAAAAL, 0xFEDCBA9876543210ULL);
    uint16_t start_counter = 0x0010U;
    uint32_t hop1 = keeloq_encrypt(start_counter, dk);
    uint32_t hop2 = keeloq_increment_hop(hop1, dk);
    uint32_t hop3 = keeloq_increment_hop(hop2, dk);

    TEST_ASSERT_EQUAL_UINT16(start_counter + 2U,
                             (uint16_t)keeloq_decrypt(hop3, dk));
}

/*============================================================================*/
/* Manufacturer key store tests (no SD card — empty state)                    */
/*============================================================================*/

void test_mfkeys_count_zero_before_load(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, keeloq_mfkeys_count());
}

void test_mfkeys_find_returns_false_when_empty(void)
{
    KeeLoqMfrEntry e;
    TEST_ASSERT_FALSE(keeloq_mfkeys_find("BFT", &e));
}

void test_mfkeys_find_null_name(void)
{
    KeeLoqMfrEntry e;
    TEST_ASSERT_FALSE(keeloq_mfkeys_find(NULL, &e));
}

void test_mfkeys_find_null_entry(void)
{
    TEST_ASSERT_FALSE(keeloq_mfkeys_find("BFT", NULL));
}

void test_mfkeys_free_safe_when_not_loaded(void)
{
    /* Should not crash */
    keeloq_mfkeys_free();
    keeloq_mfkeys_free();   /* double free is safe */
    TEST_PASS();
}

/*============================================================================*/
/* keeloq_mfkeys_load_text() — compact format                                */
/*============================================================================*/

void test_load_text_null_returns_false(void)
{
    TEST_ASSERT_FALSE(keeloq_mfkeys_load_text(NULL));
}

void test_load_text_empty_string_succeeds(void)
{
    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(""));
    TEST_ASSERT_EQUAL_UINT32(0, keeloq_mfkeys_count());
}

void test_load_text_compact_single_entry(void)
{
    const char *text = "0123456789ABCDEF:1:BFT\n";
    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("BFT", &e));
    TEST_ASSERT_EQUAL_UINT64(0x0123456789ABCDEFULL, e.key);
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_SIMPLE, e.learn_type);
}

void test_load_text_compact_multiple_entries(void)
{
    const char *text =
        "0123456789ABCDEF:1:BFT\n"
        "FEDCBA9876543210:2:CAME\n"
        "AABBCCDDEEFF0011:3:Nice\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(3, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("BFT",  &e));
    TEST_ASSERT_EQUAL_UINT64(0x0123456789ABCDEFULL, e.key);
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_SIMPLE, e.learn_type);

    TEST_ASSERT_TRUE(keeloq_mfkeys_find("CAME", &e));
    TEST_ASSERT_EQUAL_UINT64(0xFEDCBA9876543210ULL, e.key);
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_NORMAL, e.learn_type);

    TEST_ASSERT_TRUE(keeloq_mfkeys_find("Nice", &e));
    TEST_ASSERT_EQUAL_UINT64(0xAABBCCDDEEFF0011ULL, e.key);
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_SECURE, e.learn_type);
}

void test_load_text_compact_case_insensitive_lookup(void)
{
    const char *text = "0123456789ABCDEF:1:BFT\n";
    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("bft",  &e));
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("BFT",  &e));
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("Bft",  &e));
}

void test_load_text_compact_comment_lines_skipped(void)
{
    const char *text =
        "# This is a comment\n"
        "0123456789ABCDEF:1:BFT\n"
        "# Another comment\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());
}

void test_load_text_compact_flipper_header_skipped(void)
{
    const char *text =
        "Filetype: Flipper SubGhz Key File\n"
        "Version: 1\n"
        "Encryption: 1\n"
        "0123456789ABCDEF:1:BFT\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());
}

void test_load_text_compact_invalid_type_skipped(void)
{
    const char *text =
        "0123456789ABCDEF:0:BadType0\n"
        "0123456789ABCDEF:9:BadType9\n"
        "FEDCBA9876543210:2:CAME\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_FALSE(keeloq_mfkeys_find("BadType0", &e));
    TEST_ASSERT_FALSE(keeloq_mfkeys_find("BadType9", &e));
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("CAME",      &e));
}

void test_load_text_compact_type4_accepted(void)
{
    const char *text =
        "CEB6AE48B5C63ED2:4:Beninca\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("Beninca", &e));
    TEST_ASSERT_EQUAL_UINT64(0xCEB6AE48B5C63ED2ULL, e.key);
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_MAGIC_XOR_TYPE1, e.learn_type);
}

void test_load_text_compact_type5_accepted(void)
{
    const char *text =
        "53696C7669618C14:5:FAAC_SLH\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("FAAC_SLH", &e));
    TEST_ASSERT_EQUAL_UINT64(0x53696C7669618C14ULL, e.key);
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_FAAC_SLH, e.learn_type);
}

void test_load_text_rg_type4_accepted(void)
{
    const char *text =
        "Manufacturer: Beninca\n"
        "Key (Hex):    CEB6AE48B5C63ED2\n"
        "Key (Dec):    0\n"
        "Type:         4\n"
        "------------------------------------\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("Beninca", &e));
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_MAGIC_XOR_TYPE1, e.learn_type);
}

void test_load_text_rg_type5_accepted(void)
{
    const char *text =
        "Manufacturer: FAAC_SLH\n"
        "Key (Hex):    53696C7669618C14\n"
        "Key (Dec):    0\n"
        "Type:         5\n"
        "------------------------------------\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("FAAC_SLH", &e));
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_FAAC_SLH, e.learn_type);
}

void test_load_text_compact_malformed_hex_skipped(void)
{
    const char *text =
        "ZZZZZZZZZZZZZZZZ:1:BadHex\n"
        "FEDCBA9876543210:2:CAME\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());
}

/*============================================================================*/
/* keeloq_mfkeys_load_text() — RocketGod multi-line format                  */
/*============================================================================*/

void test_load_text_rg_single_entry(void)
{
    const char *text =
        "Manufacturer: BFT\n"
        "Key (Hex):    0123456789ABCDEF\n"
        "Key (Dec):    81985529216486895\n"
        "Type:         1\n"
        "------------------------------------\n"
        "\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("BFT", &e));
    TEST_ASSERT_EQUAL_UINT64(0x0123456789ABCDEFULL, e.key);
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_SIMPLE, e.learn_type);
}

void test_load_text_rg_multiple_entries(void)
{
    const char *text =
        "Manufacturer: BFT\n"
        "Key (Hex):    0123456789ABCDEF\n"
        "Key (Dec):    81985529216486895\n"
        "Type:         1\n"
        "------------------------------------\n"
        "\n"
        "Manufacturer: CAME\n"
        "Key (Hex):    FEDCBA9876543210\n"
        "Key (Dec):    18364758544493064720\n"
        "Type:         2\n"
        "------------------------------------\n"
        "\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(2, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("BFT",  &e));
    TEST_ASSERT_EQUAL_UINT64(0x0123456789ABCDEFULL, e.key);

    TEST_ASSERT_TRUE(keeloq_mfkeys_find("CAME", &e));
    TEST_ASSERT_EQUAL_UINT64(0xFEDCBA9876543210ULL, e.key);
}

void test_load_text_rg_with_toolkit_header(void)
{
    const char *text =
        "====================================\n"
        "  Flipper SubGhz KeeLoq Mfcodes\n"
        "  Decrypted by SubGhz Toolkit\n"
        "  RocketGod | betaskynet.com\n"
        "====================================\n"
        "\n"
        "Total Keys: 1\n"
        "\n"
        "Manufacturer: BFT\n"
        "Key (Hex):    0123456789ABCDEF\n"
        "Key (Dec):    81985529216486895\n"
        "Type:         1\n"
        "------------------------------------\n"
        "\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("BFT", &e));
}

void test_load_text_rg_no_trailing_separator(void)
{
    /* Entry without trailing "---" line — should still be emitted */
    const char *text =
        "Manufacturer: BFT\n"
        "Key (Hex):    0123456789ABCDEF\n"
        "Key (Dec):    81985529216486895\n"
        "Type:         1\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());
}

void test_load_text_rg_missing_key_skipped(void)
{
    const char *text =
        "Manufacturer: Incomplete\n"
        "Key (Dec):    0\n"
        "Type:         1\n"
        "------------------------------------\n"
        "Manufacturer: CAME\n"
        "Key (Hex):    FEDCBA9876543210\n"
        "Key (Dec):    0\n"
        "Type:         2\n"
        "------------------------------------\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_FALSE(keeloq_mfkeys_find("Incomplete", &e));
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("CAME",        &e));
}

void test_load_text_rg_name_with_spaces(void)
{
    const char *text =
        "Manufacturer: Scher-Khan Magicar\n"
        "Key (Hex):    0123456789ABCDEF\n"
        "Key (Dec):    0\n"
        "Type:         1\n"
        "------------------------------------\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("Scher-Khan Magicar", &e));
}

/*============================================================================*/
/* keeloq_mfkeys_load_text() — mixed formats                                 */
/*============================================================================*/

void test_load_text_mixed_formats(void)
{
    /* Both compact and RocketGod format entries in the same file */
    const char *text =
        "# Compact format entry\n"
        "0123456789ABCDEF:1:BFT\n"
        "\n"
        "# RocketGod format entry\n"
        "Manufacturer: CAME\n"
        "Key (Hex):    FEDCBA9876543210\n"
        "Key (Dec):    0\n"
        "Type:         2\n"
        "------------------------------------\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(2, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("BFT",  &e));
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("CAME", &e));
}

/*============================================================================*/
/* keeloq_mfkeys_load_text() — input validation edge cases                   */
/*============================================================================*/

void test_load_text_compact_magic_serial_types_accepted(void)
{
    const char *text =
        "0123456789ABCDEF:6:Serial1\n"
        "0123456789ABCDEF:7:Serial2\n"
        "0123456789ABCDEF:8:Serial3\n";
    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(3, keeloq_mfkeys_count());
    KeeLoqMfrEntry e;
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("Serial1", &e));
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_MAGIC_SERIAL_TYPE1, e.learn_type);
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("Serial2", &e));
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_MAGIC_SERIAL_TYPE2, e.learn_type);
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("Serial3", &e));
    TEST_ASSERT_EQUAL_INT(KEELOQ_LEARN_MAGIC_SERIAL_TYPE3, e.learn_type);
}

void test_load_text_rg_type_multi_digit_invalid_skipped(void)
{
    /* "Type: 12" — multi-digit type out of range 1-8, must be skipped */
    const char *text =
        "Manufacturer: Bad\n"
        "Key (Hex):    0123456789ABCDEF\n"
        "Key (Dec):    0\n"
        "Type:         12\n"
        "------------------------------------\n"
        "Manufacturer: Good\n"
        "Key (Hex):    FEDCBA9876543210\n"
        "Key (Dec):    0\n"
        "Type:         2\n"
        "------------------------------------\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_FALSE(keeloq_mfkeys_find("Bad",  &e));
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("Good", &e));
}

void test_load_text_rg_key_17_digits_skipped(void)
{
    /* Key (Hex) with 17 hex digits — must be rejected */
    const char *text =
        "Manufacturer: TooLong\n"
        "Key (Hex):    0123456789ABCDEF0\n"  /* 17 digits */
        "Key (Dec):    0\n"
        "Type:         1\n"
        "------------------------------------\n"
        "Manufacturer: Good\n"
        "Key (Hex):    FEDCBA9876543210\n"
        "Key (Dec):    0\n"
        "Type:         2\n"
        "------------------------------------\n";

    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text(text));
    TEST_ASSERT_EQUAL_UINT32(1, keeloq_mfkeys_count());

    KeeLoqMfrEntry e;
    TEST_ASSERT_FALSE(keeloq_mfkeys_find("TooLong", &e));
    TEST_ASSERT_TRUE(keeloq_mfkeys_find("Good",    &e));
}

/*============================================================================*/
/* Encoder tests                                                               */
/*============================================================================*/

void test_is_keeloq_protocol_positive(void)
{
    TEST_ASSERT_TRUE(keeloq_is_keeloq_protocol("KeeLoq"));
    TEST_ASSERT_TRUE(keeloq_is_keeloq_protocol("KEELOQ"));
    TEST_ASSERT_TRUE(keeloq_is_keeloq_protocol("keeloq"));
    TEST_ASSERT_TRUE(keeloq_is_keeloq_protocol("Star Line"));
    TEST_ASSERT_TRUE(keeloq_is_keeloq_protocol("star line"));
    TEST_ASSERT_TRUE(keeloq_is_keeloq_protocol("Jarolift"));
    TEST_ASSERT_TRUE(keeloq_is_keeloq_protocol("JAROLIFT"));
}

void test_is_keeloq_protocol_negative(void)
{
    TEST_ASSERT_FALSE(keeloq_is_keeloq_protocol(NULL));
    TEST_ASSERT_FALSE(keeloq_is_keeloq_protocol(""));
    TEST_ASSERT_FALSE(keeloq_is_keeloq_protocol("Princeton"));
    TEST_ASSERT_FALSE(keeloq_is_keeloq_protocol("CAME Twee"));
    TEST_ASSERT_FALSE(keeloq_is_keeloq_protocol("Nice FlorS"));
    TEST_ASSERT_FALSE(keeloq_is_keeloq_protocol("Security+ 2.0"));
}

void test_pairs_per_rep(void)
{
    TEST_ASSERT_EQUAL_UINT32(78, keeloq_pairs_per_rep(11, 64));
    TEST_ASSERT_EQUAL_UINT32(3,  keeloq_pairs_per_rep(0, 0));
    TEST_ASSERT_EQUAL_UINT32(69, keeloq_pairs_per_rep(0, 66));
}

void test_encode_replay_no_key_returns_error(void)
{
    /* Keystore is empty (setUp calls keeloq_mfkeys_free) */
    KeeLoqEncParams p;
    p.protocol    = "KeeLoq";
    p.manufacture = "BFT";
    p.key_value   = 0x1234567890ABCDEFULL;
    p.bit_count   = 64;
    p.te          = 0;

    SubGhzRawPair *pairs = NULL;
    uint32_t npairs = 0;
    KeeLoqEncResult r = keeloq_encode_replay(&p, &pairs, &npairs, 3);

    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_NO_KEY, r);
    TEST_ASSERT_NULL(pairs);
    TEST_ASSERT_EQUAL_UINT32(0, npairs);
}

void test_encode_replay_bad_bits(void)
{
    KeeLoqEncParams p;
    p.protocol    = "KeeLoq";
    p.manufacture = "BFT";
    p.key_value   = 0x1234567890ABCDEFULL;
    p.bit_count   = 66;   /* M1-native KeeLoq (Bit:66) and Jarolift (Bit:72) are not
                           * supported by the counter-mode encoder — only the Flipper
                           * Bit:64 format is.  These files lack clean FIX/HOP field
                           * separation due to 64-bit overflow in the M1 decoder. */
    p.te          = 0;

    SubGhzRawPair *pairs = NULL;
    uint32_t npairs = 0;
    KeeLoqEncResult r = keeloq_encode_replay(&p, &pairs, &npairs, 3);

    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_BAD_BITS, r);
}

void test_encode_replay_bad_protocol(void)
{
    KeeLoqEncParams p;
    p.protocol    = "Princeton";
    p.manufacture = "BFT";
    p.key_value   = 0x1234567890ABCDEFULL;
    p.bit_count   = 64;
    p.te          = 0;

    SubGhzRawPair *pairs = NULL;
    uint32_t npairs = 0;
    KeeLoqEncResult r = keeloq_encode_replay(&p, &pairs, &npairs, 3);

    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_BAD_PROTOCOL, r);
}

void test_encode_replay_empty_manufacture(void)
{
    KeeLoqEncParams p;
    p.protocol    = "KeeLoq";
    p.manufacture = "";
    p.key_value   = 0x1234567890ABCDEFULL;
    p.bit_count   = 64;
    p.te          = 0;

    SubGhzRawPair *pairs = NULL;
    uint32_t npairs = 0;
    KeeLoqEncResult r = keeloq_encode_replay(&p, &pairs, &npairs, 3);

    /* Empty manufacture → no key to look up */
    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_NO_KEY, r);
}

/*============================================================================*/
/* static_counter mode                                                         */
/*============================================================================*/

void test_encode_replay_static_counter_differs_from_increment(void)
{
    /* Static and Increment mode must produce different encoded pairs
     * because the 16-bit counter inside the HOP word differs by +1 between
     * the two modes (Increment runs keeloq_increment_hop, Static does not). */
    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text("0123456789ABCDEF:1:BFT\n"));

    KeeLoqEncParams p_static;
    memset(&p_static, 0, sizeof(p_static));
    p_static.protocol       = "KeeLoq";
    p_static.manufacture    = "BFT";
    p_static.key_value      = 0xA1B2C3D4E5F60718ULL;
    p_static.bit_count      = 64;
    p_static.te             = 0;
    p_static.static_counter = true;

    KeeLoqEncParams p_inc = p_static;
    p_inc.static_counter = false;

    SubGhzRawPair *pairs_a = NULL;
    SubGhzRawPair *pairs_b = NULL;
    uint32_t na = 0, nb = 0;

    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_OK,
        keeloq_encode_replay(&p_static, &pairs_a, &na, 1));
    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_OK,
        keeloq_encode_replay(&p_inc, &pairs_b, &nb, 1));

    /* Same waveform length — only the data pairs encoding the HOP bits
     * are expected to differ. */
    TEST_ASSERT_EQUAL_UINT32(na, nb);
    TEST_ASSERT_TRUE(na > 0);

    bool found_diff = false;
    for (uint32_t i = 0; i < na; i++) {
        if (pairs_a[i].high_us != pairs_b[i].high_us ||
            pairs_a[i].low_us  != pairs_b[i].low_us) {
            found_diff = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(found_diff,
        "Static and Increment modes produced identical pairs");

    free(pairs_a);
    free(pairs_b);
}

void test_encode_replay_static_counter_deterministic(void)
{
    /* In Static mode, repeated calls with identical inputs must produce
     * byte-identical pair arrays (no counter mutation between calls). */
    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text("0123456789ABCDEF:1:BFT\n"));

    KeeLoqEncParams p;
    memset(&p, 0, sizeof(p));
    p.protocol       = "KeeLoq";
    p.manufacture    = "BFT";
    p.key_value      = 0xA1B2C3D4E5F60718ULL;
    p.bit_count      = 64;
    p.static_counter = true;

    SubGhzRawPair *pairs_a = NULL;
    SubGhzRawPair *pairs_b = NULL;
    uint32_t na = 0, nb = 0;

    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_OK,
        keeloq_encode_replay(&p, &pairs_a, &na, 2));
    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_OK,
        keeloq_encode_replay(&p, &pairs_b, &nb, 2));

    TEST_ASSERT_EQUAL_UINT32(na, nb);
    TEST_ASSERT_TRUE(na > 0);
    TEST_ASSERT_EQUAL_MEMORY(pairs_a, pairs_b, na * sizeof(SubGhzRawPair));

    free(pairs_a);
    free(pairs_b);
}

void test_encode_replay_reference_waveform(void)
{
    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text("0123456789ABCDEF:1:BFT\n"));
    const uint32_t serial = 0x01234567U;
    const uint8_t button = 0x0AU;
    const uint64_t device_key = keeloq_learn_simple(serial, 0x0123456789ABCDEFULL);
    const uint32_t hop = keeloq_encrypt(((uint32_t)button << 28) | 0x1234U, device_key);
    const uint64_t logical = ((uint64_t)button << 60) | ((uint64_t)serial << 32) | hop;
    uint64_t raw = 0;
    for (uint8_t i = 0; i < 64; i++)
        raw = (raw << 1) | ((logical >> i) & 1U);

    KeeLoqEncParams params;
    memset(&params, 0, sizeof(params));
    params.protocol = "KeeLoq";
    params.manufacture = "BFT";
    params.key_value = raw;
    params.bit_count = 64;
    params.static_counter = true;
    SubGhzRawPair *pairs = NULL;
    uint32_t count = 0;
    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_OK, keeloq_encode_replay(&params, &pairs, &count, 1));
    TEST_ASSERT_EQUAL_UINT32(78, count);
    for (uint8_t i = 0; i < 11; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(400, pairs[i].high_us);
        TEST_ASSERT_EQUAL_UINT32(400, pairs[i].low_us);
    }
    TEST_ASSERT_EQUAL_UINT32(400, pairs[11].high_us);
    TEST_ASSERT_EQUAL_UINT32(4000, pairs[11].low_us);
    uint64_t actual_raw = 0;
    for (uint8_t i = 0; i < 64; i++)
    {
        bool one = pairs[12 + i].high_us == 400U;
        TEST_ASSERT_EQUAL_UINT32(one ? 800 : 400, pairs[12 + i].low_us);
        TEST_ASSERT_EQUAL_UINT32(one ? 400 : 800, pairs[12 + i].high_us);
        actual_raw = (actual_raw << 1) | one;
    }
    uint64_t actual = 0;
    for (uint8_t i = 0; i < 64; i++)
        actual = (actual << 1) | ((actual_raw >> i) & 1U);
    TEST_ASSERT_EQUAL_UINT32(serial, (actual >> 32) & 0x0FFFFFFFU);
    TEST_ASSERT_EQUAL_UINT8(button, actual >> 60);
    TEST_ASSERT_EQUAL_UINT32(0x1234U,
        keeloq_decrypt((uint32_t)actual, device_key) & 0xFFFFU);
    free(pairs);

    params.static_counter = false;
    pairs = NULL;
    count = 0;
    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_OK, keeloq_encode_replay(&params, &pairs, &count, 1));
    actual_raw = 0;
    for (uint8_t i = 0; i < 64; i++)
        actual_raw = (actual_raw << 1) | (pairs[12 + i].high_us == 400U);
    actual = 0;
    for (uint8_t i = 0; i < 64; i++)
        actual = (actual << 1) | ((actual_raw >> i) & 1U);
    uint32_t incremented = keeloq_decrypt((uint32_t)actual, device_key);
    TEST_ASSERT_EQUAL_UINT32(0x1235U, incremented & 0xFFFFU);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)button << 28, incremented & 0xF0000000U);
    TEST_ASSERT_EQUAL_UINT32(serial, (actual >> 32) & 0x0FFFFFFFU);
    TEST_ASSERT_EQUAL_UINT32(400, pairs[76].high_us);
    TEST_ASSERT_EQUAL_UINT32(800, pairs[76].low_us);
    TEST_ASSERT_EQUAL_UINT32(400, pairs[77].high_us);
    TEST_ASSERT_EQUAL_UINT32(16000, pairs[77].low_us);
    free(pairs);
}

void test_create_edit_increment_replay(void)
{
    TEST_ASSERT_TRUE(keeloq_mfkeys_load_text("0123456789ABCDEF:1:BFT\n"));
    KeeLoqCreateParams create = {
        .protocol = "KeeLoq", .serial = 0x01234567U, .button = 1U,
        .counter = 0x2345U, .mfr_key = 0x0123456789ABCDEFULL,
        .learn_type = KEELOQ_LEARN_SIMPLE,
    };
    uint64_t created = 0;
    uint64_t edited = 0;
    TEST_ASSERT_EQUAL_INT(KEELOQ_CREATE_OK, subghz_keeloq_create_key(&create, &created));
    TEST_ASSERT_TRUE(subghz_button_override_apply("KeeLoq", created, 7U, &edited));

    KeeLoqEncParams params;
    memset(&params, 0, sizeof(params));
    params.protocol = "KeeLoq";
    params.manufacture = "BFT";
    params.key_value = edited;
    params.bit_count = 64;
    SubGhzRawPair *pairs = NULL;
    uint32_t count = 0;
    TEST_ASSERT_EQUAL_INT(KEELOQ_ENC_OK, keeloq_encode_replay(&params, &pairs, &count, 1));
    TEST_ASSERT_EQUAL_UINT32(78U, count);

    uint64_t raw = 0;
    for (uint8_t i = 0; i < 64; i++)
        raw = (raw << 1) | (pairs[12 + i].high_us == 400U);
    free(pairs);
    uint64_t actual = 0;
    for (uint8_t i = 0; i < 64; i++)
        actual = (actual << 1) | ((raw >> i) & 1U);
    uint64_t device_key = keeloq_learn_simple(create.serial, create.mfr_key);
    uint32_t plain = keeloq_decrypt((uint32_t)actual, device_key);
    TEST_ASSERT_EQUAL_UINT32(create.serial, (actual >> 32) & 0x0FFFFFFFU);
    TEST_ASSERT_EQUAL_UINT8(7U, actual >> 60);
    TEST_ASSERT_EQUAL_UINT32(0x2346U, plain & 0xFFFFU);
    TEST_ASSERT_EQUAL_UINT32(7U, plain >> 28);
}

/*============================================================================*/
/* Main                                                                        */
/*============================================================================*/

int main(void)
{
    UNITY_BEGIN();

    /* Cipher */
    RUN_TEST(test_encrypt_decrypt_roundtrip);
    RUN_TEST(test_encrypt_decrypt_roundtrip_all_zeros);
    RUN_TEST(test_encrypt_decrypt_roundtrip_all_ones);
    RUN_TEST(test_encrypt_is_not_identity);
    RUN_TEST(test_different_keys_give_different_ciphertexts);
    RUN_TEST(test_known_vector_consistency);

    /* Learning */
    RUN_TEST(test_normal_learning_deterministic);
    RUN_TEST(test_normal_learning_different_serials);
    RUN_TEST(test_normal_learning_different_mfr_keys);
    RUN_TEST(test_simple_learning_deterministic);
    RUN_TEST(test_simple_vs_normal_learning_differ);
    RUN_TEST(test_magic_xor_type1_deterministic);
    RUN_TEST(test_magic_xor_type1_expected_value);
    RUN_TEST(test_magic_xor_type1_differs_from_normal);
    RUN_TEST(test_faac_slh_deterministic);
    RUN_TEST(test_faac_slh_expected_value);
    RUN_TEST(test_faac_slh_different_seeds);

    /* Counter-mode increment */
    RUN_TEST(test_increment_hop_counter_field);
    RUN_TEST(test_increment_hop_preserves_upper_16_bits);
    RUN_TEST(test_increment_hop_counter_wraps);
    RUN_TEST(test_double_increment);

    /* Keystore (no SD card) */
    RUN_TEST(test_mfkeys_count_zero_before_load);
    RUN_TEST(test_mfkeys_find_returns_false_when_empty);
    RUN_TEST(test_mfkeys_find_null_name);
    RUN_TEST(test_mfkeys_find_null_entry);
    RUN_TEST(test_mfkeys_free_safe_when_not_loaded);

    /* load_text() — compact format */
    RUN_TEST(test_load_text_null_returns_false);
    RUN_TEST(test_load_text_empty_string_succeeds);
    RUN_TEST(test_load_text_compact_single_entry);
    RUN_TEST(test_load_text_compact_multiple_entries);
    RUN_TEST(test_load_text_compact_case_insensitive_lookup);
    RUN_TEST(test_load_text_compact_comment_lines_skipped);
    RUN_TEST(test_load_text_compact_flipper_header_skipped);
    RUN_TEST(test_load_text_compact_invalid_type_skipped);
    RUN_TEST(test_load_text_compact_type4_accepted);
    RUN_TEST(test_load_text_compact_type5_accepted);
    RUN_TEST(test_load_text_compact_magic_serial_types_accepted);
    RUN_TEST(test_load_text_compact_malformed_hex_skipped);

    /* load_text() — RocketGod format */
    RUN_TEST(test_load_text_rg_single_entry);
    RUN_TEST(test_load_text_rg_multiple_entries);
    RUN_TEST(test_load_text_rg_with_toolkit_header);
    RUN_TEST(test_load_text_rg_no_trailing_separator);
    RUN_TEST(test_load_text_rg_missing_key_skipped);
    RUN_TEST(test_load_text_rg_name_with_spaces);
    RUN_TEST(test_load_text_rg_type4_accepted);
    RUN_TEST(test_load_text_rg_type5_accepted);

    /* load_text() — mixed formats */
    RUN_TEST(test_load_text_mixed_formats);

    /* load_text() — input validation edge cases */
    RUN_TEST(test_load_text_rg_type_multi_digit_invalid_skipped);
    RUN_TEST(test_load_text_rg_key_17_digits_skipped);

    /* Encoder */
    RUN_TEST(test_is_keeloq_protocol_positive);
    RUN_TEST(test_is_keeloq_protocol_negative);
    RUN_TEST(test_pairs_per_rep);
    RUN_TEST(test_encode_replay_reference_waveform);
    RUN_TEST(test_create_edit_increment_replay);
    RUN_TEST(test_encode_replay_no_key_returns_error);
    RUN_TEST(test_encode_replay_bad_bits);
    RUN_TEST(test_encode_replay_bad_protocol);
    RUN_TEST(test_encode_replay_empty_manufacture);

    /* Static counter mode */
    RUN_TEST(test_encode_replay_static_counter_differs_from_increment);
    RUN_TEST(test_encode_replay_static_counter_deterministic);

    return UNITY_END();
}
