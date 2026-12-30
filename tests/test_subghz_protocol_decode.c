/* See COPYING.txt for license details. */

/*
 * test_subghz_protocol_decode.c
 *
 * Encoder/decoder roundtrip tests for Sub-GHz OOK PWM protocols.
 *
 * Each test encodes a known key into pulse pairs, copies the pairs into
 * subghz_decenc_ctl.pulse_times[], calls the protocol decoder, and asserts
 * that the decoded value matches the original key.
 *
 * Protocols tested:
 *   - Magellan     (32-bit, inverted polarity + custom frame header)  ← bugfix
 *   - CAME         (12-bit, standard 1:2 OOK PWM)
 *   - GateTX       (24-bit, standard 1:2 OOK PWM)
 *   - Nice FLO     (12-bit, standard 1:2 OOK PWM)
 *   - Princeton    (24-bit, 1:3 OOK PWM, auto te-detect from first 8 pulses)
 *   - Holtek_HT12X (12-bit, 1:3 OOK PWM, 25% tolerance, reads from registry)
 *   - Ansonic      (12-bit, 1:2 OOK PWM, reads timing from protocol list)
 *   - TX141THBv2   (40/41-bit weather frames with preamble and checksum)
 *   - GT-WT03      (41-bit PWM frame, preamble, and checksum)
 *   - Ambient      (Manchester sync, polarity, 48-bit payload, and CRC)
 *   - Solight/Nexus (PPM gap mapping and semantic validation)
 *   - GT-WT02      (shared weather checksum rejection and buffer preservation)
 *
 * The Magellan tests specifically cover the bug fixed in this PR:
 *   The original decoder delegated to subghz_decode_generic_pwm() which
 *   uses standard polarity (bit 1 = LONG HIGH + SHORT LOW), but Magellan
 *   uses inverted polarity (bit 1 = SHORT HIGH + LONG LOW).  The decoder
 *   also didn't skip Magellan's unique frame header.
 *
 * Build:
 *   cmake -B build-tests -S tests && cmake --build build-tests
 *   ctest --test-dir build-tests --output-on-failure
 */

#include <string.h>
#include "unity.h"
#include "m1_sub_ghz_decenc.h"
#include "subghz_raw_decoder.h"
#include "subghz_protocol_registry.h"
#include "subghz_weather_parse.h"

/* ======================================================================= */
/* Forward declarations for decoder functions under test                   */
/* ======================================================================= */

