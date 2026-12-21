/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"
#include "subghz_weather_parse.h"

uint8_t subghz_decode_linear(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_keeloq(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hormann(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_marantec(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_starline(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_smc5326(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_power_smart(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_ido(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_security_plus_10(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_infactory(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bin_raw(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_dickert_mahs(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hollarm(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_holtek_base(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_intertechno_v3(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_kia_seed(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_legrand(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_linear_delta3(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_marantec24(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_nero_sketch(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_phoenix_v2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_elplast(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honeywell_wdb(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_keyfinder(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_x10(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_pocsag(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_acurite_592txr(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_acurite_986(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_acurite_5n1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_tx_8300(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_oregon_v1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_oregon3(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_jarolift(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_security_plus_20(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_oregon_v2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_acurite(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_lacrosse_tx(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_faac_slh(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_somfy_telis(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_beninca_arc(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hormann_bisecur(uint16_t p, uint16_t pulsecount);

const SubGhzProtocolDef subghz_protocol_registry[] = {
    [LINEAR_10BIT] = {
        .name = "Linear", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 500, .te_long = 1500, .te_delta = 350,
                   .min_count_bit_for_found = 10},
    },
    [KEELOQ] = {
        .name = "KeeLoq", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 400, .te_long = 800, .te_delta = 180,
                   .min_count_bit_for_found = 64},
    },
    [HORMANN] = {
        .name = "Hormann HSM", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 500, .te_long = 1000, .te_delta = 200,
                   .min_count_bit_for_found = 44},
    },
    [MARANTEC] = {
        .name = "Marantec", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 1000, .te_long = 2000, .te_delta = 200,
                   .min_count_bit_for_found = 49},
    },
    [STAR_LINE] = {
        .name = "Star Line", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 250, .te_long = 500, .te_delta = 120,
                   .min_count_bit_for_found = 64},
    },
    [SMC5326] = {
        .name = "SMC5326", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 300, .te_long = 900, .te_delta = 200,
                   .min_count_bit_for_found = 25},
    },
    [POWER_SMART] = {
        .name = "Power Smart", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 225, .te_long = 450, .te_delta = 100,
                   .min_count_bit_for_found = 64},
    },
    [IDO] = {
        .name = "iDo 117/111", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 450, .te_long = 1450, .te_delta = 150,
                   .min_count_bit_for_found = 48},
    },
    [SECURITY_PLUS_10] = {
        .name = "Security+ 1.0", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 500, .te_long = 1500, .te_delta = 100,
                   .min_count_bit_for_found = 40},
    },
    [INFACTORY] = {
        .name = "inFactory-TH", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 500, .te_long = 2000, .te_delta = 150,
                   .preamble_bits = 4, .min_count_bit_for_found = 40},
    },
    [BIN_RAW] = {
        .name = "BinRAW", .type = SubGhzProtocolTypeRAW,
        .timing = {.te_short = 30, .te_long = 65000},
    },
    [DICKERT_MAHS] = {
        .name = "Dickert_MAHS", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 400, .te_long = 800, .te_delta = 100,
                   .min_count_bit_for_found = 36},
    },
    [HOLLARM] = {
        .name = "Hollarm", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 200, .te_long = 1000, .te_delta = 200,
                   .min_count_bit_for_found = 42},
    },
    [HOLTEK_BASE] = {
        .name = "Holtek", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 430, .te_long = 870, .te_delta = 100,
                   .min_count_bit_for_found = 40},
    },
    [INTERTECHNO_V3] = {
        .name = "Intertechno_V3", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 275, .te_long = 1375, .te_delta = 150,
                   .min_count_bit_for_found = 32},
    },
    [KIA_SEED] = {
        .name = "KIA Seed", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 250, .te_long = 500, .te_delta = 100,
                   .min_count_bit_for_found = 61},
    },
    [LEGRAND] = {
        .name = "Legrand", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 375, .te_long = 1125, .te_delta = 150,
                   .min_count_bit_for_found = 18},
    },
    [LINEAR_DELTA3] = {
        .name = "LinearDelta3", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 500, .te_long = 2000, .te_delta = 150,
                   .min_count_bit_for_found = 8},
    },
    [MARANTEC24] = {
        .name = "Marantec24", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 800, .te_long = 1600, .te_delta = 200,
                   .min_count_bit_for_found = 24},
    },
    [NERO_SKETCH] = {
        .name = "Nero Sketch", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 330, .te_long = 660, .te_delta = 150,
                   .min_count_bit_for_found = 40},
    },
    [PHOENIX_V2] = {
        .name = "Phoenix_V2", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 427, .te_long = 853, .te_delta = 100,
                   .min_count_bit_for_found = 52},
    },
    [ELPLAST] = {
        .name = "Elplast", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 230, .te_long = 1550, .te_delta = 160,
                   .min_count_bit_for_found = 18},
    },
    [HONEYWELL_WDB] = {
        .name = "Honeywell_WDB", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 160, .te_long = 320, .te_delta = 60,
                   .min_count_bit_for_found = 48},
    },
    [KEYFINDER] = {
        .name = "KeyFinder", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 400, .te_long = 1200, .te_delta = 150,
                   .min_count_bit_for_found = 24},
    },
    [X10] = {
        .name = "X10", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 600, .te_long = 1800, .te_delta = 100,
                   .min_count_bit_for_found = 32},
    },
    [POCSAG] = {
        .name = "POCSAG", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 833, .te_long = 833, .te_delta = 100},
    },
    [ACURITE_592TXR] = {
        .name = "Acurite_592TXR", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 200, .te_long = 400, .te_delta = 90,
                   .min_count_bit_for_found = 56},
    },
    [ACURITE_986] = {
        .name = "Acurite-986", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 800, .te_long = 1750, .te_delta = 50,
                   .min_count_bit_for_found = 40},
    },
    [ACURITE_5N1] = {
        .name = "Acurite 5n1", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 200, .te_long = 400, .te_delta = 90,
                   .min_count_bit_for_found = 64},
    },
    [TX_8300] = {
        .name = "TX8300", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 1940, .te_long = 3880, .te_delta = 250,
                   .min_count_bit_for_found = 72},
    },
    [OREGON_V1] = {
        .name = "Oregon-v1", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 1465, .te_long = 2930, .te_delta = 350,
                   .min_count_bit_for_found = 32},
    },
    [OREGON3] = {
        .name = "Oregon3", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 500, .te_long = 1100, .te_delta = 300,
                   .min_count_bit_for_found = 32},
    },
    [JAROLIFT] = {
        .name = "Jarolift", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 400, .te_long = 800, .te_delta = 167,
                   .min_count_bit_for_found = 72},
    },
    [SECURITY_PLUS_20] = {
        .name = "Security+ 2.0", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 250, .te_long = 500, .te_delta = 110,
                   .min_count_bit_for_found = 62},
    },
    [OREGON_V2] = {
        .name = "Oregon2", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 500, .te_long = 1000, .te_delta = 200,
                   .min_count_bit_for_found = 32},
    },
    [ACURITE] = {
        .name = "Acurite", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 200, .te_long = 400, .te_delta = 90,
                   .min_count_bit_for_found = 56},
    },
    [LACROSSE_TX] = {
        .name = "LaCrosse_TX", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 550, .te_long = 1300, .te_delta = 120,
                   .min_count_bit_for_found = 40},
    },
    [FAAC_SLH] = {
        .name = "Faac SLH", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 255, .te_long = 595, .te_delta = 100,
                   .min_count_bit_for_found = 64},
    },
    [SOMFY_TELIS] = {
        .name = "Somfy Telis", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 640, .te_long = 1280, .te_delta = 250,
                   .min_count_bit_for_found = 56},
    },
    [BENINCA_ARC] = {
        .name = "Beninca ARC", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 300, .te_long = 600, .te_delta = 155,
                   .min_count_bit_for_found = 128},
    },
    [HORMANN_BISECUR] = {
        .name = "Hormann BiSecur", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 208, .te_long = 416, .te_delta = 104,
                   .min_count_bit_for_found = 176},
    },
};
const uint16_t subghz_protocol_registry_count =
    sizeof(subghz_protocol_registry) / sizeof(subghz_protocol_registry[0]);

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    memset(subghz_protocols_list_ptr, 0, 132 * sizeof(SubGHz_protocol_t));
    for (uint16_t i = 0; i < subghz_protocol_registry_count; i++)
    {
        subghz_protocols_list_ptr[i].te_short = subghz_protocol_registry[i].timing.te_short;
        subghz_protocols_list_ptr[i].te_long = subghz_protocol_registry[i].timing.te_long;
        subghz_protocols_list_ptr[i].te_tolerance =
            subghz_protocol_registry[i].timing.te_tolerance_pct;
        subghz_protocols_list_ptr[i].preamble_bits =
            subghz_protocol_registry[i].timing.preamble_bits;
        subghz_protocols_list_ptr[i].data_bits =
            subghz_protocol_registry[i].timing.min_count_bit_for_found;
    }
}
void tearDown(void) {}

