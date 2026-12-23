/* See COPYING.txt for license details. */

/*
 * test_ford_v3_decode.c
 *
 * Host unit tests for Sub_Ghz/protocols/m1_ford_v3_decode.c — the ported
 * ProtoPirate "Ford V3" automotive keyfob decoder (US and EU field variants).
 */

#include <string.h>
#include "unity.h"
#include "m1_sub_ghz_decenc.h"

#define FV3_BYTES 13u
#define FV3_BITS  104u
#define FV3_TE_SHORT 240u
#define FV3_TE_LONG  480u
#define FV3_VARIANT_EU 0u
#define FV3_VARIANT_US 1u

bool m1_ford_v3_parse_frame(const uint8_t raw[FV3_BYTES],
                            uint8_t *variant, uint32_t *serial,
                            uint8_t *button, uint16_t *counter);
uint8_t subghz_decode_ford_v3(uint16_t p, uint16_t pulsecount);

void setUp(void) { memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl)); }
void tearDown(void) {}

static uint16_t build_manchester_pulses(const uint8_t *raw, uint16_t nbits,
                                        uint16_t te_short, uint16_t te_long)
{
    uint8_t cells[256 * 2u];
    uint16_t nc = 0;
    for (uint16_t b = 0; b < nbits; b++)
    {
        uint8_t bit = (raw[b >> 3] >> (7u - (b & 7u))) & 1u;
        if (bit) { cells[nc++] = 1; cells[nc++] = 0; }
        else     { cells[nc++] = 0; cells[nc++] = 1; }
    }
    uint16_t np = 0, i = 0;
    while (i < nc)
    {
        uint16_t run = 1;
        while (i + run < nc && cells[i + run] == cells[i]) run++;
        subghz_decenc_ctl.pulse_times[np++] = (run >= 2) ? te_long : te_short;
        i += run;
    }
    return np;
}

static uint16_t add_ford_v3_preamble(uint16_t pulse_count)
{
    const uint16_t prefix_count = 31u;
    memmove(&subghz_decenc_ctl.pulse_times[prefix_count],
            subghz_decenc_ctl.pulse_times,
            pulse_count * sizeof(subghz_decenc_ctl.pulse_times[0]));
    for (uint16_t i = 0; i < prefix_count - 1u; i++)
        subghz_decenc_ctl.pulse_times[i] = FV3_TE_SHORT;
    subghz_decenc_ctl.pulse_times[prefix_count - 1u] = FV3_TE_LONG;
    return (uint16_t)(pulse_count + prefix_count);
}

static void make_frame_us(uint8_t raw[FV3_BYTES])
{
    memset(raw, 0, FV3_BYTES);
    raw[0] = 0xFF;
    raw[1] = 0x12; raw[2] = 0x34; raw[3] = 0x56; raw[4] = 0x78; /* serial */
    raw[5] = 0x80;                                  /* flag bit7 set -> US */
    raw[6] = 0x02;                                  /* button = Unlock */
    raw[7] = 0x11; raw[8] = 0x22;                   /* counter 0x1122 (plain) */
}

static void make_frame_eu(uint8_t raw[FV3_BYTES])
{
    memset(raw, 0, FV3_BYTES);
    raw[0] = 0xFF;                                  /* LDV-shaped EU frame */
    raw[1] = 0x12; raw[2] = 0x34; raw[3] = 0x56; raw[4] = 0x78; /* serial */
    raw[5] = 0x00;
    raw[6] = 0x68;                                  /* LDV Lock, not a US button */
    raw[7] = 0x11; raw[8] = 0x22;                   /* counter inverted on read */
}

void test_parse_us_fields(void)
{
    uint8_t raw[FV3_BYTES]; make_frame_us(raw);
    uint8_t var = 0, btn = 0; uint32_t serial = 0; uint16_t cnt = 0;
    TEST_ASSERT_TRUE(m1_ford_v3_parse_frame(raw, &var, &serial, &btn, &cnt));
    TEST_ASSERT_EQUAL_UINT8(FV3_VARIANT_US, var);
    TEST_ASSERT_EQUAL_HEX32(0x12345678u, serial);
    TEST_ASSERT_EQUAL_HEX8(0x02u, btn);
    TEST_ASSERT_EQUAL_HEX16(0x1122u, cnt);
}

