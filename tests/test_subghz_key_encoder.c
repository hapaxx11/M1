/* See COPYING.txt for license details. */

/*
 * test_subghz_key_encoder.c
 *
 * Unit tests for subghz_key_encoder — the KEY→RAW OOK PWM encoding
 * engine extracted from sub_ghz_replay_flipper_file().
 *
 * Tests cover:
 *   - Registry-based timing resolution (Princeton, CAME, etc.)
 *   - Legacy strstr() fallback paths
 *   - Rolling-code / weather / TPMS rejection
 *   - PWM bit encoding correctness (1:3 and 1:2 ratios)
 *   - TE override behaviour
 *   - Bit ordering (MSB first)
 *   - Sync gap generation
 *   - Multi-repetition output
 *   - Edge cases: zero bits, overflow, 64-bit clamp
 *
 * Build:
 *   cmake -B build-tests -S tests && cmake --build build-tests
 *   ctest --test-dir build-tests --output-on-failure
 */

#include <string.h>
#include "unity.h"
#include "subghz_key_encoder.h"
#include "subghz_proto_pirate.h"
#include "subghz_mitsubishi_v1.h"
#include "subghz_renault_v1_arf.h"
#include "subghz_bmw_v3.h"
#include "subghz_audi_v3.h"
#include "subghz_bmw_cas3.h"
#include "subghz_suzuki_ts002.h"

void setUp(void) {}
void tearDown(void) {}

/* Helper — make a key params struct */
static SubGhzKeyParams make_params(const char *proto, uint64_t key,
                                    uint32_t bits, uint32_t te)
{
    SubGhzKeyParams p;
    memset(&p, 0, sizeof(p));
    strncpy(p.protocol, proto, sizeof(p.protocol) - 1);
    p.key_value = key;
    p.bit_count = bits;
    p.te        = te;
    return p;
}

/* ===================================================================
 * Timing resolution — registry-based
 * =================================================================== */