static void append_pair(uint16_t *idx, uint16_t first, uint16_t second)
{
    subghz_decenc_ctl.pulse_times[(*idx)++] = first;
    subghz_decenc_ctl.pulse_times[(*idx)++] = second;
}

static void append_pwm(uint16_t *idx, uint64_t data, uint8_t bits,
                       uint16_t te_short, uint16_t te_long)
{
    for (int8_t bit = (int8_t)bits - 1; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(idx, one ? te_long : te_short, one ? te_short : te_long);
    }
}

static void append_pwm_short_high_one(uint16_t *idx, uint64_t data, uint8_t bits,
                                      uint16_t te_short, uint16_t te_long)
{
    for (int8_t bit = (int8_t)bits - 1; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(idx, one ? te_short : te_long, one ? te_long : te_short);
    }
}

static void append_manchester(uint16_t *idx, ManchesterState *state,
                              uint64_t data, uint8_t bits,
                              uint16_t te_short, uint16_t te_long)
{
    for (int8_t bit = (int8_t)bits - 1; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        ManchesterState target = one ? ManchesterStateMid1 : ManchesterStateMid0;
        if (*state == ManchesterStateMid1)
        {
            if (target == ManchesterStateMid1)
                append_pair(idx, te_short, te_short);
            else
                subghz_decenc_ctl.pulse_times[(*idx)++] = te_long;
        }
        else
        {
            if (target == ManchesterStateMid1)
                subghz_decenc_ctl.pulse_times[(*idx)++] = te_long;
            else
                append_pair(idx, te_short, te_short);
        }
        *state = target;
    }
}

void test_linear_guard_and_data(void)
{
    const uint16_t data = 0x155;
    uint16_t idx = 0;
    append_pair(&idx, 500, 21000);
    append_pwm(&idx, data, 10, 500, 1500);
    append_pair(&idx, 500, 21000);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_linear(LINEAR_10BIT, idx));
    TEST_ASSERT_EQUAL_UINT16(10, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_keeloq_64bit_reversed_fields(void)
{
    const uint64_t data = 0xA1B2C3D4E5F60718ULL;
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 11; i++)
        append_pair(&idx, 400, 400);
    append_pair(&idx, 400, 4000);
    append_pwm_short_high_one(&idx, data, 64, 400, 800);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_keeloq(KEELOQ, idx));
    TEST_ASSERT_EQUAL_UINT16(64, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    uint64_t reversed = subghz_protocol_blocks_reverse_key(data, 64);
    TEST_ASSERT_EQUAL_UINT32((reversed >> 32) & 0x0FFFFFFFU,
                             subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8((reversed >> 32) >> 28,
                            subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)reversed,
                             subghz_decenc_ctl.n32_rollingcode);
}

void test_hormann_pattern_and_button(void)
{
    const uint64_t data = 0xFF00000A123ULL;
    uint16_t idx = 0;
    append_pair(&idx, 12000, 500);
    append_pwm(&idx, data, 44, 500, 1000);
    subghz_decenc_ctl.pulse_times[idx++] = 2500;

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_hormann(HORMANN, idx));
    TEST_ASSERT_EQUAL_UINT16(44, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT8((data >> 8) & 0x0F, subghz_decenc_ctl.n8_buttonid);
}

void test_hormann_rejects_missing_pattern(void)
{
    const uint64_t data = 0x1200000A120ULL;
    uint16_t idx = 0;
    append_pair(&idx, 12000, 500);
    append_pwm(&idx, data, 44, 500, 1000);
    subghz_decenc_ctl.pulse_times[idx++] = 2500;
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_hormann(HORMANN, idx));
}