uint8_t subghz_decode_magellan(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_came(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_gate_tx(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_nice_flo(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_princeton(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_holtek(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_ansonic(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_lacrosse_tx141thbv2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_gt_wt03(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_ambient_weather(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_solight_te44(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_nexus_th(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_gt_wt02(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_generic_pwm(uint16_t p, uint16_t pulsecount);

const SubGhzProtocolDef subghz_protocol_registry[] = {
    [0] = {
        .name = "TX141THBv2",
        .type = SubGhzProtocolTypeWeather,
        .timing = {
            .te_short = 208,
            .te_long = 417,
            .te_delta = 120,
            .min_count_bit_for_found = 40,
        },
    },
    [GT_WT03] = {
        .name = "GT-WT03",
        .type = SubGhzProtocolTypeWeather,
        .timing = {
            .te_short = 285,
            .te_long = 570,
            .te_delta = 120,
            .min_count_bit_for_found = 40,
        },
    },
    [AMBIENT_WEATHER] = {
        .name = "Ambient_Weather",
        .type = SubGhzProtocolTypeWeather,
        .timing = {
            .te_short = 500,
            .te_long = 1000,
            .te_delta = 120,
            .min_count_bit_for_found = 40,
        },
    },
    [SOLIGHT_TE44] = {
        .name = "Solight TE44",
        .type = SubGhzProtocolTypeWeather,
        .timing = {
            .te_short = 490,
            .te_long = 1960,
            .te_delta = 150,
            .min_count_bit_for_found = 36,
        },
    },
    [NEXUS_TH] = {
        .name = "Nexus-TH",
        .type = SubGhzProtocolTypeWeather,
        .timing = {
            .te_short = 490,
            .te_long = 1980,
            .te_delta = 150,
            .min_count_bit_for_found = 36,
        },
    },
    [GT_WT02] = {
        .name = "GT-WT02",
        .type = SubGhzProtocolTypeWeather,
        .timing = {
            .te_short = 500,
            .te_long = 2000,
            .te_delta = 150,
            .min_count_bit_for_found = 37,
        },
    },
};

/* ======================================================================= */
/* Test helpers                                                             */
/* ======================================================================= */

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
}

void tearDown(void) {}

/*
 * Populate subghz_decenc_ctl.pulse_times[] with standard OOK PWM pairs.
 *
 * Standard polarity:
 *   bit 1: te_long  HIGH + te_short LOW
 *   bit 0: te_short HIGH + te_long  LOW
 *
 * Bits are emitted MSB first.  Returns total pulse count written.
 */
static uint16_t build_ook_pwm_pulses(uint64_t key, uint8_t bits,
                                      uint16_t te_short, uint16_t te_long)
{
    uint16_t idx = 0;
    for (int b = (int)bits - 1; b >= 0 && idx + 1 < PACKET_PULSE_COUNT_MAX; b--)
    {
        if (key & (1ULL << b))
        {
            subghz_decenc_ctl.pulse_times[idx++] = te_long;  /* bit 1 HIGH */
            subghz_decenc_ctl.pulse_times[idx++] = te_short; /* bit 1 LOW  */
        }
        else
        {
            subghz_decenc_ctl.pulse_times[idx++] = te_short; /* bit 0 HIGH */
            subghz_decenc_ctl.pulse_times[idx++] = te_long;  /* bit 0 LOW  */
        }
    }
    return idx;
}

/*
 * Populate subghz_decenc_ctl.pulse_times[] with Magellan data-only pulses
 * (inverted polarity, no frame header).
 *
 * Magellan inverted polarity:
 *   bit 1: 200µs HIGH + 400µs LOW
 *   bit 0: 400µs HIGH + 200µs LOW
 *
 * Bits are emitted MSB first.  Returns total pulse count written.
 */
static uint16_t build_magellan_data_pulses(uint32_t key)
{
    uint16_t idx = 0;
    for (int b = 31; b >= 0 && idx + 1 < PACKET_PULSE_COUNT_MAX; b--)
    {
        if (key & (1u << b))
        {
            subghz_decenc_ctl.pulse_times[idx++] = 200; /* bit 1: SHORT HIGH */
            subghz_decenc_ctl.pulse_times[idx++] = 400; /* bit 1: LONG  LOW  */
        }
        else
        {
            subghz_decenc_ctl.pulse_times[idx++] = 400; /* bit 0: LONG  HIGH */
            subghz_decenc_ctl.pulse_times[idx++] = 200; /* bit 0: SHORT LOW  */
        }
    }
    return idx;
}

/*
 * Populate subghz_decenc_ctl.pulse_times[] with a full Magellan frame:
 *   header burst (800µs HIGH + 200µs LOW)
 *   12 × toggle  (200µs HIGH + 200µs LOW each)
 *   header end   (200µs HIGH + 400µs LOW)
 *   start bit    (1200µs HIGH + 400µs LOW)   ← decoder landmark
 *   32 data bits (inverted polarity)
 *   stop bit     (200µs HIGH + 40000µs LOW)
 *
 * Returns total pulse count written.
 */
static uint16_t build_magellan_full_frame(uint32_t key)
{
    uint16_t idx = 0;

    /* Header burst: 800µs HIGH + 200µs LOW */
    subghz_decenc_ctl.pulse_times[idx++] = 800;
    subghz_decenc_ctl.pulse_times[idx++] = 200;

    /* 12 × header toggles: 200µs HIGH + 200µs LOW */
    for (int i = 0; i < 12; i++)
    {
        subghz_decenc_ctl.pulse_times[idx++] = 200;
        subghz_decenc_ctl.pulse_times[idx++] = 200;
    }

    /* Header end: 200µs HIGH + 400µs LOW */
    subghz_decenc_ctl.pulse_times[idx++] = 200;
    subghz_decenc_ctl.pulse_times[idx++] = 400;

    /* Start bit: 1200µs HIGH + 400µs LOW */
    subghz_decenc_ctl.pulse_times[idx++] = 1200;
    subghz_decenc_ctl.pulse_times[idx++] = 400;

    /* 32 data bits (inverted Magellan polarity) */
    for (int b = 31; b >= 0; b--)
    {
        if (key & (1u << b))
        {
            subghz_decenc_ctl.pulse_times[idx++] = 200; /* bit 1: SHORT HIGH */
            subghz_decenc_ctl.pulse_times[idx++] = 400; /* bit 1: LONG  LOW  */
        }
        else
        {
            subghz_decenc_ctl.pulse_times[idx++] = 400; /* bit 0: LONG  HIGH */
            subghz_decenc_ctl.pulse_times[idx++] = 200; /* bit 0: SHORT LOW  */
        }
    }

    /* Stop bit: 200µs HIGH + 40000µs LOW (te_long * 100, fits in uint16_t) */
    subghz_decenc_ctl.pulse_times[idx++] = 200;
    subghz_decenc_ctl.pulse_times[idx++] = 40000;

    return idx;
}

/* ======================================================================= */
/* Magellan tests — the polarity + header-skip bug fix                     */
/* ======================================================================= */

/*
 * Basic data-only buffer: 32 Magellan bits with inverted polarity.
 * No frame header.  The fixed decoder should recognise that no start bit
 * is present and fall back to decoding from index 0.
 */
void test_magellan_bare_data_all_ones(void)
{
    const uint32_t KEY = 0xFFFFFFFFu;
    uint16_t pc = build_magellan_data_pulses(KEY);
    uint8_t ret = subghz_decode_magellan(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(32, subghz_decenc_ctl.ndecodedbitlength);
}

void test_magellan_bare_data_all_zeros(void)
{
    const uint32_t KEY = 0x00000000u;
    uint16_t pc = build_magellan_data_pulses(KEY);
    uint8_t ret = subghz_decode_magellan(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_magellan_bare_data_alternating(void)
{
    const uint32_t KEY = 0xAAAAAAAAu;
    uint16_t pc = build_magellan_data_pulses(KEY);
    uint8_t ret = subghz_decode_magellan(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_magellan_bare_data_real_key(void)
{
    /* Synthetic key representative of a real Magellan alarm sensor */
    const uint32_t KEY = 0xDEADBEEFu;
    uint16_t pc = build_magellan_data_pulses(KEY);
    uint8_t ret = subghz_decode_magellan(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

/*
 * Full Magellan frame: tests that the decoder correctly locates the start
 * bit (1200µs HIGH) and skips the header before decoding data bits.
 */
void test_magellan_full_frame_all_ones(void)
{
    const uint32_t KEY = 0xFFFFFFFFu;
    uint16_t pc = build_magellan_full_frame(KEY);
    uint8_t ret = subghz_decode_magellan(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_magellan_full_frame_real_key(void)
{
    const uint32_t KEY = 0x12345678u;
    uint16_t pc = build_magellan_full_frame(KEY);
    uint8_t ret = subghz_decode_magellan(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_magellan_full_frame_from_database(void)
{
    /* Key from a Magellan .sub signal in the UberGuidoZ Flipper database */
    const uint32_t KEY = 0xA3C501F2u;
    uint16_t pc = build_magellan_full_frame(KEY);
    uint8_t ret = subghz_decode_magellan(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

/*
 * Verify that the buggy generic-PWM polarity would have produced
 * inverted results.  Under the old (broken) decoder, feeding a key of
 * 0xFFFFFFFF would have decoded as 0x00000000 because every bit was
 * inverted.  The new decoder produces the correct output.
 */
void test_magellan_polarity_not_inverted(void)
{
    /* If polarity were wrong, 0xFFFFFFFF → 0x00000000 (all bits flipped) */
    const uint32_t KEY = 0xFFFFFFFFu;
    uint16_t pc = build_magellan_data_pulses(KEY);
    subghz_decode_magellan(0, pc);
    TEST_ASSERT_NOT_EQUAL(0x00000000u,
                          (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

/* ======================================================================= */
/* CAME 12-bit roundtrip tests                                             */
/* Verified correct: bit 0 = SHORT HIGH + LONG LOW;                       */
/*                   bit 1 = LONG HIGH + SHORT LOW  (standard OOK PWM)    */
/* ======================================================================= */

void test_came_roundtrip_hampton_bay(void)
{
    /* Hampton Bay doorbell: Protocol=CAME, Bit=12, Key=0x06B8 (0x6B8 lower 12 bits) */
    const uint32_t KEY = 0x6B8u;
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 320, TE_L = 640;

    /* Set up protocol entry at index 0 */
    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_came(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(BITS, subghz_decenc_ctl.ndecodedbitlength);
}

void test_came_roundtrip_all_ones(void)
{
    const uint32_t KEY = 0xFFFu; /* 12-bit all-ones */
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 320, TE_L = 640;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_came(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_came_roundtrip_all_zeros(void)
{
    const uint32_t KEY = 0x000u;
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 320, TE_L = 640;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_came(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

/* ======================================================================= */
/* GateTX 24-bit roundtrip tests                                           */
/* Verified correct: same encoding as CAME but 24-bit with 1:2 timings    */
/* ======================================================================= */

void test_gate_tx_roundtrip_typical_key(void)
{
    /* Typical 24-bit gate remote signal */
    const uint32_t KEY = 0xA1B2C3u;
    const uint8_t  BITS = 24;
    const uint16_t TE_S = 350, TE_L = 700;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_gate_tx(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(BITS, subghz_decenc_ctl.ndecodedbitlength);
}

void test_gate_tx_roundtrip_all_ones(void)
{
    const uint32_t KEY = 0xFFFFFFu;
    const uint8_t  BITS = 24;
    const uint16_t TE_S = 350, TE_L = 700;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_gate_tx(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

/* ======================================================================= */
/* Nice FLO 12-bit roundtrip tests                                         */
/* Verified correct: same encoding convention, te_short~700µs te_long~1400*/
/* ======================================================================= */

void test_nice_flo_roundtrip_typical_key(void)
{
    const uint32_t KEY = 0x5A3u; /* 12-bit typical remote code */
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 700, TE_L = 1400;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_nice_flo(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(BITS, subghz_decenc_ctl.ndecodedbitlength);
}

void test_nice_flo_roundtrip_all_ones(void)
{
    const uint32_t KEY = 0xFFFu;
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 700, TE_L = 1400;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_nice_flo(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

/* ======================================================================= */
/* Princeton 24-bit roundtrip tests                                         */
/*                                                                           */
/* Princeton is special: the decoder auto-detects te_short and te_long by   */
/* reading pulse_times[2] and pulse_times[3] directly (the HIGH and LOW      */
/* durations of the second pulse pair).  It does NOT use te_short/te_long   */
/* from the protocol list — only max_bits (data_bits) and te_tolerance.      */
/*                                                                           */
/* The decoder validates a 1:3 ratio (te_long ≈ te_short × 3) before        */
/* processing bits.  Princeton uses standard OOK PWM polarity:               */
/*   bit 1 = LONG HIGH  + SHORT LOW                                          */
/*   bit 0 = SHORT HIGH + LONG  LOW                                          */
/* ======================================================================= */

void test_princeton_roundtrip_typical_key(void)
{
    /* Typical 24-bit Princeton garage-door remote */
    const uint32_t KEY  = 0xA1B2C3u;
    const uint8_t  BITS = 24;
    const uint16_t TE_S = 370, TE_L = 1110; /* 1:3 ratio */

    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits    = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_princeton(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(BITS, subghz_decenc_ctl.ndecodedbitlength);
}

void test_princeton_roundtrip_all_ones(void)
{
    const uint32_t KEY  = 0xFFFFFFu; /* 24-bit all-ones */
    const uint8_t  BITS = 24;
    const uint16_t TE_S = 370, TE_L = 1110;

    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits    = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_princeton(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_princeton_roundtrip_all_zeros(void)
{
    const uint32_t KEY  = 0x000000u;
    const uint8_t  BITS = 24;
    const uint16_t TE_S = 370, TE_L = 1110;

    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits    = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_princeton(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_princeton_roundtrip_alternating(void)
{
    const uint32_t KEY  = 0xAAAAAAAAAu & 0xFFFFFFu; /* 0xAAAAAA — 24-bit */
    const uint8_t  BITS = 24;
    const uint16_t TE_S = 370, TE_L = 1110;

    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits    = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_princeton(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

/*
 * Princeton decoder must populate ndecodeddelay with the detected te_short
 * (in µs) so callers (Read display, replay, save-to-file) have access to the
 * actual signal timing.  Without this, TE is reported as 0 and the replay
 * path falls back to the protocol-table default — which mismatches remotes
 * whose TE differs from the registry's 370 µs.  See issue: "SubGhz
 * inconsistency" — Hapax-replayed signal did not trigger receiver while
 * Momentum's did, because Momentum carried the true TE through to TX.
 */
void test_princeton_reports_detected_te(void)
{
    const uint32_t KEY  = 0x0704D0u;
    const uint8_t  BITS = 24;
    const uint16_t TE_S = 450, TE_L = 1350; /* 1:3 ratio, TE≠registry default */

    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits    = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_princeton(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    /* The detected te_short comes from pulse_times[2]/[3] of the test frame,
     * which equal te_short/te_long after the decoder's swap.  Must equal TE_S. */
    TEST_ASSERT_EQUAL_UINT16(TE_S, (uint16_t)subghz_decenc_ctl.ndecodeddelay);
}

void test_princeton_reports_detected_te_fast_variant(void)
{
    /* Fast PT2262 variant (small Rt) — te=125 µs. */
    const uint32_t KEY  = 0x123456u;
    const uint8_t  BITS = 24;
    const uint16_t TE_S = 125, TE_L = 375;

    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits    = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_princeton(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(BITS, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT16(TE_S, (uint16_t)subghz_decenc_ctl.ndecodeddelay);
}

/*
 * Verify the 1:3 ratio check rejects invalid timing.
 * Using te_short=500 and te_long=600 (ratio < 1:2) should cause
 * the decoder to return 1 (failure) before processing any bits.
 */
void test_princeton_rejects_non_1_3_ratio(void)
{
    const uint32_t KEY  = 0xABCDEFu;
    const uint8_t  BITS = 24;
    const uint16_t TE_S = 500, TE_L = 600; /* ratio ~1:1.2 — invalid for Princeton */

    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits    = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_princeton(0, pc);
    TEST_ASSERT_EQUAL_UINT8(1, ret); /* must reject */
}

/*
 * Populate pulse_times[] with the second complete Princeton frame captured
 * by a Flipper Zero from a Princeton PT2262-based remote (code 0x555503,
 * te_short≈125µs, te_long≈375µs at the transmitter).
 *
 * The Flipper's CC1101 records with timing jitter: the "1"-bit SHORT LOW
 * gaps (nominally ~125µs) are measured as 104µs at two points and 106µs at
 * one point.  With multi-pulse averaging of the first 8 pulses, the decoder
 * estimates te_short≈136, te_long≈359.
 *
 * With te_tolerance=20 %: (136 * 20) / 100 truncates to 27, and the strict
 * comparison logic yields an effective accepted te_short range of 110–162µs.
 * The 104µs gaps are below the lower bound → decoder breaks at bit 6 → FAIL.
 *
 * With te_tolerance=30 %: (136 * 30) / 100 truncates to 40, yielding an
 * effective accepted range of 97–175µs. All jittered gaps pass → full
 * 24 bits decoded → SUCCESS, code=0x555503.
 *
 * Returns the number of pulse entries written (48 = 24 bit-pairs).
 */
static uint16_t build_flipper_princeton_frame(void)
{
    static const uint16_t pulses[48] = {
        /* H    L    — decoded bit */
        139, 374,   /* bit  1 = 0 */
        355, 138,   /* bit  2 = 1  ← te ref: te_short=138, te_long=355 */
        137, 346,   /* bit  3 = 0 */
        361, 132,   /* bit  4 = 1 */
        139, 362,   /* bit  5 = 0 */
        385, 104,   /* bit  6 = 1  ← LOW=104µs (jittered short gap) */
        143, 342,   /* bit  7 = 0 */
        387, 140,   /* bit  8 = 1 */
        105, 388,   /* bit  9 = 0  (HIGH=105µs, borderline short) */
        359, 124,   /* bit 10 = 1 */
        129, 372,   /* bit 11 = 0 */
        377, 126,   /* bit 12 = 1 */
        127, 344,   /* bit 13 = 0 */
        377, 126,   /* bit 14 = 1 */
        121, 396,   /* bit 15 = 0 */
        383, 104,   /* bit 16 = 1  ← LOW=104µs (jittered short gap) */
        141, 342,   /* bit 17 = 0 */
        123, 374,   /* bit 18 = 0 */
        127, 374,   /* bit 19 = 0 */
        127, 370,   /* bit 20 = 0 */
        127, 370,   /* bit 21 = 0 */
        127, 372,   /* bit 22 = 0 */
        383, 106,   /* bit 23 = 1  (LOW=106µs, borderline) */
        371, 134,   /* bit 24 = 1 */
    };
    for (uint16_t i = 0; i < 48; i++)
        subghz_decenc_ctl.pulse_times[i] = pulses[i];
    return 48;
}

/*
 * Regression anchor: with the original 20% tolerance the jittered Princeton
 * frame CANNOT be decoded.  The decoder breaks at bit 6 (pulse_times[11]=104
 * is below the te_short lower bound of 110µs — (136*20)/100 truncates to 27,
 * so accepted range is 110–162µs) and returns failure.
 *
 * This test must PASS both before and after the fix — it confirms that 20%
 * tolerance is genuinely too tight for Flipper-replayed Princeton signals.
 */
void test_princeton_flipper_jitter_rejects_at_20pct(void)
{
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits    = 24;
    uint16_t pc = build_flipper_princeton_frame();
    uint8_t ret = subghz_decode_princeton(0, pc);
    TEST_ASSERT_EQUAL_UINT8(1, ret); /* must reject — regression anchor */
}

/*
 * Fix verification: with 30% tolerance the same jittered frame decodes
 * successfully.  (136 * 30) / 100 truncates to 40, yielding an effective
 * accepted te_short range of 97–175µs — covers the 104µs and 106µs jittered
 * gaps.  The decoded key must equal 0x555503.
 */
void test_princeton_flipper_jitter_decodes_at_30pct(void)
{
    subghz_protocols_list_ptr[0].te_tolerance = 30;
    subghz_protocols_list_ptr[0].data_bits    = 24;
    uint16_t pc = build_flipper_princeton_frame();
    uint8_t ret = subghz_decode_princeton(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(0x555503u, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(24, subghz_decenc_ctl.ndecodedbitlength);
}

/*
 * Princeton fast-te variant (PT2262 with small Rt resistor): te_short=125µs,
 * te_long=375µs — 3× faster than the registry default of te=370µs.  This
 * variant is common in cheap OEM remote controls.  The 1:3 ratio holds; the
 * decoder must handle it with either 20% or 30% tolerance (all pulses are
 * perfect here — this is a clean roundtrip at the faster te).
 */
void test_princeton_fast_variant_te_125us(void)
{
    const uint32_t KEY  = 0x555503u;
    const uint8_t  BITS = 24;
    const uint16_t TE_S = 125, TE_L = 375; /* 1:3 ratio, faster variant */

    subghz_protocols_list_ptr[0].te_tolerance = 30;
    subghz_protocols_list_ptr[0].data_bits    = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_princeton(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(BITS, subghz_decenc_ctl.ndecodedbitlength);
}

/*
 * RAW decode worst-case: pulse_times[2] and [3] sit at opposite jitter
 * extremes (400µs and 88µs for a TE≈128µs signal).  Under the old code that
 * used only [2]/[3] for te estimation, this fails the 1:3 ratio check even
 * at 30% tolerance (te_short=88, 88*3=264, |400-264|=136, 264*30/100=79,
 * 136>79 → REJECT).
 *
 * The multi-pulse averaging fix scans the first 8 pulses, sorts them, and
 * averages the halves, yielding te_short≈114, te_long≈380 — comfortably
 * within the 1:3 ratio band.  With 30% tolerance the frame decodes
 * successfully as key=0x555503.
 */
void test_princeton_raw_extreme_jitter_initial_pulses(void)
{
    /* Simulate a RAW-decoded Princeton frame where the first 4 bit-pairs
     * have extreme jitter, as observed in the issue's RAW capture.
     * Key = 0x555503 (binary: 0101 0101 0101 0101 0000 0011). */
    static const uint16_t pulses[48] = {
        /* H    L    — decoded bit  (key 0x555503 MSB first) */
        136, 360,   /* bit  1 = 0 */
        400,  88,   /* bit  2 = 1   ← worst-case [2]=400, [3]=88 */
        144, 352,   /* bit  3 = 0 */
        408,  88,   /* bit  4 = 1 */
        136, 352,   /* bit  5 = 0 */
        376, 120,   /* bit  6 = 1 */
        144, 352,   /* bit  7 = 0 */
        368, 128,   /* bit  8 = 1 */
        136, 360,   /* bit  9 = 0 */
        368, 128,   /* bit 10 = 1 */
        144, 352,   /* bit 11 = 0 */
        376, 120,   /* bit 12 = 1 */
        136, 360,   /* bit 13 = 0 */
        368, 128,   /* bit 14 = 1 */
        144, 352,   /* bit 15 = 0 */
        376, 120,   /* bit 16 = 1 */
        104, 392,   /* bit 17 = 0 */
        104, 384,   /* bit 18 = 0 */
        104, 392,   /* bit 19 = 0 */
        104, 384,   /* bit 20 = 0 */
        112, 384,   /* bit 21 = 0 */
        112, 384,   /* bit 22 = 0 */
        368, 128,   /* bit 23 = 1 */
        368, 128,   /* bit 24 = 1 */
    };

    for (uint16_t i = 0; i < 48; i++)
        subghz_decenc_ctl.pulse_times[i] = pulses[i];

    subghz_protocols_list_ptr[0].te_tolerance = 30;
    subghz_protocols_list_ptr[0].data_bits    = 24;

    uint8_t ret = subghz_decode_princeton(0, 48);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, ret,
        "RAW jitter: multi-pulse te estimation must decode TE≈128 Princeton");
    TEST_ASSERT_EQUAL_UINT32(0x555503u, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(24, subghz_decenc_ctl.ndecodedbitlength);
}

/* ======================================================================= */
/* Holtek_HT12X 12-bit roundtrip tests                                     */
/*                                                                           */
/* Holtek uses standard OOK PWM polarity with a 1:3 te ratio:               */
/*   bit 0 = SHORT HIGH + LONG  LOW  (te_short:te_long = 1:3)               */
/*   bit 1 = LONG  HIGH + SHORT LOW                                          */
/* Timing is read from subghz_protocols_list[p], NOT auto-detected.          */
/* ======================================================================= */

void test_holtek_roundtrip_typical_key(void)
{
    /* Holtek HT12E 12-bit remote (8-bit address + 4-bit data) */
    const uint32_t KEY  = 0xA5Cu; /* 12-bit value (address + data fields) */
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 340, TE_L = 1020; /* 1:3 ratio */

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 25;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_holtek(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(BITS, subghz_decenc_ctl.ndecodedbitlength);
}

void test_holtek_roundtrip_all_ones(void)
{
    const uint32_t KEY  = 0xFFFu;
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 340, TE_L = 1020;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 25;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_holtek(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_holtek_roundtrip_all_zeros(void)
{
    const uint32_t KEY  = 0x000u;
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 340, TE_L = 1020;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 25;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_holtek(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_holtek_roundtrip_real_remote(void)
{
    /* Ceiling fan Holtek remote — 8-bit address 0x5A, 4-bit data 0xC */
    const uint32_t KEY  = (0x5Au << 4) | 0xCu; /* 0x5AC */
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 340, TE_L = 1020;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 25;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_holtek(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

/* ======================================================================= */
/* Ansonic 12-bit roundtrip tests                                           */
/*                                                                           */
/* Ansonic uses standard OOK PWM polarity with a 1:2 te ratio:              */
/*   bit 0 = SHORT HIGH + LONG  LOW  (te_short:te_long = 1:2)               */
/*   bit 1 = LONG  HIGH + SHORT LOW                                          */
/* Timing is read from subghz_protocols_list[p].                            */
/* ======================================================================= */

/* ======================================================================= */
/* Holtek HT12X jitter test                                                 */
/*                                                                           */
/* Verifies that at 25% tolerance (registry default after this PR, raised   */
/* from 20% for consistency with other 1:3-ratio protocols), the decoder    */
/* still decodes a key where each pulse is shortened by ~20µs (~6% of TE). */
/* ======================================================================= */

void test_holtek_jitter_25pct_roundtrip(void)
{
    /* Holtek HT12E — key 0xA5C, 12 bits, TE=340µs; each pulse 20µs short */
    const uint32_t KEY  = 0xA5Cu;
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 340, TE_L = 1020;
    const uint16_t JITTER = 20; /* µs, applied to every pulse */

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 25;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    /* Shorten every pulse uniformly — simulates a slightly off-spec remote */
    for (uint16_t i = 0; i < pc; i++)
        subghz_decenc_ctl.pulse_times[i] -= JITTER;

    uint8_t ret = subghz_decode_holtek(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_ansonic_roundtrip_typical_key(void)
{
    /* Ansonic gate opener — 12-bit fixed code */
    const uint32_t KEY  = 0x6C3u;
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 555, TE_L = 1110; /* 1:2 ratio */

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_ansonic(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(BITS, subghz_decenc_ctl.ndecodedbitlength);
}

void test_ansonic_roundtrip_all_ones(void)
{
    const uint32_t KEY  = 0xFFFu;
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 555, TE_L = 1110;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_ansonic(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_ansonic_roundtrip_all_zeros(void)
{
    const uint32_t KEY  = 0x000u;
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 555, TE_L = 1110;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_ansonic(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

void test_ansonic_roundtrip_alternating(void)
{
    const uint32_t KEY  = 0xAAAu; /* 0b101010101010 */
    const uint8_t  BITS = 12;
    const uint16_t TE_S = 555, TE_L = 1110;

    subghz_protocols_list_ptr[0].te_short    = TE_S;
    subghz_protocols_list_ptr[0].te_long     = TE_L;
    subghz_protocols_list_ptr[0].te_tolerance = 20;
    subghz_protocols_list_ptr[0].data_bits   = BITS;

    uint16_t pc = build_ook_pwm_pulses(KEY, BITS, TE_S, TE_L);
    uint8_t ret = subghz_decode_ansonic(0, pc);
    TEST_ASSERT_EQUAL_UINT8(0, ret);
    TEST_ASSERT_EQUAL_UINT32(KEY, (uint32_t)subghz_decenc_ctl.n64_decodedvalue);
}

/* ======================================================================= */
/* LaCrosse TX141THBv2 pulse-level tests                                   */
/* ======================================================================= */

static uint8_t lacrosse_checksum(uint32_t payload)
{
    uint8_t sum = 0;
    uint8_t key = 0xF4;

    for (uint8_t byte = 0; byte < 4; byte++)
    {
        uint8_t value = (uint8_t)(payload >> (byte * 8));
        for (uint8_t bit = 0; bit < 8; bit++)
        {
            if (value & (1u << bit))
                sum ^= key;
            key = (uint8_t)((key << 1) ^ ((key & 0x80) ? 0x31 : 0));
        }
    }
    return sum;
}

static uint64_t lacrosse_data(uint32_t payload, bool trailing_bit)
{
    uint64_t data = ((uint64_t)payload << 8) | lacrosse_checksum(payload);
    return trailing_bit ? (data << 1) | 1u : data;
}

static uint16_t build_lacrosse_pulses(uint64_t data, uint8_t bits, bool preamble)
{
    const uint16_t te_short = 208;
    const uint16_t te_long = 417;
    uint16_t idx = 0;

    if (preamble)
    {
        for (uint8_t i = 0; i < 4; i++)
        {
            subghz_decenc_ctl.pulse_times[idx++] = te_short * 4;
            subghz_decenc_ctl.pulse_times[idx++] = te_short * 4;
        }
    }
    for (int bit = (int)bits - 1; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        subghz_decenc_ctl.pulse_times[idx++] = one ? te_long : te_short;
        subghz_decenc_ctl.pulse_times[idx++] = one ? te_short : te_long;
    }
    subghz_decenc_ctl.pulse_times[idx++] = te_short * 3;
    subghz_decenc_ctl.pulse_times[idx++] = te_short * 4;
    return idx;
}

void test_lacrosse_41bit_payload_is_not_truncated(void)
{
    uint64_t data = lacrosse_data(0x12345678u, true);
    uint16_t pc = build_lacrosse_pulses(data, 41, false);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_lacrosse_tx141thbv2(0, pc));
    TEST_ASSERT_EQUAL_UINT16(41, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_lacrosse_40bit_full_frame(void)
{
    uint64_t data = lacrosse_data(0x12345678u, false);
    uint16_t pc = build_lacrosse_pulses(data, 40, true);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_lacrosse_tx141thbv2(0, pc));
    TEST_ASSERT_EQUAL_UINT16(40, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_lacrosse_41bit_full_frame(void)
{
    uint64_t data = lacrosse_data(0x12345678u, true);
    uint16_t pc = build_lacrosse_pulses(data, 41, true);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_lacrosse_tx141thbv2(0, pc));
    TEST_ASSERT_EQUAL_UINT16(41, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_lacrosse_rejects_bad_checksum(void)
{
    uint64_t data = lacrosse_data(0x12345678u, true) ^ 2u;
    uint16_t pc = build_lacrosse_pulses(data, 41, true);

    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_lacrosse_tx141thbv2(0, pc));
}

/* ======================================================================= */
/* Additional weather protocol pulse-level regressions                     */
/* ======================================================================= */

static uint8_t gt_wt03_checksum(uint32_t payload)
{
    uint8_t sum = 0;
    for (uint8_t byte = 0; byte < 4; byte++)
    {
        uint8_t value = (uint8_t)(payload >> (24 - byte * 8));
        uint16_t key = 0x3100;
        for (int8_t bit = 7; bit >= 0; bit--)
        {
            if (value & (1u << bit))
                sum ^= (uint8_t)key;
            key >>= 1;
        }
    }
    return sum ^ 0x2D;
}

static uint64_t gt_wt03_data(uint32_t payload)
{
    return ((uint64_t)payload << 9) | ((uint64_t)gt_wt03_checksum(payload) << 1);
}

static uint16_t build_gt_wt03_pulses(uint64_t data)
{
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 4; i++)
    {
        subghz_decenc_ctl.pulse_times[idx++] = 855;
        subghz_decenc_ctl.pulse_times[idx++] = 855;
    }
    for (int8_t bit = 40; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        subghz_decenc_ctl.pulse_times[idx++] = one ? 570 : 285;
        subghz_decenc_ctl.pulse_times[idx++] = one ? 285 : 570;
    }
    subghz_decenc_ctl.pulse_times[idx++] = 855;
    subghz_decenc_ctl.pulse_times[idx++] = 855;
    return idx;
}

void test_gt_wt03_full_41bit_frame(void)
{
    uint64_t data = gt_wt03_data(0xA53C69C3u);
    uint16_t pc = build_gt_wt03_pulses(data);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_gt_wt03(GT_WT03, pc));
    TEST_ASSERT_EQUAL_UINT16(41, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_gt_wt03_rejects_bad_checksum(void)
{
    uint16_t pc = build_gt_wt03_pulses(gt_wt03_data(0xA53C69C3u) ^ 2u);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_gt_wt03(GT_WT03, pc));
}

static void append_manchester_bit(uint16_t *idx, ManchesterState *state, bool data)
{
    ManchesterState target = data ? ManchesterStateMid1 : ManchesterStateMid0;
    if (*state == ManchesterStateMid1)
    {
        if (target == ManchesterStateMid1)
        {
            subghz_decenc_ctl.pulse_times[(*idx)++] = 500;
            subghz_decenc_ctl.pulse_times[(*idx)++] = 500;
        }
        else
        {
            subghz_decenc_ctl.pulse_times[(*idx)++] = 1000;
        }
    }
    else
    {
        if (target == ManchesterStateMid1)
        {
            subghz_decenc_ctl.pulse_times[(*idx)++] = 1000;
        }
        else
        {
            subghz_decenc_ctl.pulse_times[(*idx)++] = 500;
            subghz_decenc_ctl.pulse_times[(*idx)++] = 500;
        }
    }
    *state = target;
}

static uint16_t build_ambient_pulses(uint64_t payload, uint16_t header)
{
    uint64_t frame = ((uint64_t)((header >> 4) & 0x0FFFu) << 48) | payload;
    ManchesterState state = ManchesterStateMid1;
    uint16_t idx = 0;

    for (int8_t bit = 59; bit >= 0; bit--)
    {
        bool raw_bit = (frame & (1ULL << bit)) != 0;
        append_manchester_bit(&idx, &state, !raw_bit);
    }
    return idx;
}

static uint64_t ambient_payload(uint8_t id)
{
    uint8_t msg[6] = {0x45, id, 0x24, 0x7E, 0x3D, 0};
    uint64_t payload = 0;
    msg[5] = lfsr_digest8(msg, 5, 0x98, 0x3E) ^ 0x64;
    for (uint8_t i = 0; i < 6; i++)
        payload = (payload << 8) | msg[i];
    return payload;
}

void test_ambient_weather_manchester_header_and_polarity(void)
{
    const uint64_t payload = ambient_payload(0x67);
    uint16_t pc = build_ambient_pulses(payload, 0xFFD4);
    SubGhzWeatherFields fields;

    TEST_ASSERT_TRUE(subghz_weather_parse(AMBIENT_WEATHER, payload, 48, &fields));
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_ambient_weather(AMBIENT_WEATHER, pc));
    TEST_ASSERT_EQUAL_UINT16(48, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(payload, subghz_decenc_ctl.n64_decodedvalue);
}

void test_ambient_weather_alternate_header(void)
{
    const uint64_t payload = ambient_payload(0x67);
    uint16_t pc = build_ambient_pulses(payload, 0x0014);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_ambient_weather(AMBIENT_WEATHER, pc));
    TEST_ASSERT_EQUAL_UINT64(payload, subghz_decenc_ctl.n64_decodedvalue);
}

void test_ambient_weather_rejects_bad_checksum(void)
{
    uint16_t pc = build_ambient_pulses(ambient_payload(0x67) ^ 1u, 0xFFD4);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_ambient_weather(AMBIENT_WEATHER, pc));
}

static uint16_t build_ppm_pulses(uint64_t data, uint8_t bits,
                                 uint16_t high, uint16_t zero, uint16_t one,
                                 uint16_t sync, bool leading_sync)
{
    uint16_t idx = 0;
    if (leading_sync)
    {
        subghz_decenc_ctl.pulse_times[idx++] = high;
        subghz_decenc_ctl.pulse_times[idx++] = sync;
    }
    for (int8_t bit = (int8_t)bits - 1; bit >= 0; bit--)
    {
        subghz_decenc_ctl.pulse_times[idx++] = high;
        subghz_decenc_ctl.pulse_times[idx++] =
            (data & (1ULL << bit)) ? one : zero;
    }
    subghz_decenc_ctl.pulse_times[idx++] = high;
    subghz_decenc_ctl.pulse_times[idx++] = sync;
    return idx;
}

void test_solight_te44_ppm_bit_mapping(void)
{
    const uint64_t data = 0x81B12CF4CULL;
    uint16_t pc = build_ppm_pulses(data, 36, 490, 980, 1960, 3890, true);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_solight_te44(SOLIGHT_TE44, pc));
    TEST_ASSERT_EQUAL_UINT16(36, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_solight_te44_rejects_bad_checksum(void)
{
    uint16_t pc = build_ppm_pulses(0x81B12CF4CULL ^ 1u, 36,
                                   490, 980, 1960, 3890, true);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_solight_te44(SOLIGHT_TE44, pc));
}

void test_nexus_th_ppm_framing(void)
{
    const uint64_t data = 0x5A90EAF37ULL;
    uint16_t pc = build_ppm_pulses(data, 36, 490, 980, 1960, 3920, true);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_nexus_th(NEXUS_TH, pc));
    TEST_ASSERT_EQUAL_UINT16(36, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_nexus_th_rejects_invalid_constant(void)
{
    uint16_t pc = build_ppm_pulses(0x5A90EAF37ULL ^ 0x100u, 36,
                                   490, 980, 1960, 3920, true);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_nexus_th(NEXUS_TH, pc));
}

void test_generic_weather_rejects_bad_checksum_without_clearing_pulses(void)
{
    const uint64_t valid = 0x78DF93001ULL;
    uint16_t pc = build_ppm_pulses(valid ^ 1u, 37, 500, 2000, 4000, 4000, false);
    uint16_t before[PACKET_PULSE_COUNT_MAX];
    memcpy(before, subghz_decenc_ctl.pulse_times, sizeof(before));
    subghz_decenc_ctl.n64_decodedvalue = 0xA5A5A5A5A5A5A5A5ULL;

    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_gt_wt02(GT_WT02, pc));
    TEST_ASSERT_EQUAL_UINT64(0xA5A5A5A5A5A5A5A5ULL,
                             subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16_ARRAY(before, subghz_decenc_ctl.pulse_times,
                                   PACKET_PULSE_COUNT_MAX);
}

void test_generic_weather_accepts_valid_checksum(void)
{
    const uint64_t valid = 0x78DF93001ULL;
    uint16_t pc = build_ppm_pulses(valid, 37, 500, 2000, 4000, 4000, false);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_gt_wt02(GT_WT02, pc));
    TEST_ASSERT_EQUAL_UINT64(valid, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(37, subghz_decenc_ctl.ndecodedbitlength);
}

/* ======================================================================= */
/* main                                                                    */
/* ======================================================================= */

static bool offline_princeton_try(const uint16_t *pulse_buf, uint16_t pulse_count,
                                   SubGhzRawDecodeResult *result, void *user_ctx)
{
    (void)user_ctx;
    memcpy(subghz_decenc_ctl.pulse_times, pulse_buf, pulse_count * sizeof(uint16_t));
    if (subghz_decode_princeton(0, pulse_count) != 0)
        return false;
    result->protocol = 0;
    result->key = subghz_decenc_ctl.n64_decodedvalue;
    result->bit_len = subghz_decenc_ctl.ndecodedbitlength;
    return true;
}

void test_princeton_offline_captured_frames_with_gaps(void)
{
    subghz_protocols_list_ptr[0].te_tolerance = 30;
    subghz_protocols_list_ptr[0].data_bits = 24;
    TEST_ASSERT_EQUAL_UINT16(48, build_flipper_princeton_frame());

    int16_t samples[98];
    for (uint8_t frame = 0; frame < 2; frame++) {
        for (uint8_t i = 0; i < 48; i++) {
            const uint16_t value = subghz_decenc_ctl.pulse_times[i];
            samples[frame * 49 + i] = i % 2 == 0 ? value : -(int16_t)value;
        }
        samples[frame * 49 + 48] = -10000;
    }
    SubGhzRawDecodeResult result;
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_raw_offline(
        samples, 98, 433920000, &result, 1, offline_princeton_try, NULL));
    TEST_ASSERT_EQUAL_HEX32(0x555503, result.key);
    TEST_ASSERT_EQUAL_UINT8(2, result.repeat_count);
}

int main(void)
{
    UNITY_BEGIN();

    /* Magellan — polarity + header-skip fix */
    RUN_TEST(test_magellan_bare_data_all_ones);
    RUN_TEST(test_magellan_bare_data_all_zeros);
    RUN_TEST(test_magellan_bare_data_alternating);
    RUN_TEST(test_magellan_bare_data_real_key);
    RUN_TEST(test_magellan_full_frame_all_ones);
    RUN_TEST(test_magellan_full_frame_real_key);
    RUN_TEST(test_magellan_full_frame_from_database);
    RUN_TEST(test_magellan_polarity_not_inverted);

    /* CAME 12-bit — standard polarity verified correct */
    RUN_TEST(test_came_roundtrip_hampton_bay);
    RUN_TEST(test_came_roundtrip_all_ones);
    RUN_TEST(test_came_roundtrip_all_zeros);

    /* GateTX 24-bit — standard polarity verified correct */
    RUN_TEST(test_gate_tx_roundtrip_typical_key);
    RUN_TEST(test_gate_tx_roundtrip_all_ones);

    /* Nice FLO 12-bit — standard polarity verified correct */
    RUN_TEST(test_nice_flo_roundtrip_typical_key);
    RUN_TEST(test_nice_flo_roundtrip_all_ones);

    /* Princeton 24-bit — 1:3 ratio, auto te-detect from first 8 pulses */
    RUN_TEST(test_princeton_roundtrip_typical_key);
    RUN_TEST(test_princeton_roundtrip_all_ones);
    RUN_TEST(test_princeton_roundtrip_all_zeros);
    RUN_TEST(test_princeton_roundtrip_alternating);
    RUN_TEST(test_princeton_reports_detected_te);
    RUN_TEST(test_princeton_reports_detected_te_fast_variant);
    RUN_TEST(test_princeton_rejects_non_1_3_ratio);
    /* Princeton Flipper jitter regression — fast te≈125µs variant */
    RUN_TEST(test_princeton_flipper_jitter_rejects_at_20pct);
    RUN_TEST(test_princeton_flipper_jitter_decodes_at_30pct);
    RUN_TEST(test_princeton_fast_variant_te_125us);

    /* Princeton RAW decode — worst-case jitter in initial pulses */
    RUN_TEST(test_princeton_raw_extreme_jitter_initial_pulses);
    RUN_TEST(test_princeton_offline_captured_frames_with_gaps);

    /* Holtek_HT12X 12-bit — 1:3 ratio, reads timing from protocol list */
    RUN_TEST(test_holtek_roundtrip_typical_key);
    RUN_TEST(test_holtek_roundtrip_all_ones);
    RUN_TEST(test_holtek_roundtrip_all_zeros);
    RUN_TEST(test_holtek_roundtrip_real_remote);
    RUN_TEST(test_holtek_jitter_25pct_roundtrip);

    /* Ansonic 12-bit — 1:2 ratio, reads timing from protocol list */
    RUN_TEST(test_ansonic_roundtrip_typical_key);
    RUN_TEST(test_ansonic_roundtrip_all_ones);
    RUN_TEST(test_ansonic_roundtrip_all_zeros);
    RUN_TEST(test_ansonic_roundtrip_alternating);

    /* LaCrosse TX141THBv2 — preamble, 40/41-bit payloads, and checksum */
    RUN_TEST(test_lacrosse_41bit_payload_is_not_truncated);
    RUN_TEST(test_lacrosse_40bit_full_frame);
    RUN_TEST(test_lacrosse_41bit_full_frame);
    RUN_TEST(test_lacrosse_rejects_bad_checksum);

    /* Weather framing and semantic-validation regressions */
    RUN_TEST(test_gt_wt03_full_41bit_frame);
    RUN_TEST(test_gt_wt03_rejects_bad_checksum);
    RUN_TEST(test_ambient_weather_manchester_header_and_polarity);
    RUN_TEST(test_ambient_weather_alternate_header);
    RUN_TEST(test_ambient_weather_rejects_bad_checksum);
    RUN_TEST(test_solight_te44_ppm_bit_mapping);
    RUN_TEST(test_solight_te44_rejects_bad_checksum);
    RUN_TEST(test_nexus_th_ppm_framing);
    RUN_TEST(test_nexus_th_rejects_invalid_constant);
    RUN_TEST(test_generic_weather_rejects_bad_checksum_without_clearing_pulses);
    RUN_TEST(test_generic_weather_accepts_valid_checksum);

    return UNITY_END();
}