void test_timing_princeton_registry(void)
{
    SubGhzKeyParams params = make_params("Princeton", 0, 24, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);

    /* Princeton registry: te_short=370, te_long=1140 */
    TEST_ASSERT_EQUAL_UINT32(370, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(1140, timing.te_long);
    TEST_ASSERT_EQUAL_UINT32(370 * 30, timing.gap_low);
}

void test_timing_came_registry(void)
{
    SubGhzKeyParams params = make_params("CAME", 0, 12, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);

    /* CAME: te_short=320, te_long=640 (1:2 ratio) */
    TEST_ASSERT_EQUAL_UINT32(320, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(640, timing.te_long);
}

void test_timing_te_override(void)
{
    /* Override TE=400 for Princeton (registry te_short=370, te_long=1140) */
    SubGhzKeyParams params = make_params("Princeton", 0, 24, 400);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);

    TEST_ASSERT_EQUAL_UINT32(400, timing.te_short);
    /* te_long = te_override * registry_te_long / registry_te_short
     *         = 400 * 1140 / 370 = 1232 (integer division) */
    TEST_ASSERT_EQUAL_UINT32(1232, timing.te_long);
    TEST_ASSERT_EQUAL_UINT32(400 * 30, timing.gap_low);
}

/* ===================================================================
 * Timing resolution — legacy fallback
 * =================================================================== */

void test_timing_gate_tx_fallback(void)
{
    /* Gate_TX should hit registry first, but if protocol name is
     * "GateTX_Custom" (not in registry), falls to strstr("Gate") */
    SubGhzKeyParams params = make_params("GateTX_Custom", 0, 24, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);

    /* strstr("Gate") → 1:3 ratio, default TE=350 */
    TEST_ASSERT_EQUAL_UINT32(350, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(1050, timing.te_long);
}

void test_timing_nice_fallback(void)
{
    SubGhzKeyParams params = make_params("Nice_Custom", 0, 12, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);

    /* strstr("Nice") → 1:2 ratio, default TE=320 */
    TEST_ASSERT_EQUAL_UINT32(320, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(640, timing.te_long);
    TEST_ASSERT_EQUAL_UINT32(320 * 36, timing.gap_low);
}

/* ===================================================================
 * Timing resolution — rejection
 * =================================================================== */

void test_timing_dynamic_rejected(void)
{
    SubGhzKeyParams params = make_params("KeeLoq", 0, 66, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_timing_weather_rejected(void)
{
    /* Acurite_592TXR is a weather protocol */
    SubGhzKeyParams params = make_params("Acurite_592TXR", 0, 56, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_timing_unknown_rejected(void)
{
    /* Unknown protocol with no TE should still be rejected */
    SubGhzKeyParams params = make_params("TotallyUnknownProtocol", 0, 24, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_UNSUPPORTED, ret);
}

void test_timing_isuzu_static_key_resolved(void)
{
    SubGhzKeyParams params = make_params("Isuzu Static", 0, 64, 0);
    SubGhzKeyTiming timing;
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Renault 1-Button", 0, 72, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Kia Mobis", 0, 72, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Kia Denso", 0, 112, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Kia Forte", 0, 88, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("GM RFA", 0, 84, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Subaru V2", 0, 128, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("BMW FZV", 0, 64, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Nissan V0", 0, 64, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Isuzu Rolling", 0, 105, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Opel V0", 0, 64, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Chevrolet V0", 0, 96, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Honda V5", 0, 135, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Opel V1", 0, 93, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Nidec RKE", 0, 64, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Renault V2", 0, 82, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("VAG Polo", 0, 80, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Fiat Ducato V0", 0, 71, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Honda V4", 0, 51, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Honda V7", 0, 88, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Honda V9", 0, 136, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("HondaV2&V3", 0, 120, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Continental RKE", 0, 64, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Honda V10", 0, 96, 0);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Renault/xHorse V4", 0, 88, 125);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Volvo S40", 0, 64, 300);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Lexus UX", 0, 256, 348);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("LDV V0", 0, 128, 250);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
    params = make_params("Lexus V0", 0, 224, 350);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC,
        subghz_key_resolve_timing(&params, &timing));
}

void test_timing_unknown_with_te_fallback(void)
{
    /* Unknown protocol BUT .sub file provides TE — should use generic 1:3 */
    SubGhzKeyParams params = make_params("TotallyUnknownProtocol", 0, 24, 400);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);

    TEST_ASSERT_EQUAL_UINT32(400, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(1200, timing.te_long);   /* 400 * 3 */
    TEST_ASSERT_EQUAL_UINT32(12000, timing.gap_low);   /* 400 * 30 */
}

void test_timing_case_insensitive_registry(void)
{
    /* "princeton" (lowercase) should resolve via case-insensitive registry lookup */
    SubGhzKeyParams params = make_params("princeton", 0, 24, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);
    TEST_ASSERT_EQUAL_UINT32(370, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(1140, timing.te_long);
}

void test_timing_null_params(void)
{
    SubGhzKeyTiming timing;
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_UNSUPPORTED,
        subghz_key_resolve_timing(NULL, &timing));
}

/* ===================================================================
 * Encoding — Princeton 24-bit (1:3 ratio)
 * =================================================================== */

void test_encode_princeton_bit_pattern(void)
{
    /* Key 0xAA = 10101010 in 8 bits.
     * At 1:3 ratio (te=350):
     *   Bit 1 → HIGH=1050, LOW=350
     *   Bit 0 → HIGH=350,  LOW=1050
     */
    SubGhzKeyParams params = make_params("Princeton", 0xAA, 8, 0);
    SubGhzKeyTiming timing = { .te_short = 350, .te_long = 1050, .gap_low = 10500 };

    SubGhzRawPair out[20];
    uint32_t count = subghz_key_encode(&params, &timing, out, 20, 1);

    /* 8 data pairs + 1 sync = 9 */
    TEST_ASSERT_EQUAL_UINT32(9, count);

    /* Check alternating pattern (MSB first): 1,0,1,0,1,0,1,0 */
    for (int i = 0; i < 8; i++)
    {
        if (i % 2 == 0)
        {
            /* Bit 1 */
            TEST_ASSERT_EQUAL_UINT32(1050, out[i].high_us);
            TEST_ASSERT_EQUAL_UINT32(350,  out[i].low_us);
        }
        else
        {
            /* Bit 0 */
            TEST_ASSERT_EQUAL_UINT32(350,  out[i].high_us);
            TEST_ASSERT_EQUAL_UINT32(1050, out[i].low_us);
        }
    }

    /* Sync gap */
    TEST_ASSERT_EQUAL_UINT32(350,   out[8].high_us);
    TEST_ASSERT_EQUAL_UINT32(10500, out[8].low_us);
}

void test_encode_all_ones(void)
{
    /* 0xFF in 8 bits — all bits 1 */
    SubGhzKeyParams params = make_params("Princeton", 0xFF, 8, 0);
    SubGhzKeyTiming timing = { .te_short = 350, .te_long = 1050, .gap_low = 10500 };

    SubGhzRawPair out[20];
    uint32_t count = subghz_key_encode(&params, &timing, out, 20, 1);
    TEST_ASSERT_EQUAL_UINT32(9, count);

    for (int i = 0; i < 8; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(1050, out[i].high_us);
        TEST_ASSERT_EQUAL_UINT32(350,  out[i].low_us);
    }
}

void test_encode_all_zeros(void)
{
    /* 0x00 in 8 bits — all bits 0 */
    SubGhzKeyParams params = make_params("Princeton", 0x00, 8, 0);
    SubGhzKeyTiming timing = { .te_short = 350, .te_long = 1050, .gap_low = 10500 };

    SubGhzRawPair out[20];
    uint32_t count = subghz_key_encode(&params, &timing, out, 20, 1);
    TEST_ASSERT_EQUAL_UINT32(9, count);

    for (int i = 0; i < 8; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(350,  out[i].high_us);
        TEST_ASSERT_EQUAL_UINT32(1050, out[i].low_us);
    }
}

/* ===================================================================
 * Encoding — CAME 12-bit (1:2 ratio)
 * =================================================================== */

void test_encode_came_12bit(void)
{
    /* Key 0xFFF in 12 bits, all ones */
    SubGhzKeyParams params = make_params("CAME", 0xFFF, 12, 0);
    SubGhzKeyTiming timing = { .te_short = 320, .te_long = 640, .gap_low = 11520 };

    SubGhzRawPair out[20];
    uint32_t count = subghz_key_encode(&params, &timing, out, 20, 1);

    /* 12 data + 1 sync = 13 */
    TEST_ASSERT_EQUAL_UINT32(13, count);

    /* All 1s: long HIGH, short LOW */
    for (int i = 0; i < 12; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(640, out[i].high_us);
        TEST_ASSERT_EQUAL_UINT32(320, out[i].low_us);
    }
}

/* ===================================================================
 * Adaptive low-TE repetition calculation
 * =================================================================== */

void test_low_te_calc_reps_te128(void)
{
    /* TE=128 is the canonical low-TE Princeton case.
     * Formula: ceil(3 * 370 / 128) = ceil(1110 / 128) = ceil(8.67) = 9 */
    TEST_ASSERT_EQUAL_UINT8(9, subghz_low_te_calc_reps(128));
}

void test_low_te_calc_reps_te370_returns_default(void)
{
    /* TE=370 is the normal Princeton default: formula gives ceil(3*370/370)=3 */
    TEST_ASSERT_EQUAL_UINT8(3, subghz_low_te_calc_reps(370));
}

void test_low_te_calc_reps_te250_boundary(void)
{
    /* TE=250 is at the boundary — still below the 250 threshold so formula applies.
     * ceil(3 * 370 / 250) = ceil(1110 / 250) = ceil(4.44) = 5 */
    TEST_ASSERT_EQUAL_UINT8(5, subghz_low_te_calc_reps(249));
    /* TE=250 itself is at the cutoff — returns default 3 */
    TEST_ASSERT_EQUAL_UINT8(3, subghz_low_te_calc_reps(250));
}

void test_low_te_calc_reps_very_small_te_clamped(void)
{
    /* Very small TE (e.g. TE=50) would give ceil(3*370/50)=23, clamped to 12 */
    TEST_ASSERT_EQUAL_UINT8(12, subghz_low_te_calc_reps(50));
}

void test_low_te_calc_reps_zero_returns_default(void)
{
    /* TE=0 is invalid — returns default 3 */
    TEST_ASSERT_EQUAL_UINT8(3, subghz_low_te_calc_reps(0));
}

/* ===================================================================
 * Encoding — multiple repetitions
 * =================================================================== */

void test_encode_3_repetitions(void)
{
    SubGhzKeyParams params = make_params("Princeton", 0x5, 4, 0);
    SubGhzKeyTiming timing = { .te_short = 350, .te_long = 1050, .gap_low = 10500 };

    SubGhzRawPair out[100];
    uint32_t count = subghz_key_encode(&params, &timing, out, 100, 3);

    /* 3 reps × (4 data + 1 sync) = 15 */
    TEST_ASSERT_EQUAL_UINT32(15, count);

    /* Each repetition should be identical */
    for (int rep = 0; rep < 3; rep++)
    {
        int base = rep * 5;
        /* 0x5 = 0101 in 4 bits */
        /* Bit 0 */
        TEST_ASSERT_EQUAL_UINT32(350,  out[base + 0].high_us);
        /* Bit 1 */
        TEST_ASSERT_EQUAL_UINT32(1050, out[base + 1].high_us);
        /* Bit 0 */
        TEST_ASSERT_EQUAL_UINT32(350,  out[base + 2].high_us);
        /* Bit 1 */
        TEST_ASSERT_EQUAL_UINT32(1050, out[base + 3].high_us);
        /* Sync */
        TEST_ASSERT_EQUAL_UINT32(350,   out[base + 4].high_us);
        TEST_ASSERT_EQUAL_UINT32(10500, out[base + 4].low_us);
    }
}

void test_encode_9_repetitions_low_te(void)
{
    /* TE=128: low-TE Princeton needs 9 reps per DMA burst for reliable TX.
     * Verify the encoder correctly produces 9 identical repetitions. */
    SubGhzKeyParams params = make_params("Princeton", 0x5, 4, 0);
    SubGhzKeyTiming timing = { .te_short = 128, .te_long = 394, .gap_low = 3840 };

    SubGhzRawPair out[50];
    uint32_t count = subghz_key_encode(&params, &timing, out, 50, 9);

    /* 9 reps × (4 data + 1 sync) = 45 */
    TEST_ASSERT_EQUAL_UINT32(45, count);

    /* Verify each repetition is structurally correct */
    for (int rep = 0; rep < 9; rep++)
    {
        int base = rep * 5;
        /* 0x5 = 0101: bit0=HIGH short, bit1=HIGH long */
        TEST_ASSERT_EQUAL_UINT32(128, out[base + 0].high_us);
        TEST_ASSERT_EQUAL_UINT32(394, out[base + 1].high_us);
        TEST_ASSERT_EQUAL_UINT32(128, out[base + 2].high_us);
        TEST_ASSERT_EQUAL_UINT32(394, out[base + 3].high_us);
        /* Sync gap */
        TEST_ASSERT_EQUAL_UINT32(128,  out[base + 4].high_us);
        TEST_ASSERT_EQUAL_UINT32(3840, out[base + 4].low_us);
    }
}

/* ===================================================================
 * Edge cases
 * =================================================================== */

void test_encode_zero_bits_returns_zero(void)
{
    SubGhzKeyParams params = make_params("Princeton", 0, 0, 0);
    SubGhzKeyTiming timing = { .te_short = 350, .te_long = 1050, .gap_low = 10500 };

    SubGhzRawPair out[10];
    uint32_t count = subghz_key_encode(&params, &timing, out, 10, 1);
    TEST_ASSERT_EQUAL_UINT32(0, count);
}

void test_encode_overflow_returns_zero(void)
{
    SubGhzKeyParams params = make_params("Princeton", 0xFFFFFF, 24, 0);
    SubGhzKeyTiming timing = { .te_short = 350, .te_long = 1050, .gap_low = 10500 };

    /* Buffer too small: 24 data + 1 sync = 25, but only 10 slots */
    SubGhzRawPair out[10];
    uint32_t count = subghz_key_encode(&params, &timing, out, 10, 1);
    TEST_ASSERT_EQUAL_UINT32(0, count);
}

void test_encode_65_bit_clamped_to_64(void)
{
    SubGhzKeyParams params = make_params("Princeton", 0xFFFFFFFFFFFFFFFFULL, 65, 0);
    SubGhzKeyTiming timing = { .te_short = 350, .te_long = 1050, .gap_low = 10500 };

    /* 65 bits → clamped to 64 → 64 data + 1 sync = 65 pairs */
    SubGhzRawPair out[70];
    uint32_t count = subghz_key_encode(&params, &timing, out, 70, 1);
    TEST_ASSERT_EQUAL_UINT32(65, count);
}

void test_encode_null_params_returns_zero(void)
{
    SubGhzKeyTiming timing = { .te_short = 350, .te_long = 1050, .gap_low = 10500 };
    SubGhzRawPair out[10];

    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_encode(NULL, &timing, out, 10, 1));
}

void test_encode_msb_first(void)
{
    /* 0b1100 in 4 bits → MSB first: bit3=1, bit2=1, bit1=0, bit0=0 */
    SubGhzKeyParams params = make_params("Princeton", 0xC, 4, 0);
    SubGhzKeyTiming timing = { .te_short = 350, .te_long = 1050, .gap_low = 10500 };

    SubGhzRawPair out[10];
    subghz_key_encode(&params, &timing, out, 10, 1);

    /* Bit 3 (MSB) = 1 → long HIGH */
    TEST_ASSERT_EQUAL_UINT32(1050, out[0].high_us);
    /* Bit 2 = 1 → long HIGH */
    TEST_ASSERT_EQUAL_UINT32(1050, out[1].high_us);
    /* Bit 1 = 0 → short HIGH */
    TEST_ASSERT_EQUAL_UINT32(350,  out[2].high_us);
    /* Bit 0 (LSB) = 0 → short HIGH */
    TEST_ASSERT_EQUAL_UINT32(350,  out[3].high_us);
}

/* ===================================================================
 * Magellan custom encoder
 * =================================================================== */

void test_magellan_has_custom_encoder(void)
{
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder("Magellan"));
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder("magellan"));   /* case-insensitive */
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder("MAGELLAN"));
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder("Hitag2"));
    TEST_ASSERT_FALSE(subghz_key_has_custom_encoder("Princeton"));
    TEST_ASSERT_FALSE(subghz_key_has_custom_encoder(NULL));
}