void test_parse_eu_fields(void)
{
    uint8_t raw[FV3_BYTES]; make_frame_eu(raw);
    uint8_t var = 0, btn = 0; uint32_t serial = 0; uint16_t cnt = 0;
    TEST_ASSERT_TRUE(m1_ford_v3_parse_frame(raw, &var, &serial, &btn, &cnt));
    TEST_ASSERT_EQUAL_UINT8(FV3_VARIANT_EU, var);
    TEST_ASSERT_EQUAL_HEX32(0x12345678u, serial);
    TEST_ASSERT_EQUAL_HEX8(0x01u, btn);          /* LDV fallback -> Lock(1) */
    /* counter = ((~0x11)<<8)|(~0x22) = 0xEEDD */
    TEST_ASSERT_EQUAL_HEX16(0xEEDDu, cnt);
}

void test_parse_eu_zero_header(void)
{
    uint8_t raw[FV3_BYTES]; make_frame_eu(raw);
    raw[0] = 0x00;
    raw[6] = 0xFE;
    uint8_t var = 0, btn = 0; uint16_t cnt = 0;
    TEST_ASSERT_TRUE(m1_ford_v3_parse_frame(raw, &var, NULL, &btn, &cnt));
    TEST_ASSERT_EQUAL_UINT8(FV3_VARIANT_EU, var);
    TEST_ASSERT_EQUAL_HEX8(0x01, btn);
    TEST_ASSERT_EQUAL_HEX16(0xEEDD, cnt);
}

void test_capture_raw_packing_and_variant(void)
{
    SubGHz_Dec_Info_t info = {0};
    info.protocol = FORD_V3;
    info.key = 0xFF12345678800711ULL;
    info.key2 = 0x2211223344ULL;
    uint8_t raw[14];
    TEST_ASSERT_EQUAL_UINT8(13, subghz_capture_raw_bytes(&info, raw));
    const uint8_t expected[13] = {
        0xFF, 0x12, 0x34, 0x56, 0x78, 0x80, 0x07, 0x11,
        0x22, 0x11, 0x22, 0x33, 0x44,
    };
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, raw, sizeof(expected));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_ford_v3_variant(&info));
    info.protocol = FIAT_V2;
    TEST_ASSERT_EQUAL_UINT8(14, subghz_capture_raw_len(FIAT_V2));
    TEST_ASSERT_EQUAL_UINT8(0, subghz_capture_ford_v3_variant(&info));
}

void test_parse_us_escape_flag_and_extra_buttons(void)
{
    uint8_t raw[FV3_BYTES]; make_frame_us(raw);
    raw[5] = 0x08;
    raw[6] = 0x07;
    uint8_t var = 0, btn = 0;
    TEST_ASSERT_TRUE(m1_ford_v3_parse_frame(raw, &var, NULL, &btn, NULL));
    TEST_ASSERT_EQUAL_UINT8(FV3_VARIANT_US, var);
    TEST_ASSERT_EQUAL_HEX8(0x07, btn);

    raw[6] = 0x06;
    TEST_ASSERT_TRUE(m1_ford_v3_parse_frame(raw, &var, NULL, &btn, NULL));
    TEST_ASSERT_EQUAL_HEX8(0x06, btn);
}

void test_parse_rejects_zero_serial(void)
{
    uint8_t raw[FV3_BYTES]; make_frame_us(raw);
    raw[1] = raw[2] = raw[3] = raw[4] = 0x00;
    TEST_ASSERT_FALSE(m1_ford_v3_parse_frame(raw, NULL, NULL, NULL, NULL));
}