void test_marantec_manchester_49bit_frame(void)
{
    const uint64_t data = (1ULL << 48) | 0x30710DF869FULL;
    uint16_t idx = 0;
    ManchesterState state = ManchesterStateMid1;
    append_pair(&idx, 1000, 10000);
    append_manchester(&idx, &state, data, 48, 1000, 2000);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_marantec(MARANTEC, idx));
    TEST_ASSERT_EQUAL_UINT16(49, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT8((data >> 16) & 0x0F, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT32(((data >> 12) & 0xFFFFFF00U) | ((data >> 8) & 0xFFU),
                             subghz_decenc_ctl.n32_serialnumber);
}

void test_starline_equal_width_symbols_and_fields(void)
{
    const uint64_t data = 0xA1B2C3D4E5F60718ULL;
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 6; i++)
        append_pair(&idx, 1000, 1000);
    for (int8_t bit = 63; bit >= 0; bit--)
    {
        uint16_t duration = (data & (1ULL << bit)) ? 500 : 250;
        append_pair(&idx, duration, duration);
    }

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_starline(STAR_LINE, idx));
    TEST_ASSERT_EQUAL_UINT16(64, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    uint64_t reversed = subghz_protocol_blocks_reverse_key(data, 64);
    uint32_t fixed = (uint32_t)(reversed >> 32);
    TEST_ASSERT_EQUAL_UINT32(fixed & 0x00FFFFFFU,
                             subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(fixed >> 24, subghz_decenc_ctl.n8_buttonid);
}

void test_smc5326_full_frame(void)
{
    const uint32_t data = 0x1234567;
    uint16_t idx = 0;
    append_pair(&idx, 300, 7200);
    append_pwm(&idx, data, 25, 300, 900);
    append_pair(&idx, 300, 7500);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_smc5326(SMC5326, idx));
    TEST_ASSERT_EQUAL_UINT16(25, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_power_smart_inverted_manchester_and_integrity(void)
{
    const uint64_t data = 0xFD2137ACAADEC852ULL;
    uint16_t idx = 0;
    ManchesterState state = ManchesterStateMid1;
    append_manchester(&idx, &state, ~data, 64, 225, 450);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_power_smart(POWER_SMART, idx));
    TEST_ASSERT_EQUAL_UINT16(64, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT8(((data >> 54) & 2u) | ((data >> 40) & 1u),
                            subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT32(((data >> 33) & 0x3FFF00U) | ((data >> 32) & 0xFFU),
                             subghz_decenc_ctl.n32_serialnumber);
}

void test_power_smart_rejects_bad_integrity(void)
{
    const uint64_t data = 0xFD2137ACAADEC852ULL ^ 1u;
    uint16_t idx = 0;
    ManchesterState state = ManchesterStateMid1;
    append_manchester(&idx, &state, ~data, 64, 225, 450);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_power_smart(POWER_SMART, idx));
}

void test_ido_short_short_one_and_reversed_fields(void)
{
    const uint64_t data = 0xA1B2C3D4E5F6ULL;
    uint16_t idx = 0;
    append_pair(&idx, 4500, 4500);
    for (int8_t bit = 47; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(&idx, 450, one ? 450 : 1450);
    }

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_ido(IDO, idx));
    TEST_ASSERT_EQUAL_UINT16(48, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    uint64_t reversed = subghz_protocol_blocks_reverse_key(data, 48);
    TEST_ASSERT_EQUAL_UINT32(reversed & 0xFFFFFU, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8((reversed >> 20) & 0x0F, subghz_decenc_ctl.n8_buttonid);
}

static void append_secplus_symbol(uint16_t *idx, uint8_t symbol)
{
    static const uint16_t timing[3][2] = {
        {1500, 500}, {1000, 1000}, {500, 1500},
    };
    append_pair(idx, timing[symbol][0], timing[symbol][1]);
}

void test_secplus_v1_two_packet_waveform(void)
{
    uint8_t symbols[2][20];
    for (uint8_t packet = 0; packet < 2; packet++)
        for (uint8_t i = 0; i < 20; i++)
            symbols[packet][i] = (uint8_t)((packet + i * 2u) % 3u);

    uint16_t idx = 0;
    subghz_decenc_ctl.pulse_times[idx++] = 500;
    for (uint8_t i = 0; i < 20; i++)
        append_secplus_symbol(&idx, symbols[0][i]);
    subghz_decenc_ctl.pulse_times[idx++] = 59500;
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_security_plus_10(SECURITY_PLUS_10, idx));

    idx = 0;
    for (uint8_t i = 0; i < 20; i++)
        append_secplus_symbol(&idx, symbols[1][i]);
    subghz_decenc_ctl.pulse_times[idx++] = 58000;
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_security_plus_10(SECURITY_PLUS_10, idx));

    uint32_t rolling = 0;
    uint32_t fixed = 0;
    uint32_t acc = 0;
    for (uint8_t i = 0; i < 20; i += 2)
    {
        uint8_t digit = symbols[0][i];
        rolling = rolling * 3u + digit;
        acc += digit;
        digit = (uint8_t)((60u + symbols[0][i + 1] - acc) % 3u);
        fixed = fixed * 3u + digit;
        acc += digit;
    }
    acc = 0;
    for (uint8_t i = 0; i < 20; i += 2)
    {
        uint8_t digit = symbols[1][i];
        rolling = rolling * 3u + digit;
        acc += digit;
        digit = (uint8_t)((60u + symbols[1][i + 1] - acc) % 3u);
        fixed = fixed * 3u + digit;
        acc += digit;
    }
    rolling = reverse32(rolling);
    TEST_ASSERT_EQUAL_UINT64(((uint64_t)fixed << 32) | rolling,
                             subghz_decenc_ctl.n64_decodedvalue);
}

static uint64_t infactory_test_data(void)
{
    uint64_t data = ((uint64_t)0xA5U << 32) | ((uint64_t)0x04U << 24) |
                    ((uint64_t)1000U << 12) | (4U << 8) | (5U << 4) | 2U;
    uint8_t msg[] = {
        (uint8_t)(data >> 32),
        (uint8_t)(((data >> 24) & 0x0FU) | ((data & 0x0FU) << 4)),
        (uint8_t)(data >> 16), (uint8_t)(data >> 8), (uint8_t)data,
    };
    uint8_t crc = subghz_protocol_blocks_crc4(msg, 4, 0x13, 0) ^ (msg[4] >> 4);
    return data | ((uint64_t)crc << 28);
}

static void append_infactory_frame(uint64_t data)
{
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 4; i++)
        append_pair(&idx, 1000, 1000);
    append_pair(&idx, 500, 8000);
    for (int8_t bit = 39; bit >= 0; bit--)
        append_pair(&idx, 500, (data & (1ULL << bit)) ? 4000 : 2000);
    append_pair(&idx, 500, 16000);
    subghz_decenc_ctl.npulsecount = idx;
}