void test_bmw_fzv_nissan_v0_custom_encoder_selection(void)
{
    SubGhzKeyParams params = make_params("BMW FZV", 0x30341026DDF240AFULL, 64, 0);
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder(params.protocol));
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(4, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 4));
    params = make_params("Nissan V0", 0xC6ABCDEF01230955ULL, 64, 0);
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder(params.protocol));
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(3, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 3));
    params = make_params("Lexus UX", 0xBD58A18FC3D03C6FULL, 256, 348);
    params.key2 = 0x9DCE65C443419258ULL;
    params.key2_present = true;
    params.serial = 0xAFA69C8Bu;
    params.btn = 2u;
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder(params.protocol));
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(4, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 4));
    params = make_params("Lexus V0", 0xA1B2C3D4E5F60718ULL, 224, 350);
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder(params.protocol));
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("HondaV2&V3", 0x1234562ADEADBEEFULL, 148, 96);
    params.key2 = 0x10000417EULL;
    params.key2_present = true;
    params.btn = 0x40;
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder(params.protocol));
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params.bit_count = 120;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("RojaFlex-Remote", 0, 88, 100);
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder(params.protocol));
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    params = make_params("Elero", 0, 240, 13);
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder(params.protocol));
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Somfy-IOHC", 0, 152, 26);
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder(params.protocol));
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Opel V1", 0, 93, 120);
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder(params.protocol));
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Opel V0", 0x333885FA2FEA99A9ULL, 64, 830);
    TEST_ASSERT_TRUE(subghz_key_has_custom_encoder(params.protocol));
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params.bit_count = 66;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
}