void test_decode_us_waveform(void)
{
    uint8_t raw[FV3_BYTES]; make_frame_us(raw);
    uint16_t n = add_ford_v3_preamble(
        build_manchester_pulses(raw, FV3_BITS, FV3_TE_SHORT, FV3_TE_LONG));
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_ford_v3(FORD_V3, n));
    TEST_ASSERT_EQUAL_UINT16(FORD_V3, subghz_decenc_ctl.ndecodedprotocol);
    TEST_ASSERT_EQUAL_HEX32(0x12345678u, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX8(0x02u, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_HEX64(0xFF12345678800211ULL, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX64(0x2200000000ULL, subghz_decenc_ctl.n32_key2);
}

void test_decode_eu_requires_preamble(void)
{
    uint8_t raw[FV3_BYTES]; make_frame_eu(raw);
    uint16_t n = build_manchester_pulses(raw, FV3_BITS, FV3_TE_SHORT, FV3_TE_LONG);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_ford_v3(FORD_V3, n));

    n = add_ford_v3_preamble(n);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_ford_v3(FORD_V3, n));
    TEST_ASSERT_EQUAL_UINT16(FORD_V3, subghz_decenc_ctl.ndecodedprotocol);
    TEST_ASSERT_EQUAL_HEX32(0x12345678u, subghz_decenc_ctl.n32_serialnumber);
}

void test_decode_us_rejects_frame_with_trailing_byte(void)
{
    uint8_t raw[FV3_BYTES + 1u] = {0};
    make_frame_us(raw);
    uint16_t n = add_ford_v3_preamble(
        build_manchester_pulses(raw, FV3_BITS + 8u, FV3_TE_SHORT, FV3_TE_LONG));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_ford_v3(FORD_V3, n));
}

static void set_raw_bit(uint8_t *raw, uint8_t bit)
{
    raw[bit >> 3] |= (uint8_t)(1u << (7u - (bit & 7u)));
}

void test_decode_eu_rejects_revers_rb2_stream(void)
{
    uint8_t raw[FV3_BYTES] = {0};
    for (uint8_t bit = 0; bit < 32u; bit++)
        set_raw_bit(raw, bit);
    const uint32_t id = 0x2ABCDEu;
    for (uint8_t j = 0; j < 22u; j++)
        if ((id >> (21u - j)) & 1u)
            set_raw_bit(raw, (uint8_t)(32u + j));
    for (uint8_t j = 0; j < 10u; j++)
        if ((0x200u >> (9u - j)) & 1u)
            set_raw_bit(raw, (uint8_t)(54u + j));
    for (uint8_t bit = 0; bit < 40u; bit++)
        if ((raw[bit >> 3] >> (7u - (bit & 7u))) & 1u)
            set_raw_bit(raw, (uint8_t)(bit + 64u));

    uint16_t n = add_ford_v3_preamble(
        build_manchester_pulses(raw, FV3_BITS, FV3_TE_SHORT, FV3_TE_LONG));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_ford_v3(FORD_V3, n));
}

void test_decode_rejects_ldv_overlap_frame(void)
{
    const uint8_t raw[FV3_BYTES] = {
        0x44, 0x43, 0xA8, 0x8F, 0x90, 0x65, 0x68,
        0x00, 0x00, 0x09, 0x48, 0xED, 0xD7,
    };
    uint16_t n = add_ford_v3_preamble(
        build_manchester_pulses(raw, FV3_BITS, FV3_TE_SHORT, FV3_TE_LONG));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_ford_v3(FORD_V3, n));
}

void test_decode_rejects_noise(void)
{
    for (uint16_t i = 0; i < 64; i++)
        subghz_decenc_ctl.pulse_times[i] = (uint16_t)(1500 + i * 9);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_ford_v3(FORD_V3, 64));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_us_fields);
    RUN_TEST(test_parse_eu_fields);
    RUN_TEST(test_capture_raw_packing_and_variant);
    RUN_TEST(test_parse_eu_zero_header);
    RUN_TEST(test_parse_us_escape_flag_and_extra_buttons);
    RUN_TEST(test_parse_rejects_zero_serial);
    RUN_TEST(test_decode_us_waveform);
    RUN_TEST(test_decode_eu_requires_preamble);
    RUN_TEST(test_decode_us_rejects_frame_with_trailing_byte);
    RUN_TEST(test_decode_eu_rejects_revers_rb2_stream);
    RUN_TEST(test_decode_rejects_ldv_overlap_frame);
    RUN_TEST(test_decode_rejects_noise);
    return UNITY_END();
}