void test_infactory_ppm_crc_and_fields(void)
{
    uint64_t data = infactory_test_data();
    append_infactory_frame(data);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_infactory(INFACTORY, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT16(40, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_infactory_rejects_bad_crc(void)
{
    append_infactory_frame(infactory_test_data() ^ (1ULL << 28));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_infactory(INFACTORY, subghz_decenc_ctl.npulsecount));
}

void test_bin_raw_detects_pwm_ratio_and_te(void)
{
    const uint32_t data = 0xA55A1234U;
    uint16_t idx = 0;
    append_pwm(&idx, data, 32, 200, 600);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_bin_raw(BIN_RAW, idx));
    TEST_ASSERT_EQUAL_UINT16(32, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(200, subghz_decenc_ctl.ndecodeddelay);
}

void test_dickert_mahs_guard_start_and_inverse_pairs(void)
{
    const uint64_t data = 0xA5C3F6912ULL;
    uint16_t idx = 0;
    append_pair(&idx, 44800, 400);
    for (int8_t bit = 35; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(&idx, one ? 800 : 400, one ? 400 : 800);
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_dickert_mahs(DICKERT_MAHS, idx));
    TEST_ASSERT_EQUAL_UINT16(36, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

static void append_hollarm_frame(uint64_t data)
{
    uint64_t raw = data << 2;
    uint16_t idx = 0;
    append_pair(&idx, 200, 2400);
    for (int8_t bit = 41; bit >= 0; bit--)
        append_pair(&idx, 200, (raw & (1ULL << bit)) ? 1600 : 1000);
    subghz_decenc_ctl.pulse_times[idx - 1] = 2400;
    subghz_decenc_ctl.npulsecount = idx;
}

void test_hollarm_gap_offset_checksum_and_fields(void)
{
    const uint64_t data = 0xF0B93422FFULL;
    append_hollarm_frame(data);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_hollarm(HOLLARM, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT16(42, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT8(2, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT32((data & 0xFFFFFFF0000ULL) >> 16,
                             subghz_decenc_ctl.n32_serialnumber);
}

void test_hollarm_rejects_bad_checksum(void)
{
    append_hollarm_frame(0xF0B93422FEULL);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_hollarm(HOLLARM, subghz_decenc_ctl.npulsecount));
}

void test_holtek_guard_header_and_fields(void)
{
    const uint64_t data = 0x512345AAAEULL;
    uint16_t idx = 0;
    append_pair(&idx, 15480, 430);
    for (int8_t bit = 39; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(&idx, one ? 870 : 430, one ? 430 : 870);
    }
    append_pair(&idx, 15480, 430);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_holtek_base(HOLTEK_BASE, idx));
    TEST_ASSERT_EQUAL_UINT16(40, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32(subghz_protocol_blocks_reverse_key((data >> 16) & 0xFFFFFU, 20),
                             subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(0x1E, subghz_decenc_ctl.n8_buttonid);
}

static void append_intertechno_frame(uint64_t data, uint8_t bits)
{
    uint16_t idx = 0;
    append_pair(&idx, 275, 10450);
    append_pair(&idx, 275, 2750);
    for (int8_t bit = (int8_t)bits - 1; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        if (bits == 36 && bit == 8)
            append_pair(&idx, 275, 275);
        else
            append_pair(&idx, 275, one ? 1375 : 275);
        append_pair(&idx, 275, one ? 275 : 1375);
        if (bits == 36 && bit == 8)
            subghz_decenc_ctl.pulse_times[idx - 1] = 275;
    }
    append_pair(&idx, 275, 10450);
    subghz_decenc_ctl.npulsecount = idx;
}

void test_intertechno_v3_full_32bit_frame(void)
{
    const uint32_t data = 0x3F86C59FU;
    append_intertechno_frame(data, 32);
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_intertechno_v3(INTERTECHNO_V3, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT16(32, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((data >> 6) & 0x3FFFFFFU, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8((data >> 4) & 1U, subghz_decenc_ctl.n8_buttonid);
}

void test_intertechno_v3_dimming_frame(void)
{
    const uint64_t data = 0x42D2E8856ULL;
    append_intertechno_frame(data, 36);
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_intertechno_v3(INTERTECHNO_V3, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT16(36, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((data >> 10) & 0x3FFFFFFU, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(data & 0x0FU, subghz_decenc_ctl.n8_buttonid);
}

void test_kia_seed_preamble_start_and_61bit_payload(void)
{
    const uint64_t data = (1ULL << 60) | 0x0A1B2C3D4E5F607ULL;
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 16; i++)
        append_pair(&idx, 250, 250);
    append_pair(&idx, 500, 500);
    for (int8_t bit = 59; bit >= 0; bit--)
    {
        uint16_t duration = (data & (1ULL << bit)) ? 500 : 250;
        append_pair(&idx, duration, duration);
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_kia_seed(KIA_SEED, idx));
    TEST_ASSERT_EQUAL_UINT16(61, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_legrand_sync_and_inverse_pairs(void)
{
    const uint32_t data = 0x2A55AU;
    uint16_t idx = 0;
    bool first = (data & (1UL << 17)) != 0;
    subghz_decenc_ctl.pulse_times[idx++] = (uint16_t)(6000 + (first ? 375 : 1125));
    subghz_decenc_ctl.pulse_times[idx++] = first ? 1125 : 375;
    for (int8_t bit = 16; bit >= 0; bit--)
    {
        bool one = (data & (1UL << bit)) != 0;
        append_pair(&idx, one ? 375 : 1125, one ? 1125 : 375);
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_legrand(LEGRAND, idx));
    TEST_ASSERT_EQUAL_UINT16(18, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_linear_delta3_guard_and_terminal_bit(void)
{
    const uint8_t data = 0xA6;
    uint16_t idx = 0;
    subghz_decenc_ctl.pulse_times[idx++] = 35000;
    for (int8_t bit = 7; bit >= 0; bit--)
    {
        bool one = (data & (1U << bit)) != 0;
        append_pair(&idx, one ? 500 : 2000,
                    bit == 0 ? (one ? 36500 : 35000) : (one ? 3500 : 2000));
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_linear_delta3(LINEAR_DELTA3, idx));
    TEST_ASSERT_EQUAL_UINT16(8, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT8(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_marantec24_full_frame_and_fields(void)
{
    const uint32_t data = 0xAC05C8U;
    uint16_t idx = 0;
    subghz_decenc_ctl.pulse_times[idx++] = 14400;
    for (int8_t bit = 23; bit >= 0; bit--)
    {
        bool one = (data & (1UL << bit)) != 0;
        append_pair(&idx, one ? 800 : 1600,
                    bit == 0 ? 15200 : (one ? 3200 : 2400));
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_marantec24(MARANTEC24, idx));
    TEST_ASSERT_EQUAL_UINT16(24, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32(data >> 4, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(data & 0x0F, subghz_decenc_ctl.n8_buttonid);
}

void test_nero_sketch_full_preamble_and_stop(void)
{
    const uint64_t data = 0xA5C3F69127ULL;
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 47; i++)
        append_pair(&idx, 330, 330);
    append_pair(&idx, 1320, 330);
    append_pwm(&idx, data, 40, 330, 660);
    append_pair(&idx, 990, 330);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_nero_sketch(NERO_SKETCH, idx));
    TEST_ASSERT_EQUAL_UINT16(40, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_phoenix_v2_guard_reversed_fields_and_counter(void)
{
    const uint64_t decoded = 0xC63E01B9615720ULL;
    const uint64_t data = subghz_protocol_blocks_reverse_key(decoded, 56) & 0xFFFFFFFFFFFFFULL;
    uint16_t idx = 0;
    append_pair(&idx, 25620, 2562);
    for (int8_t bit = 51; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(&idx, one ? 427 : 853, one ? 853 : 427);
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_phoenix_v2(PHOENIX_V2, idx));
    TEST_ASSERT_EQUAL_UINT16(52, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32(0xB9615720U, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT32(0x025CU, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decenc_ctl.n8_buttonid);
}

void test_elplast_guard_and_terminal_bit(void)
{
    const uint32_t data = 0x32C0AU;
    uint16_t idx = 0;
    subghz_decenc_ctl.pulse_times[idx++] = 12400;
    for (int8_t bit = 17; bit >= 0; bit--)
    {
        bool one = (data & (1UL << bit)) != 0;
        append_pair(&idx, one ? 1550 : 230,
                    bit == 0 ? 12400 : (one ? 230 : 1550));
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_elplast(ELPLAST, idx));
    TEST_ASSERT_EQUAL_UINT16(18, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(data, subghz_decenc_ctl.n64_decodedvalue);
}

static uint64_t honeywell_wdb_test_data(void)
{
    uint64_t data = 0xA123456789A0ULL;
    return data | subghz_protocol_blocks_get_parity(data >> 1, 47);
}

void test_honeywell_wdb_header_parity_and_footer(void)
{
    uint64_t data = honeywell_wdb_test_data();
    uint16_t idx = 0;
    append_pair(&idx, 160, 480);
    append_pwm(&idx, data, 48, 160, 320);
    subghz_decenc_ctl.pulse_times[idx++] = 480;
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_honeywell_wdb(HONEYWELL_WDB, idx));
    TEST_ASSERT_EQUAL_UINT16(48, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((data >> 28) & 0xFFFFFU, subghz_decenc_ctl.n32_serialnumber);
}

void test_honeywell_wdb_rejects_bad_parity(void)
{
    uint16_t idx = 0;
    append_pair(&idx, 160, 480);
    append_pwm(&idx, honeywell_wdb_test_data() ^ 1U, 48, 160, 320);
    subghz_decenc_ctl.pulse_times[idx++] = 480;
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_honeywell_wdb(HONEYWELL_WDB, idx));
}

void test_keyfinder_payload_end_sequence_and_fields(void)
{
    const uint32_t data = 0xC396FEU;
    uint16_t idx = 0;
    append_pair(&idx, 400, 4000);
    append_pwm_short_high_one(&idx, data, 24, 400, 1200);
    for (uint8_t i = 0; i < 3; i++)
        append_pair(&idx, 400, 400);
    append_pair(&idx, 400, 4000);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_keyfinder(KEYFINDER, idx));
    TEST_ASSERT_EQUAL_UINT16(24, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32(data >> 4, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(data & 0x0F, subghz_decenc_ctl.n8_buttonid);
}

void test_keyfinder_rejects_missing_end_sequence(void)
{
    uint16_t idx = 0;
    append_pair(&idx, 400, 4000);
    append_pwm_short_high_one(&idx, 0xC396FEU, 24, 400, 1200);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_keyfinder(KEYFINDER, idx));
}

static void append_x10_data(uint32_t data, bool preamble)
{
    uint16_t idx = 0;
    if (preamble)
        append_pair(&idx, 9600, 4800);
    for (int8_t bit = 31; bit >= 0; bit--)
        append_pair(&idx, 600, (data & (1UL << bit)) ? 1800 : 600);
    append_pair(&idx, 600, 43200);
    subghz_decenc_ctl.npulsecount = idx;
}

void test_x10_full_frame_complements_and_fields(void)
{
    const uint32_t data = 0xA55A9669U;
    append_x10_data(data, true);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_x10(X10, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT16(32, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((data >> 28) & 0x0FU, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(((data >> 24) & 7U) | ((data >> 8) & 0xF8U),
                            subghz_decenc_ctl.n8_buttonid);
}

void test_x10_rejects_missing_preamble(void)
{
    append_x10_data(0xA55A9669U, false);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_x10(X10, subghz_decenc_ctl.npulsecount));
}

static void append_nrz_word(uint16_t *idx, uint32_t data, uint8_t bits, uint16_t te)
{
    for (int8_t bit = (int8_t)bits - 1; bit >= 0; bit--)
    {
        bool level = (data & (1UL << bit)) == 0;
        if (*idx > 0 && (((*idx - 1u) & 1u) == 0) == level)
            subghz_decenc_ctl.pulse_times[*idx - 1u] += te;
        else
            subghz_decenc_ctl.pulse_times[(*idx)++] = te;
    }
}

void test_pocsag_nrz_sync_address_and_idle(void)
{
    const uint32_t ric = 0x12340U;
    const uint32_t address = ((ric >> 3) << 13) | (3U << 11);
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 24; i++)
        append_pair(&idx, 833, 833);
    append_nrz_word(&idx, 0x7CD215D8UL, 32, 833);
    append_nrz_word(&idx, address, 32, 833);
    append_nrz_word(&idx, 0x7A89C197UL, 32, 833);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_pocsag(POCSAG, idx));
    TEST_ASSERT_EQUAL_UINT16(64, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(ric, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(3, subghz_decenc_ctl.n8_buttonid);
}

static uint64_t acurite_592_test_data(void)
{
    uint8_t msg[7] = {0xC1, 0x23, 0x44, 0x45, 0x03, 0xE8, 0};
    for (uint8_t i = 2; i < 6; i++)
        msg[i] |= subghz_protocol_blocks_parity8(msg[i]) << 7;
    msg[6] = subghz_protocol_blocks_add_bytes(msg, 6);
    uint64_t data = 0;
    for (uint8_t i = 0; i < 7; i++)
        data = (data << 8) | msg[i];
    return data;
}

static void append_acurite_592_data(uint64_t data, bool preamble)
{
    uint16_t idx = 0;
    if (preamble)
        for (uint8_t i = 0; i < 4; i++)
            append_pair(&idx, 600, 600);
    append_pwm(&idx, data, 56, 200, 400);
    append_pair(&idx, 200, 2000);
    subghz_decenc_ctl.npulsecount = idx;
}

void test_acurite_592txr_preamble_checksum_and_parity(void)
{
    uint64_t data = acurite_592_test_data();
    append_acurite_592_data(data, true);
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_acurite_592txr(ACURITE_592TXR, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT16(56, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((data >> 40) & 0x3FFFU, subghz_decenc_ctl.n32_serialnumber);
}

void test_acurite_592txr_rejects_missing_preamble(void)
{
    append_acurite_592_data(acurite_592_test_data(), false);
    TEST_ASSERT_EQUAL_UINT8(1,
        subghz_decode_acurite_592txr(ACURITE_592TXR, subghz_decenc_ctl.npulsecount));
}

void test_acurite_986_sync_gap_bits_and_lsb_crc(void)
{
    const uint64_t data = 0x64AB620076ULL;
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 4; i++)
        append_pair(&idx, 800, 1750);
    for (int8_t bit = 39; bit >= 0; bit--)
        append_pair(&idx, 800, (data & (1ULL << bit)) ? 1200 : 800);
    append_pair(&idx, 800, 5000);
    uint8_t msg[] = {0x64, 0xAB, 0x62, 0x00};
    TEST_ASSERT_EQUAL_UINT8(0x76, subghz_protocol_blocks_crc8(msg, 4, 0x07, 0));
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_acurite_986(ACURITE_986, idx));
    TEST_ASSERT_EQUAL_UINT16(40, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)subghz_protocol_blocks_reverse_key((data >> 24) & 0xFF, 8) << 8 |
                             subghz_protocol_blocks_reverse_key((data >> 16) & 0xFF, 8),
                             subghz_decenc_ctl.n32_serialnumber);
}

static uint64_t acurite_5n1_test_data(uint8_t type)
{
    uint8_t msg[8] = {0xC1, 0x23, type, 0x12, 0x03, 0x45, 0x56, 0};
    msg[2] |= 0x40;
    for (uint8_t i = 2; i < 7; i++)
        msg[i] = (msg[i] & 0x7FU) | (subghz_protocol_blocks_parity8(msg[i] & 0x7FU) << 7);
    msg[7] = subghz_protocol_blocks_add_bytes(msg, 7);
    uint64_t data = 0;
    for (uint8_t i = 0; i < 8; i++)
        data = (data << 8) | msg[i];
    return data;
}

static void append_acurite_5n1_frame(uint64_t data)
{
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 4; i++)
        append_pair(&idx, 600, 600);
    append_pwm(&idx, data, 64, 200, 400);
    append_pair(&idx, 200, 2000);
    subghz_decenc_ctl.npulsecount = idx;
}

void test_acurite_5n1_full_sum_parity_and_type(void)
{
    uint64_t data = acurite_5n1_test_data(0x38);
    append_acurite_5n1_frame(data);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_acurite_5n1(ACURITE_5N1, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT16(64, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((data >> 48) & 0x3FFFU, subghz_decenc_ctl.n32_serialnumber);
}

void test_acurite_5n1_rejects_valid_checksum_wrong_type(void)
{
    append_acurite_5n1_frame(acurite_5n1_test_data(0x31));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_acurite_5n1(ACURITE_5N1, subghz_decenc_ctl.npulsecount));
}

void test_tx_8300_implicit_bit_dual_package_and_checksum(void)
{
    const uint32_t package1 = 0x345ABC67U;
    const uint32_t package2 = ~package1;
    uint16_t x = 0, y = 0;
    for (uint8_t i = 0; i < 32; i += 4)
    {
        x += (package1 >> i) & 0x0FU;
        y += (package1 >> i) & 5U;
    }
    uint8_t crc = (uint8_t)(((~x & 0x0FU) << 4) | (~y & 0x0FU));
    uint64_t low = ((uint64_t)package2 << 8) | crc;
    uint16_t idx = 0;
    subghz_decenc_ctl.pulse_times[idx++] = 3880;
    subghz_decenc_ctl.pulse_times[idx++] = 3880;
    for (int8_t bit = 70; bit >= 0; bit--)
    {
        bool one = bit >= 40 ? ((package1 >> (bit - 40)) & 1U) :
                   bit >= 8 ? ((package2 >> (bit - 8)) & 1U) : ((low >> bit) & 1U);
        append_pair(&idx, 1940, one ? 3880 : 1940);
    }
    append_pair(&idx, 1940, 10000);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_tx_8300(TX_8300, idx));
    TEST_ASSERT_EQUAL_UINT16(32, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(package1, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((package1 >> 12) & 0x7FU, subghz_decenc_ctl.n32_serialnumber);
}

static uint32_t reverse32_test(uint32_t value)
{
    return (uint32_t)subghz_protocol_blocks_reverse_key(value, 32);
}

void test_oregon_v1_sync_manchester_reversal_and_checksum(void)
{
    uint32_t decoded = 0x12345A67U;
    uint16_t sum = (decoded & 0xFFU) + ((decoded >> 8) & 0xFFU) + ((decoded >> 16) & 0xFFU);
    sum = (sum & 0xFFU) + (sum >> 8);
    decoded = (decoded & 0x00FFFFFFU) | ((uint32_t)sum << 24);
    uint32_t raw = reverse32_test(decoded);
    uint16_t idx = 0;
    append_pair(&idx, 5860, 5200);
    ManchesterState state = ManchesterStateMid1;
    append_manchester(&idx, &state, ~raw, 32, 1465, 2930);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_oregon_v1(OREGON_V1, idx));
    TEST_ASSERT_EQUAL_UINT16(32, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(raw, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32(decoded & 0xFFU, subghz_decenc_ctl.n32_serialnumber);
}

static uint32_t reverse_nibbles_test(uint32_t value)
{
    value = ((value & 0x55555555U) << 1) | ((value & 0xAAAAAAAAU) >> 1);
    return ((value & 0x33333333U) << 2) | ((value & 0xCCCCCCCCU) >> 2);
}

static uint64_t oregon3_test_var(uint32_t fixed, uint32_t payload)
{
    uint64_t var = (uint64_t)payload << 8;
    uint64_t work = var >> 4;
    uint8_t sum = fixed & 0x0FU;
    for (uint8_t i = 1; i < 8; i++)
    {
        fixed >>= 4;
        work >>= 4;
        sum = (uint8_t)(sum + (fixed & 0x0FU) + (work & 0x0FU));
    }
    return var | (uint8_t)((sum >> 4) | (sum << 4));
}

static uint32_t oregon2_test_var(uint32_t fixed, uint32_t payload)
{
    uint32_t var = payload << 8;
    uint32_t work = var >> 8;
    uint8_t sum = fixed & 0x0FU;
    for (uint8_t i = 1; i < 8; i++)
    {
        fixed >>= 4;
        work >>= 4;
        sum = (uint8_t)(sum + (fixed & 0x0FU) + (work & 0x0FU));
    }
    return var | (uint8_t)((sum >> 4) | (sum << 4));
}

static void append_oregon3_frame(uint32_t fixed, uint64_t var)
{
    uint32_t raw_fixed = reverse_nibbles_test(fixed);
    uint64_t raw_var = ((var & 0x5555555555555555ULL) << 1) |
                       ((var & 0xAAAAAAAAAAAAAAAAULL) >> 1);
    raw_var = ((raw_var & 0x3333333333333333ULL) << 2) |
              ((raw_var & 0xCCCCCCCCCCCCCCCCULL) >> 2);
    uint16_t idx = 0;
    ManchesterState state = ManchesterStateMid1;
    append_manchester(&idx, &state, 0x1FFFFFF5U, 29, 500, 1100);
    append_manchester(&idx, &state, raw_fixed, 32, 500, 1100);
    for (int8_t bit = 35; bit >= 0; bit--)
        append_manchester(&idx, &state, (raw_var >> bit) & 1U, 1, 500, 1100);
    memmove(subghz_decenc_ctl.pulse_times, subghz_decenc_ctl.pulse_times + 1,
            (--idx) * sizeof(uint16_t));
    subghz_decenc_ctl.npulsecount = idx;
}

void test_oregon3_preamble_fixed_and_variable_sections(void)
{
    const uint32_t fixed = 0xF8241A54U;
    const uint64_t var = oregon3_test_var(fixed, (0x4320UL << 12) | (0x56UL << 4));
    append_oregon3_frame(fixed, var);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_oregon3(OREGON3, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT16(32, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(fixed, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT64(var, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT32(0xF824U, subghz_decenc_ctl.n32_serialnumber);
    SubGhzWeatherFields fields;
    TEST_ASSERT_TRUE(subghz_weather_parse_ex(OREGON3, fixed, var, 32, &fields));
    TEST_ASSERT_EQUAL_INT16(234, fields.temp_d10);
    TEST_ASSERT_EQUAL_UINT8(65, fields.humidity);
}

void test_oregon3_rejects_bad_variable_checksum(void)
{
    const uint32_t fixed = 0xF8241A54U;
    const uint64_t var = oregon3_test_var(fixed, (0x4320UL << 12) | (0x56UL << 4)) ^ 1U;
    append_oregon3_frame(fixed, var);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_oregon3(OREGON3, subghz_decenc_ctl.npulsecount));
}

void test_jarolift_primary_group_and_reversed_serial(void)
{
    const uint64_t decoded = 0x821EB600EAC2EAD4ULL;
    const uint64_t data = subghz_protocol_blocks_reverse_key(decoded, 64);
    const uint8_t group = (uint8_t)subghz_protocol_blocks_reverse_key(1, 8);
    uint16_t idx = 0;
    append_pair(&idx, 1500, 400);
    for (uint8_t i = 0; i < 8; i++)
        append_pair(&idx, 400, i == 7 ? 3800 : 400);
    append_pwm_short_high_one(&idx, data, 64, 400, 800);
    for (int8_t bit = 7; bit >= 0; bit--)
    {
        bool one = (group & (1U << bit)) != 0;
        append_pair(&idx, one ? 400 : 800, bit == 0 ? 3000 : (one ? 800 : 400));
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_jarolift(JAROLIFT, idx));
    TEST_ASSERT_EQUAL_UINT16(72, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT64(group, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT32((decoded >> 32) & 0x0FFFFFFFU, subghz_decenc_ctl.n32_serialnumber);
}

static void append_manchester_encoder_bit(uint16_t *idx, ManchesterEncoderState *state,
                                          bool data, uint16_t te_short, bool even_high)
{
    ManchesterEncoderResult result;
    while (!manchester_encoder_advance(state, data, &result))
    {
        uint16_t duration = (result == ManchesterEncoderResultLongLow ||
                             result == ManchesterEncoderResultLongHigh) ? te_short * 2u : te_short;
        bool high = result == ManchesterEncoderResultLongHigh ||
                    result == ManchesterEncoderResultShortHigh;
        if (*idx > 0 && ((((*idx - 1u) & 1u) == 0) == even_high) == high)
            subghz_decenc_ctl.pulse_times[*idx - 1u] += duration;
        else
            subghz_decenc_ctl.pulse_times[(*idx)++] = duration;
    }
    uint16_t duration = (result == ManchesterEncoderResultLongLow ||
                         result == ManchesterEncoderResultLongHigh) ? te_short * 2u : te_short;
    bool high = result == ManchesterEncoderResultLongHigh ||
                result == ManchesterEncoderResultShortHigh;
    if (*idx > 0 && ((((*idx - 1u) & 1u) == 0) == even_high) == high)
        subghz_decenc_ctl.pulse_times[*idx - 1u] += duration;
    else
        subghz_decenc_ctl.pulse_times[(*idx)++] = duration;
}

static void append_manchester_encoder_finish(uint16_t *idx, ManchesterEncoderState *state,
                                             uint16_t te_short, bool even_high)
{
    ManchesterEncoderResult result = manchester_encoder_finish(state);
    uint16_t duration = (result == ManchesterEncoderResultLongLow ||
                         result == ManchesterEncoderResultLongHigh) ? te_short * 2u : te_short;
    bool high = result == ManchesterEncoderResultLongHigh ||
                result == ManchesterEncoderResultShortHigh;
    if (*idx > 0 && ((((*idx - 1u) & 1u) == 0) == even_high) == high)
        subghz_decenc_ctl.pulse_times[*idx - 1u] += duration;
    else
        subghz_decenc_ctl.pulse_times[(*idx)++] = duration;
}

static uint8_t decode_secplus_v2_packet(uint64_t data)
{
    uint16_t idx = 0;
    subghz_decenc_ctl.pulse_times[idx++] = 65000;
    ManchesterEncoderState state;
    manchester_encoder_reset(&state);
    for (int8_t bit = 61; bit >= 0; bit--)
        append_manchester_encoder_bit(&idx, &state, (data >> bit) & 1U, 250, false);
    append_manchester_encoder_finish(&idx, &state, 250, false);
    if ((idx & 1u) == 0)
        subghz_decenc_ctl.pulse_times[idx++] = 250;
    subghz_decenc_ctl.pulse_times[idx++] = 2000;
    return subghz_decode_security_plus_20(SECURITY_PLUS_20, idx);
}

void test_secplus_v2_two_full_packet_waveforms(void)
{
    uint8_t half[10] = {0};
    uint32_t fixed = 0;
    const uint64_t packet1 = 0x3C0000000000ULL | (2ULL << 34) | (9ULL << 30);
    TEST_ASSERT_EQUAL_UINT8(0, m1_secplus_v2_decode_half(packet1, half, &fixed));
    TEST_ASSERT_EQUAL_UINT32(0, fixed);
    TEST_ASSERT_EQUAL_UINT8(1, decode_secplus_v2_packet(packet1));
    TEST_ASSERT_EQUAL_UINT8(0, decode_secplus_v2_packet(packet1 | 0x010000000000ULL));
    TEST_ASSERT_EQUAL_UINT16(62, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decenc_ctl.n8_buttonid);
}

static void append_oregon2_bit(uint16_t *idx, ManchesterState *state, bool data)
{
    append_manchester(idx, state, data ? 0 : 1, 1, 500, 1000);
    append_manchester(idx, state, data ? 1 : 0, 1, 500, 1000);
}

static void append_oregon2_frame(uint32_t fixed, uint32_t var)
{
    uint32_t raw_fixed = reverse_nibbles_test(fixed);
    uint16_t idx = 0;
    ManchesterState state = ManchesterStateMid1;
    for (int8_t bit = 19; bit >= 0; bit--)
        append_oregon2_bit(&idx, &state, (0x0FFFF5U >> bit) & 1U);
    for (int8_t bit = 31; bit >= 0; bit--)
        append_oregon2_bit(&idx, &state, (raw_fixed >> bit) & 1U);
    const uint32_t raw_var = reverse_nibbles_test(var);
    const uint8_t var_total_bits = (fixed >> 16) == 0x1D20U ? 32U : 24U;
    for (int8_t bit = (int8_t)var_total_bits - 1; bit >= 0; bit--)
        append_oregon2_bit(&idx, &state, (raw_var >> bit) & 1U);
    memmove(subghz_decenc_ctl.pulse_times, subghz_decenc_ctl.pulse_times + 1,
            (--idx) * sizeof(uint16_t));
    subghz_decenc_ctl.npulsecount = idx;
}

void test_oregon_v2_inverted_differential_manchester(void)
{
    const uint32_t fixed = 0x1D202A54U;
    const uint32_t var = oregon2_test_var(fixed, (0x4320UL << 8) | 0x56U);
    append_oregon2_frame(fixed, var);
    uint16_t idx = subghz_decenc_ctl.npulsecount;
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_oregon_v2(OREGON_V2, idx));
    TEST_ASSERT_EQUAL_UINT16(32, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(fixed, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32(0x1D20U, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT32(var, subghz_decenc_ctl.n32_key2);
    SubGhzWeatherFields fields;
    TEST_ASSERT_TRUE(subghz_weather_parse_ex(OREGON_V2, fixed, var, 32, &fields));
    TEST_ASSERT_EQUAL_INT16(234, fields.temp_d10);
    TEST_ASSERT_EQUAL_UINT8(65, fields.humidity);
}

void test_oregon_v2_temperature_only_variable_section(void)
{
    const uint32_t fixed = 0xEC402A54U;
    const uint32_t var = oregon2_test_var(fixed, 0x4320U);
    append_oregon2_frame(fixed, var);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_oregon_v2(OREGON_V2, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT32(var, subghz_decenc_ctl.n32_key2);
    SubGhzWeatherFields fields;
    TEST_ASSERT_TRUE(subghz_weather_parse_ex(OREGON_V2, fixed, var, 32, &fields));
    TEST_ASSERT_EQUAL_INT16(234, fields.temp_d10);
    TEST_ASSERT_EQUAL_UINT8(WX_NO_HUMIDITY, fields.humidity);
}

void test_oregon_v2_rejects_bad_variable_checksum(void)
{
    const uint32_t fixed = 0x1D202A54U;
    const uint32_t var = oregon2_test_var(fixed, (0x4320UL << 8) | 0x56U) ^ 1U;
    append_oregon2_frame(fixed, var);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_oregon_v2(OREGON_V2, subghz_decenc_ctl.npulsecount));
}

void test_legacy_acurite_uses_592txr_contract(void)
{
    uint64_t data = acurite_592_test_data();
    append_acurite_592_data(data, true);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_acurite(ACURITE, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((data >> 40) & 0x3FFFU, subghz_decenc_ctl.n32_serialnumber);
}

void test_lacrosse_tx_sync_gap_bits_and_nibble_checksum(void)
{
    uint64_t data = (1ULL << 43) | (0xAULL << 36) | (2ULL << 28) | (6ULL << 24) |
                    (5ULL << 20) | (2ULL << 16) | (3ULL << 12) | (2ULL << 8) | (3ULL << 4);
    uint8_t crc = 0;
    for (int8_t shift = 36; shift >= 4; shift -= 4)
        crc += (uint8_t)(data >> shift) & 0x0FU;
    data |= crc & 0x0FU;
    uint16_t idx = 0;
    append_pair(&idx, 1000, 1300);
    append_pair(&idx, 1000, 550);
    subghz_decenc_ctl.pulse_times[idx++] = 1000;
    for (int8_t bit = 43; bit >= 0; bit--)
        append_pair(&idx, (data & (1ULL << bit)) ? 550 : 1300, 1000);
    append_pair(&idx, 1300, 4000);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_lacrosse_tx(LACROSSE_TX, idx));
    TEST_ASSERT_EQUAL_UINT16(44, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((((data >> 28) & 0x0FU) << 3) | (((data >> 24) & 0x0FU) >> 1),
                             subghz_decenc_ctl.n32_serialnumber);
}

void test_faac_slh_pwm_header_and_fields(void)
{
    const uint64_t data = 0x123456789ABCDEF0ULL;
    uint16_t idx = 0;
    append_pair(&idx, 1190, 1190);
    append_pwm(&idx, data, 64, 255, 595);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_faac_slh(FAAC_SLH, idx));
    TEST_ASSERT_EQUAL_UINT16(64, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((data >> 36) & 0x0FFFFFFFU, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8((data >> 32) & 0x0FU, subghz_decenc_ctl.n8_buttonid);
}

static uint8_t somfy_crc_test(uint64_t data)
{
    uint8_t crc = 0;
    data &= 0xFFF0FFFFFFFFFFULL;
    for (uint8_t i = 0; i < 56; i += 8)
        crc ^= (uint8_t)(data >> i) ^ (uint8_t)(data >> (i + 4));
    return crc & 0x0FU;
}

static void append_somfy_frame(uint64_t data)
{
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 2; i++)
        append_pair(&idx, 2560, 2560);
    append_pair(&idx, 4550, 640);
    ManchesterEncoderState state;
    manchester_encoder_reset(&state);
    for (int8_t bit = 55; bit >= 0; bit--)
        append_manchester_encoder_bit(&idx, &state, (data >> bit) & 1U, 640, true);
    subghz_decenc_ctl.npulsecount = idx;
}

void test_somfy_telis_sync_crc_and_deobfuscation(void)
{
    const uint64_t data = 0xA7232323312222ULL;
    append_somfy_frame(data);
    uint64_t plain = data ^ (data >> 8);
    TEST_ASSERT_EQUAL_UINT8((plain >> 40) & 0x0FU, somfy_crc_test(plain));
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_somfy_telis(SOMFY_TELIS, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT8((plain >> 44) & 0x0FU, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT32((plain >> 24) & 0xFFFFU, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT32(plain & 0xFFFFFFU, subghz_decenc_ctl.n32_serialnumber);
}

void test_somfy_telis_rejects_bad_crc(void)
{
    append_somfy_frame(0xA7232323312223ULL);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_somfy_telis(SOMFY_TELIS, subghz_decenc_ctl.npulsecount));
}

void test_beninca_arc_128bit_dual_word_waveform(void)
{
    const uint64_t high = 0x0123456789ABCDEFULL;
    const uint64_t low = 0xFEDCBA9876543210ULL;
    uint16_t idx = 0;
    subghz_decenc_ctl.pulse_times[idx++] = 9000;
    append_pwm_short_high_one(&idx, high, 64, 300, 600);
    append_pwm_short_high_one(&idx, low, 64, 300, 600);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_beninca_arc(BENINCA_ARC, idx));
    TEST_ASSERT_EQUAL_UINT16(128, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(high, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT64(low, subghz_decenc_ctl.n32_key2);
}

static void append_bisecur_frame(uint8_t data[22])
{
    uint16_t idx = 0;
    append_pair(&idx, 312, 208);
    for (uint8_t i = 1; i < 20; i++)
        append_pair(&idx, 208, 208);
    subghz_decenc_ctl.pulse_times[idx++] = 208;
    subghz_decenc_ctl.pulse_times[idx++] = 1664;
    for (uint8_t i = 0; i < 2; i++)
        append_pair(&idx, 416, 416);
    ManchesterEncoderState state;
    manchester_encoder_reset(&state);
    for (uint8_t byte = 0; byte < 22; byte++)
        for (int8_t bit = 7; bit >= 0; bit--)
            append_manchester_encoder_bit(&idx, &state, !(data[byte] & (1U << bit)), 208, false);
    append_manchester_encoder_finish(&idx, &state, 208, false);
    subghz_decenc_ctl.npulsecount = idx;
}

void test_hormann_bisecur_176bit_crc_and_fields(void)
{
    uint8_t data[22];
    for (uint8_t i = 0; i < 21; i++)
        data[i] = (uint8_t)(0x10U + i * 7U);
    data[0] = 0x70;
    data[21] = subghz_protocol_blocks_crc8le(data, 21, 0x07, 0xFF);
    append_bisecur_frame(data);
    TEST_ASSERT_EQUAL_UINT16(1664, subghz_decenc_ctl.pulse_times[41]);
    TEST_ASSERT_EQUAL_UINT16(416, subghz_decenc_ctl.pulse_times[42]);
    TEST_ASSERT_EQUAL_UINT16(416, subghz_decenc_ctl.pulse_times[45]);
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_hormann_bisecur(HORMANN_BISECUR, subghz_decenc_ctl.npulsecount));
    TEST_ASSERT_EQUAL_UINT16(176, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT8(0x70, subghz_decenc_ctl.n8_buttonid);
    uint32_t serial = 0;
    uint64_t key = 0, key2 = 0;
    for (uint8_t i = 1; i < 5; i++) serial = (serial << 8) | data[i];
    for (uint8_t i = 5; i < 13; i++) key = (key << 8) | data[i];
    for (uint8_t i = 13; i < 21; i++) key2 = (key2 << 8) | data[i];
    TEST_ASSERT_EQUAL_UINT32(serial, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT64(key, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT64(key2, subghz_decenc_ctl.n32_key2);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_linear_guard_and_data);
    RUN_TEST(test_keeloq_64bit_reversed_fields);
    RUN_TEST(test_hormann_pattern_and_button);
    RUN_TEST(test_hormann_rejects_missing_pattern);
    RUN_TEST(test_marantec_manchester_49bit_frame);
    RUN_TEST(test_starline_equal_width_symbols_and_fields);
    RUN_TEST(test_smc5326_full_frame);
    RUN_TEST(test_power_smart_inverted_manchester_and_integrity);
    RUN_TEST(test_power_smart_rejects_bad_integrity);
    RUN_TEST(test_ido_short_short_one_and_reversed_fields);
    RUN_TEST(test_secplus_v1_two_packet_waveform);
    RUN_TEST(test_infactory_ppm_crc_and_fields);
    RUN_TEST(test_infactory_rejects_bad_crc);
    RUN_TEST(test_bin_raw_detects_pwm_ratio_and_te);
    RUN_TEST(test_dickert_mahs_guard_start_and_inverse_pairs);
    RUN_TEST(test_hollarm_gap_offset_checksum_and_fields);
    RUN_TEST(test_hollarm_rejects_bad_checksum);
    RUN_TEST(test_holtek_guard_header_and_fields);
    RUN_TEST(test_intertechno_v3_full_32bit_frame);
    RUN_TEST(test_intertechno_v3_dimming_frame);
    RUN_TEST(test_kia_seed_preamble_start_and_61bit_payload);
    RUN_TEST(test_legrand_sync_and_inverse_pairs);
    RUN_TEST(test_linear_delta3_guard_and_terminal_bit);
    RUN_TEST(test_marantec24_full_frame_and_fields);
    RUN_TEST(test_nero_sketch_full_preamble_and_stop);
    RUN_TEST(test_phoenix_v2_guard_reversed_fields_and_counter);
    RUN_TEST(test_elplast_guard_and_terminal_bit);
    RUN_TEST(test_honeywell_wdb_header_parity_and_footer);
    RUN_TEST(test_honeywell_wdb_rejects_bad_parity);
    RUN_TEST(test_keyfinder_payload_end_sequence_and_fields);
    RUN_TEST(test_keyfinder_rejects_missing_end_sequence);
    RUN_TEST(test_x10_full_frame_complements_and_fields);
    RUN_TEST(test_x10_rejects_missing_preamble);
    RUN_TEST(test_pocsag_nrz_sync_address_and_idle);
    RUN_TEST(test_acurite_592txr_preamble_checksum_and_parity);
    RUN_TEST(test_acurite_592txr_rejects_missing_preamble);
    RUN_TEST(test_acurite_986_sync_gap_bits_and_lsb_crc);
    RUN_TEST(test_acurite_5n1_full_sum_parity_and_type);
    RUN_TEST(test_acurite_5n1_rejects_valid_checksum_wrong_type);
    RUN_TEST(test_tx_8300_implicit_bit_dual_package_and_checksum);
    RUN_TEST(test_oregon_v1_sync_manchester_reversal_and_checksum);
    RUN_TEST(test_oregon3_preamble_fixed_and_variable_sections);
    RUN_TEST(test_oregon3_rejects_bad_variable_checksum);
    RUN_TEST(test_jarolift_primary_group_and_reversed_serial);
    RUN_TEST(test_secplus_v2_two_full_packet_waveforms);
    RUN_TEST(test_oregon_v2_inverted_differential_manchester);
    RUN_TEST(test_oregon_v2_temperature_only_variable_section);
    RUN_TEST(test_oregon_v2_rejects_bad_variable_checksum);
    RUN_TEST(test_legacy_acurite_uses_592txr_contract);
    RUN_TEST(test_lacrosse_tx_sync_gap_bits_and_nibble_checksum);
    RUN_TEST(test_faac_slh_pwm_header_and_fields);
    RUN_TEST(test_somfy_telis_sync_crc_and_deobfuscation);
    RUN_TEST(test_somfy_telis_rejects_bad_crc);
    RUN_TEST(test_beninca_arc_128bit_dual_word_waveform);
    RUN_TEST(test_hormann_bisecur_176bit_crc_and_fields);
    return UNITY_END();
}