void test_magellan_encode_structure(void)
{
    /* Verify Magellan waveform structure: header + start bit + 32 data bits + stop bit */
    SubGhzKeyParams params = make_params("Magellan", 0x77D1883F, 32, 0);

    SubGhzRawPair out[60];
    uint32_t count = subghz_key_encode_custom(&params, out, 60, 1);

    /* 1 header burst + 12 header toggles + 1 header end + 1 start bit + 32 data + 1 stop = 48 */
    TEST_ASSERT_EQUAL_UINT32(SUBGHZ_MAGELLAN_PAIRS_PER_REP, count);

    /* Header burst: 800µs HIGH + 200µs LOW */
    TEST_ASSERT_EQUAL_UINT32(800, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(200, out[0].low_us);

    /* Header toggle pairs (indices 1-12): 200µs HIGH + 200µs LOW */
    for (int i = 1; i <= 12; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(200, out[i].high_us);
        TEST_ASSERT_EQUAL_UINT32(200, out[i].low_us);
    }

    /* Header end (index 13): 200µs HIGH + 400µs LOW */
    TEST_ASSERT_EQUAL_UINT32(200, out[13].high_us);
    TEST_ASSERT_EQUAL_UINT32(400, out[13].low_us);

    /* Start bit (index 14): 1200µs HIGH + 400µs LOW */
    TEST_ASSERT_EQUAL_UINT32(1200, out[14].high_us);
    TEST_ASSERT_EQUAL_UINT32(400,  out[14].low_us);

    /* Data starts at index 15, ends at 46 (32 bits) */

    /* Stop bit (index 47): 200µs HIGH + 40000µs LOW */
    TEST_ASSERT_EQUAL_UINT32(200,   out[47].high_us);
    TEST_ASSERT_EQUAL_UINT32(40000, out[47].low_us);
}

void test_magellan_encode_bit_polarity(void)
{
    /* Magellan uses INVERTED polarity:
     * Bit 1: SHORT HIGH (200) + LONG LOW (400)
     * Bit 0: LONG HIGH (400) + SHORT LOW (200) */
    SubGhzKeyParams params = make_params("Magellan", 0xA0000000ULL, 32, 0);

    SubGhzRawPair out[60];
    subghz_key_encode_custom(&params, out, 60, 1);

    /* Data starts at index 15 (after header + start bit)
     * 0xA0000000 = 1010 0000 0000 0000 0000 0000 0000 0000
     * First 4 bits: 1, 0, 1, 0 */

    /* Bit 31 (MSB) = 1 → SHORT HIGH + LONG LOW */
    TEST_ASSERT_EQUAL_UINT32(200, out[15].high_us);
    TEST_ASSERT_EQUAL_UINT32(400, out[15].low_us);

    /* Bit 30 = 0 → LONG HIGH + SHORT LOW */
    TEST_ASSERT_EQUAL_UINT32(400, out[16].high_us);
    TEST_ASSERT_EQUAL_UINT32(200, out[16].low_us);

    /* Bit 29 = 1 → SHORT HIGH + LONG LOW */
    TEST_ASSERT_EQUAL_UINT32(200, out[17].high_us);
    TEST_ASSERT_EQUAL_UINT32(400, out[17].low_us);

    /* Bit 28 = 0 → LONG HIGH + SHORT LOW */
    TEST_ASSERT_EQUAL_UINT32(400, out[18].high_us);
    TEST_ASSERT_EQUAL_UINT32(200, out[18].low_us);
}

void test_magellan_encode_repetitions(void)
{
    SubGhzKeyParams params = make_params("Magellan", 0x12345678, 32, 0);

    SubGhzRawPair out[200];
    uint32_t count = subghz_key_encode_custom(&params, out, 200, 3);

    /* 3 reps × 48 pairs = 144 */
    TEST_ASSERT_EQUAL_UINT32(144, count);

    /* Each repetition should start with the same header burst */
    TEST_ASSERT_EQUAL_UINT32(800, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(800, out[48].high_us);
    TEST_ASSERT_EQUAL_UINT32(800, out[96].high_us);

    /* Each repetition should end with the stop bit */
    TEST_ASSERT_EQUAL_UINT32(40000, out[47].low_us);
    TEST_ASSERT_EQUAL_UINT32(40000, out[95].low_us);
    TEST_ASSERT_EQUAL_UINT32(40000, out[143].low_us);
}

void test_magellan_encode_gulf_star_door_alarm_1(void)
{
    /* Real signal from Gulf Star Marina issue #188:
     * Door Alarm 1: Key: 00 00 00 00 47 AE 88 40
     * → key_value = 0x47AE8840, bit_count = 32 */
    SubGhzKeyParams params = make_params("Magellan", 0x47AE8840ULL, 32, 0);

    SubGhzRawPair out[60];
    uint32_t count = subghz_key_encode_custom(&params, out, 60, 1);
    TEST_ASSERT_EQUAL_UINT32(48, count);

    /* Verify first few data bits: 0x47 = 0100 0111
     * Bit 31 = 0 → LONG HIGH + SHORT LOW
     * Bit 30 = 1 → SHORT HIGH + LONG LOW
     * Bit 29 = 0 → LONG HIGH + SHORT LOW
     * Bit 28 = 0 → LONG HIGH + SHORT LOW
     * Bit 27 = 0 → LONG HIGH + SHORT LOW
     * Bit 26 = 1 → SHORT HIGH + LONG LOW
     * Bit 25 = 1 → SHORT HIGH + LONG LOW
     * Bit 24 = 1 → SHORT HIGH + LONG LOW */
    TEST_ASSERT_EQUAL_UINT32(400, out[15].high_us);  /* bit 31 = 0 */
    TEST_ASSERT_EQUAL_UINT32(200, out[16].high_us);  /* bit 30 = 1 */
    TEST_ASSERT_EQUAL_UINT32(400, out[17].high_us);  /* bit 29 = 0 */
    TEST_ASSERT_EQUAL_UINT32(400, out[18].high_us);  /* bit 28 = 0 */
    TEST_ASSERT_EQUAL_UINT32(400, out[19].high_us);  /* bit 27 = 0 */
    TEST_ASSERT_EQUAL_UINT32(200, out[20].high_us);  /* bit 26 = 1 */
    TEST_ASSERT_EQUAL_UINT32(200, out[21].high_us);  /* bit 25 = 1 */
    TEST_ASSERT_EQUAL_UINT32(200, out[22].high_us);  /* bit 24 = 1 */
}

void test_magellan_wrong_bit_count_returns_zero(void)
{
    /* Magellan is fixed 32-bit; any other bit_count must return 0 */
    SubGhzKeyParams params = make_params("Magellan", 0x12345678ULL, 24, 0);
    SubGhzRawPair out[60];
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_encode_custom(&params, out, 60, 1));

    params.bit_count = 64;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_encode_custom(&params, out, 60, 1));

    params.bit_count = 0;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_encode_custom(&params, out, 60, 1));
}

void test_encode_custom_null_protocol_returns_zero(void)
{
    /* encode_custom with NULL protocol must return 0, not crash */
    SubGhzKeyParams params;
    memset(&params, 0, sizeof(params));
    params.key_value = 0x12345678ULL;
    params.bit_count = 32;
    /* protocol field is zero-initialised — simulate a NULL-protocol call */
    SubGhzRawPair out[60];
    uint32_t count = subghz_key_encode_custom(&params, out, 60, 1);
    /* Empty string protocol → no custom encoder found → 0 */
    TEST_ASSERT_EQUAL_UINT32(0, count);
}

void test_custom_required_pairs_magellan(void)
{
    SubGhzKeyParams params = make_params("Magellan", 0x12345678ULL, 32, 0);

    /* 1 rep = 48 pairs */
    TEST_ASSERT_EQUAL_UINT32(48, subghz_key_custom_required_pairs(&params, 1));
    /* 3 reps = 144 pairs */
    TEST_ASSERT_EQUAL_UINT32(144, subghz_key_custom_required_pairs(&params, 3));
}

void test_custom_required_pairs_wrong_bit_count(void)
{
    SubGhzKeyParams params = make_params("Magellan", 0x12345678ULL, 24, 0);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 3));
}

void test_custom_required_pairs_null_params(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(NULL, 3));
}

void test_custom_required_pairs_unknown_protocol(void)
{
    SubGhzKeyParams params = make_params("Princeton", 0x12345678ULL, 32, 0);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 3));
}

void test_kat_protocol_custom_encoder_selection(void)
{
    SubGhzKeyParams params = make_params("Cham_Code", 0x165, 9, 1000);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    params.bit_count = 40;
    TEST_ASSERT_FALSE(subghz_key_use_custom_encoder(&params));

    params = make_params("Cham_Tristate", 12345, 10, 1000);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    params.bit_count = 9;
    TEST_ASSERT_FALSE(subghz_key_use_custom_encoder(&params));

    params = make_params("PPA", 0x1234565, 28, 500);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    params = make_params("JLR V2", 0x123456789ABCDEF0ULL, 144, 63);
    params.extra[0] = 0x27;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));

    TEST_ASSERT_EQUAL_UINT8(3, subghz_key_custom_default_repetitions(&params));
    params = make_params("Proteco", 0xDF2396, 24, 440);
    TEST_ASSERT_EQUAL_UINT8(10, subghz_key_custom_default_repetitions(&params));
    params = make_params("Doorbell32", 1, 32, 515);
    TEST_ASSERT_EQUAL_UINT8(10, subghz_key_custom_default_repetitions(&params));
    params = make_params("KeyFinder2", 0x5A6, 11, 350);
    TEST_ASSERT_EQUAL_UINT8(5, subghz_key_custom_default_repetitions(&params));
    params = make_params("Telcoma/Cardin EDGE", 0xFF309FC0, 32, 1270);
    TEST_ASSERT_EQUAL_UINT8(6, subghz_key_custom_default_repetitions(&params));
    params = make_params("Urmet", 0, 144, 500);
    TEST_ASSERT_EQUAL_UINT8(5, subghz_key_custom_default_repetitions(&params));
    params = make_params("Nice FloR-S", 0x1724A7D9A522FULL, 52, 500);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(864, subghz_key_custom_required_pairs(&params, 1));
    params.bit_count = 72;
    TEST_ASSERT_EQUAL_UINT32(1184, subghz_key_custom_required_pairs(&params, 1));
    params.bit_count = 51;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Subaru V1", 0, 56, 122);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    params = make_params("Mitsubishi V0", 0, 96, 250);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    params.key2_present = true;
    TEST_ASSERT_EQUAL_UINT32(1455, subghz_key_custom_required_pairs(&params, 1));
    params.bit_count = 61;
    SubGhzKeyParams kia = params;
    strcpy(kia.protocol, "Kia V0");
    TEST_ASSERT_EQUAL_UINT32(subghz_proto_pirate_required_pairs(&kia, 3),
                             subghz_key_custom_required_pairs(&params, 3));
    params = make_params("Porsche Cayenne", 0, 64, 1680);
    params.cnt_present = true;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(552, subghz_key_custom_required_pairs(&params, 1));
    strcpy(params.protocol, "Porsche AG");
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    params = make_params("BMW", 0, 128, 62);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    params = make_params("BMW/Mini V3", 0, 64, 95);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    const uint8_t bmw_key[6] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55};
    params.key_value = subghz_bmw_v3_frame_for_counter(0x5A5A, 0x1A2B3C4D,
                                                        bmw_key, 0x70042, 0x08, NULL);
    memcpy(params.hitag2_key, bmw_key, 6);
    params.hitag2_key_present = true;
    params.hitag2_uid = 0x1A2B3C4D;
    params.hitag2_uid_present = true;
    params.hitag2_counter = 0x70042;
    params.hitag2_counter_present = true;
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Audi V3", 0x1A919AAC5013C800ULL, 96, 383);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params.key2 = SUBGHZ_AUDI_V3_BCM2_FLAG | 0x000001000522ULL;
    const uint8_t audi_key[16] = {
        0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
        0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F,
    };
    memcpy(params.audi_key, audi_key, 16);
    params.audi_key_present = true;
    params.audi_car_value = 0xDEADBEEF;
    params.audi_car_value_present = true;
    params.audi_key_id = 0x01020304;
    params.audi_key_id_present = true;
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("BMW CAS3", 0x3F3755BFFEF82E48ULL, 70, 250);
    params.key2 = 0x33;
    params.key2_present = true;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(216, subghz_key_custom_required_pairs(&params, 1));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Suzuki TS002", 0x1401ADE9987DE217ULL, 72, 257);
    params.key2 = 0xC6;
    params.key2_present = true;
    params.btn = 1;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(585, subghz_key_custom_required_pairs(&params, 1));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Astrostart-2000", 0x0002BD41234ABCD8ULL, 52, 326);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(159, subghz_key_custom_required_pairs(&params, 1));
    strcpy(params.protocol, "AstroStart 2000");
    TEST_ASSERT_EQUAL_UINT32(159, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Compustar-1WG3R", 0x00000005A3CEF10EULL, 36, 708);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(108, subghz_key_custom_required_pairs(&params, 1));
    strcpy(params.protocol, "Compustar");
    TEST_ASSERT_EQUAL_UINT32(108, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Audiovox-PROOE3B", 0x0000000001D95023ULL, 25, 445);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(78, subghz_key_custom_required_pairs(&params, 1));
    strcpy(params.protocol, "Audiovox PRO");
    TEST_ASSERT_EQUAL_UINT32(78, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Mazda Siemens", 0x1234567820000539ULL, 64, 250);
    params.cnt_present = true;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(4, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 4));
    strcpy(params.protocol, "MazdaSiemens");
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    params = make_params("Sheriff CFM", 0, 64, 400);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    params = make_params("Mercedes V0", 0, 112, 500);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    params = make_params("GM", 0, 112, 300);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    params = make_params("Mercedes V1", 0, 122, 50);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    params = make_params("Tesla Charge", 0, 50, 400);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    params = make_params("Hyundai/Kia RIO", 0, 64, 312);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(195, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("SantaFe 13-16", 0, 80, 125);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(243, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("MARELLI", 0xFFFC5A3C96E10F2DULL, 88, 120);
    params.key2 = 0x0081F0E1;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(519, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Honda V6", 0x49788F639E3A8795ULL, 64, 800);
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Mitsubishi V1", 0x1260F206E02E46F6ULL, 96, 200);
    params.key2 = 0x2F6CABD5F47ULL;
    params.key2_present = true;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(subghz_mitsubishi_v1_required_pairs(&params, 1),
                             subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Mazda V2", 0x0821C13B8C1C4180ULL, 63, 500);
    params.btn = 8;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Mazda V1", 0xEC26B01579BDE246ULL, 71, 505);
    params.key2 = 0x45;
    params.key2_present = true;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Renault V1", 0x560D8304EC7218DEULL, 82, 125);
    params.key2 = 0x35352;
    params.key2_present = true;
    params.variant = 16;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params.bit_count = 88;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_renault_v1_arf_required_pairs(&params, 1));
    params = make_params("Datsun Lada", 0x12345678416A2A5CULL, 88, 250);
    params.key2 = 0xE7A210;
    params.key2_present = true;
    params.btn = 1;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Opel Rolling", 0xA71597D768EF12BULL, 60, 150);
    params.btn = 1;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(251, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("PSA 2-Button", 0xB328FDAEA2033C71ULL, 76, 207);
    params.key2 = 0xCEC;
    params.key2_present = true;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("VW-1", 0x025AE2FE837CEF6CULL, 60, 500);
    params.btn = 1;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_key_custom_default_repetitions(&params));
    TEST_ASSERT_EQUAL_UINT32(186, subghz_key_custom_required_pairs(&params, 1));
    params = make_params("Toyota", 0, 64, 400);
    TEST_ASSERT_FALSE(subghz_key_use_custom_encoder(&params));
    params.bit_count = 67;
    TEST_ASSERT_TRUE(subghz_key_use_custom_encoder(&params));
}

/* ===================================================================
 * Rolling-code replay — per-protocol exclusion list
 * OOK-PWM dynamic protocols should now resolve timing successfully.
 * Non-OOK-PWM and encrypted protocols remain rejected.
 * =================================================================== */

void test_rolling_came_twee_allowed(void)
{
    /* CAME TWEE is a rolling code but uses standard OOK PWM encoding */
    SubGhzKeyParams params = make_params("CAME TWEE", 0xABCDEF123456ULL, 54, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);
    TEST_ASSERT_EQUAL_UINT32(500, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(1000, timing.te_long);
}

void test_rolling_nice_flor_s_allowed(void)
{
    /* Nice FloR-S is a rolling code but uses standard OOK PWM encoding */
    SubGhzKeyParams params = make_params("Nice FloR-S", 0x123456789ABCULL, 52, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);
    /* Nice FloR-S: te_short=500, te_long=1000 */
    TEST_ASSERT_EQUAL_UINT32(500, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(1000, timing.te_long);
}

void test_rolling_alutech_allowed(void)
{
    /* Alutech AT-4N: rolling code with standard OOK PWM */
    SubGhzKeyParams params = make_params("Alutech AT-4N", 0xDEADBEEFULL, 72, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);
    /* Alutech: te_short=400, te_long=800 */
    TEST_ASSERT_EQUAL_UINT32(400, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(800, timing.te_long);
}

void test_rolling_kinggates_allowed(void)
{
    /* KingGates Stylo4k: rolling code with standard OOK PWM */
    SubGhzKeyParams params = make_params("KingGates Stylo4k", 0x123456ULL, 60, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);
    /* KingGates Stylo4k: te_short=400, te_long=1200 */
    TEST_ASSERT_EQUAL_UINT32(400, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(1200, timing.te_long);
}

void test_rolling_keeloq_still_rejected(void)
{
    /* KeeLoq requires manufacturer key — must remain rejected */
    SubGhzKeyParams params = make_params("KeeLoq", 0, 66, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_rolling_secplus_v1_still_rejected(void)
{
    /* Security+ 1.0 uses ternary encoding — cannot be OOK PWM encoded */
    SubGhzKeyParams params = make_params("Security+ 1.0", 0, 40, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_rolling_secplus_v2_still_rejected(void)
{
    /* Security+ 2.0 uses FSK modulation — cannot be OOK PWM encoded */
    SubGhzKeyParams params = make_params("Security+ 2.0", 0, 64, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_rolling_jarolift_still_rejected(void)
{
    /* Jarolift requires manufacturer key — must remain rejected */
    SubGhzKeyParams params = make_params("Jarolift", 0, 72, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_rolling_beninca_arc_still_rejected(void)
{
    /* Beninca ARC requires AES key — must remain rejected */
    SubGhzKeyParams params = make_params("Beninca ARC", 0, 128, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_rolling_hormann_bisecur_still_rejected(void)
{
    /* Hormann BiSecur uses Manchester+AES — must remain rejected */
    SubGhzKeyParams params = make_params("Hormann BiSecur", 0, 176, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

/* Manchester-encoded Dynamic protocols: no PwmKeyReplay flag → must be rejected */
void test_rolling_faac_slh_rejected(void)
{
    /* FAAC SLH uses Manchester encoding — OOK PWM re-encode would produce garbage */
    SubGhzKeyParams params = make_params("FAAC SLH", 0, 64, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_rolling_somfy_telis_rejected(void)
{
    /* Somfy Telis uses Manchester encoding + proprietary XOR — not OOK PWM replayable */
    SubGhzKeyParams params = make_params("Somfy Telis", 0, 56, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_rolling_somfy_keytis_rejected(void)
{
    /* Somfy Keytis uses Manchester encoding — not OOK PWM replayable */
    SubGhzKeyParams params = make_params("Somfy Keytis", 0, 80, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_rolling_revers_rb2_rejected(void)
{
    /* Revers_RB2 uses Manchester encoding — not OOK PWM replayable */
    SubGhzKeyParams params = make_params("Revers_RB2", 0, 64, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

void test_rolling_star_line_rejected(void)
{
    /* Star Line uses KeeLoq cipher — requires manufacturer key */
    SubGhzKeyParams params = make_params("Star Line", 0, 64, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_ERR_DYNAMIC, ret);
}

/* Newly flagged OOK-PWM protocols: must be allowed */
void test_rolling_scher_khan_magicar_allowed(void)
{
    SubGhzKeyParams params = make_params("Scher-Khan", 0xDEADBEEFCAFEULL, 64, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);
    /* Scher-Khan Magicar: te_short=400, te_long=800 */
    TEST_ASSERT_EQUAL_UINT32(400, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(800, timing.te_long);
}

void test_rolling_toyota_allowed(void)
{
    SubGhzKeyParams params = make_params("Toyota", 0x123456789ABCULL, 56, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);
    /* Toyota: te_short=250, te_long=750 (1:3 ratio) */
    TEST_ASSERT_EQUAL_UINT32(250, timing.te_short);
    TEST_ASSERT_EQUAL_UINT32(750, timing.te_long);
}

void test_rolling_ditec_gol4_allowed(void)
{
    SubGhzKeyParams params = make_params("DITEC_GOL4", 0xABCDEFULL, 54, 0);
    SubGhzKeyTiming timing;

    uint8_t ret = subghz_key_resolve_timing(&params, &timing);
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, ret);
    /* DITEC_GOL4: te_short=400, te_long=1100 */
    TEST_ASSERT_EQUAL_UINT32(400, timing.te_short);
}

void test_rolling_came_twee_encode_roundtrip(void)
{
    /* Verify that CAME TWEE rolling code encodes the correct number of pairs */
    SubGhzKeyParams params = make_params("CAME TWEE", 0xABCDEF123456ULL, 54, 0);
    SubGhzKeyTiming timing;
    TEST_ASSERT_EQUAL_UINT8(SUBGHZ_KEY_OK, subghz_key_resolve_timing(&params, &timing));

    /* 54 bits + 1 sync = 55 pairs per repetition, 3 reps = 165 pairs */
    SubGhzRawPair out[200];
    uint32_t count = subghz_key_encode(&params, &timing, out, 200, 3);
    TEST_ASSERT_EQUAL_UINT32(165, count);

    /* Verify first bit of 0xABCDEF123456 as 54-bit value.
     * 0xABCDEF123456 is a 48-bit value; as a 54-bit word, bits 53..48 are 0.
     * Bit 53 (MSB of 54-bit) = 0 → te_short HIGH + te_long LOW */
    TEST_ASSERT_EQUAL_UINT32(timing.te_short, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(timing.te_long,  out[0].low_us);

    /* Find the first '1' bit in the output to verify bit-1 encoding.
     * 0xABCDEF123456 bit pattern starting from bit 53 down:
     * 0,0,0,0,0,0,  1,0,1,0,1,0,1,1,...  (bits 53..48 = 0, bits 47..44 = 0xA = 1010)
     * First '1' bit is at position 47 → output pair index 6 */
    TEST_ASSERT_EQUAL_UINT32(timing.te_long,  out[6].high_us);
    TEST_ASSERT_EQUAL_UINT32(timing.te_short, out[6].low_us);
}

/* ===================================================================
 * Runner
 * =================================================================== */

void test_repeat_overrides_custom_default(void)
{
    SubGhzKeyParams params = make_params("BMW FZV", 0x30341026DDF240AFULL, 64, 0);
    TEST_ASSERT_EQUAL_UINT8(4, subghz_key_custom_default_repetitions(&params));
    params.repeat = 7;
    TEST_ASSERT_EQUAL_UINT8(7, subghz_key_custom_default_repetitions(&params));
    params.repeat = 256;
    TEST_ASSERT_EQUAL_UINT8(4, subghz_key_custom_default_repetitions(&params));
}

int main(void)
{
    UNITY_BEGIN();

    /* Timing resolution — registry */
    RUN_TEST(test_timing_princeton_registry);
    RUN_TEST(test_timing_came_registry);
    RUN_TEST(test_timing_te_override);

    /* Timing resolution — fallback */
    RUN_TEST(test_timing_gate_tx_fallback);
    RUN_TEST(test_timing_nice_fallback);

    /* Timing resolution — rejection */
    RUN_TEST(test_timing_dynamic_rejected);
    RUN_TEST(test_timing_weather_rejected);
    RUN_TEST(test_timing_unknown_rejected);
    RUN_TEST(test_timing_isuzu_static_key_resolved);
    RUN_TEST(test_timing_null_params);

    /* Encoding — Princeton */
    RUN_TEST(test_encode_princeton_bit_pattern);
    RUN_TEST(test_encode_all_ones);
    RUN_TEST(test_encode_all_zeros);

    /* Encoding — CAME */
    RUN_TEST(test_encode_came_12bit);

    /* Adaptive low-TE repetition calculation */
    RUN_TEST(test_low_te_calc_reps_te128);
    RUN_TEST(test_low_te_calc_reps_te370_returns_default);
    RUN_TEST(test_low_te_calc_reps_te250_boundary);
    RUN_TEST(test_low_te_calc_reps_very_small_te_clamped);
    RUN_TEST(test_low_te_calc_reps_zero_returns_default);

    /* Encoding — repetitions */
    RUN_TEST(test_encode_3_repetitions);
    RUN_TEST(test_encode_9_repetitions_low_te);

    /* Edge cases */
    RUN_TEST(test_encode_zero_bits_returns_zero);
    RUN_TEST(test_encode_overflow_returns_zero);
    RUN_TEST(test_encode_65_bit_clamped_to_64);
    RUN_TEST(test_encode_null_params_returns_zero);
    RUN_TEST(test_encode_msb_first);

    /* TE fallback and case-insensitive */
    RUN_TEST(test_timing_unknown_with_te_fallback);
    RUN_TEST(test_timing_case_insensitive_registry);

    /* Magellan custom encoder */
    RUN_TEST(test_magellan_has_custom_encoder);
    RUN_TEST(test_bmw_fzv_nissan_v0_custom_encoder_selection);
    RUN_TEST(test_magellan_encode_structure);
    RUN_TEST(test_magellan_encode_bit_polarity);
    RUN_TEST(test_magellan_encode_repetitions);
    RUN_TEST(test_magellan_encode_gulf_star_door_alarm_1);
    RUN_TEST(test_magellan_wrong_bit_count_returns_zero);
    RUN_TEST(test_encode_custom_null_protocol_returns_zero);

    /* subghz_key_custom_required_pairs() API */
    RUN_TEST(test_custom_required_pairs_magellan);
    RUN_TEST(test_custom_required_pairs_wrong_bit_count);
    RUN_TEST(test_custom_required_pairs_null_params);
    RUN_TEST(test_custom_required_pairs_unknown_protocol);
    RUN_TEST(test_kat_protocol_custom_encoder_selection);

    /* Rolling-code replay — OOK-PWM-encodable rolling protocols allowed */
    RUN_TEST(test_rolling_came_twee_allowed);
    RUN_TEST(test_rolling_nice_flor_s_allowed);
    RUN_TEST(test_rolling_alutech_allowed);
    RUN_TEST(test_rolling_kinggates_allowed);
    RUN_TEST(test_rolling_scher_khan_magicar_allowed);
    RUN_TEST(test_rolling_toyota_allowed);
    RUN_TEST(test_rolling_ditec_gol4_allowed);

    /* Rolling-code replay — non-OOK-PWM / encrypted protocols remain rejected */
    RUN_TEST(test_rolling_keeloq_still_rejected);
    RUN_TEST(test_rolling_secplus_v1_still_rejected);
    RUN_TEST(test_rolling_secplus_v2_still_rejected);
    RUN_TEST(test_rolling_jarolift_still_rejected);
    RUN_TEST(test_rolling_beninca_arc_still_rejected);
    RUN_TEST(test_rolling_hormann_bisecur_still_rejected);
    /* Manchester-encoded protocols — previously missing, now correctly rejected */
    RUN_TEST(test_rolling_faac_slh_rejected);
    RUN_TEST(test_rolling_somfy_telis_rejected);
    RUN_TEST(test_rolling_somfy_keytis_rejected);
    RUN_TEST(test_rolling_revers_rb2_rejected);
    RUN_TEST(test_rolling_star_line_rejected);

    /* Rolling-code encode roundtrip */
    RUN_TEST(test_rolling_came_twee_encode_roundtrip);
    RUN_TEST(test_repeat_overrides_custom_default);

    return UNITY_END();
}
