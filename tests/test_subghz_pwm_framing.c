/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"
#include "subghz_weather_parse.h"
#include "subghz_alutech_at_4n.h"

uint8_t subghz_decode_doitrand(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_dooya(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_megacode(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bresser_3ch(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bresser_5in1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bresser_6in1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_alutech(uint16_t p, uint16_t pulsecount);
extern SubGHz_Weather_Data_t weather_data;

const SubGhzProtocolDef subghz_protocol_registry[] = {
    [DOITRAND] = {
        .name = "Doitrand", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 400, .te_long = 1100, .te_delta = 150,
                   .min_count_bit_for_found = 37},
    },
    [DOOYA] = {
        .name = "Dooya", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 366, .te_long = 733, .te_delta = 120,
                   .min_count_bit_for_found = 40},
    },
    [MEGACODE] = {
        .name = "MegaCode", .type = SubGhzProtocolTypeStatic,
        .timing = {.te_short = 1000, .te_long = 1000, .te_delta = 200,
                   .min_count_bit_for_found = 24},
    },
    [BRESSER_3CH] = {
        .name = "Bresser-3CH", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 250, .te_long = 500, .te_delta = 150,
                   .min_count_bit_for_found = 40},
    },
    [BRESSER_5IN1] = {
        .name = "Bresser 5in1", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 124, .te_long = 124, .te_delta = 60,
                   .min_count_bit_for_found = 208},
    },
    [BRESSER_6IN1] = {
        .name = "Bresser 6in1", .type = SubGhzProtocolTypeWeather,
        .timing = {.te_short = 124, .te_long = 124, .te_delta = 60,
                   .min_count_bit_for_found = 144},
    },
    [ALUTECH_AT4N] = {
        .name = "Alutech AT-4N", .type = SubGhzProtocolTypeDynamic,
        .timing = {.te_short = 400, .te_long = 800, .te_delta = 140,
                   .min_count_bit_for_found = 72},
    },
};

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    memset(&weather_data, 0, sizeof(weather_data));
}
void tearDown(void) {}

static void append_pair(uint16_t *idx, uint16_t first, uint16_t second)
{
    subghz_decenc_ctl.pulse_times[(*idx)++] = first;
    subghz_decenc_ctl.pulse_times[(*idx)++] = second;
}

void test_doitrand_low_first_frame(void)
{
    const uint64_t data = 0x123456789ALL & 0x1FFFFFFFFFULL;
    uint16_t idx = 0;
    append_pair(&idx, 700, 24800);
    subghz_decenc_ctl.pulse_times[idx++] = 700;
    for (int8_t bit = 36; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(&idx, one ? 1100 : 400, one ? 400 : 1100);
    }
    subghz_decenc_ctl.pulse_times[idx++] = 24800;

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_doitrand(DOITRAND, idx));
    TEST_ASSERT_EQUAL_UINT16(37, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)((data >> 18) & 3u),
                            subghz_decenc_ctl.n8_buttonid);
}

void test_dooya_start_and_terminal_frame(void)
{
    const uint64_t data = 0xE1DC030533ULL;
    uint16_t idx = 0;
    append_pair(&idx, 366, 8796);
    append_pair(&idx, 4758, 1466);
    for (int8_t bit = 39; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(&idx, one ? 733 : 366, one ? 366 : 733);
    }
    subghz_decenc_ctl.pulse_times[idx++] = 2932;

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_dooya(DOOYA, idx));
    TEST_ASSERT_EQUAL_UINT16(40, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)(data >> 16),
                             subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)data, subghz_decenc_ctl.n8_buttonid);
}

void test_megacode_stateful_spacing(void)
{
    const uint32_t data = 0xB43A43u;
    uint16_t encoded[48];
    uint16_t idx = 0;
    int8_t out = 47;
    bool last = (data & 1u) != 0;

    encoded[out--] = 1000;
    for (uint8_t bit = 1; bit < 24; bit++)
    {
        bool one = (data & (1UL << bit)) != 0;
        encoded[out--] = one ? (last ? 5000 : 2000) : (last ? 8000 : 5000);
        last = one;
        encoded[out--] = 1000;
    }
    encoded[out] = (data & 1u) ? 11000 : 14000;

    subghz_decenc_ctl.pulse_times[idx++] = 1000;
    for (uint8_t i = 0; i < 48; i++)
        subghz_decenc_ctl.pulse_times[idx++] = encoded[i];
    subghz_decenc_ctl.pulse_times[idx++] = 10000;

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_megacode(MEGACODE, idx));
    TEST_ASSERT_EQUAL_UINT16(24, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((data >> 3) & 0xFFFFu,
                             subghz_decenc_ctl.n32_serialnumber);
}

static uint64_t bresser_v1_data(void)
{
    uint8_t msg[5] = {0xA5, 0x40, 0x12, 0x34, 0};
    uint64_t data = 0;
    msg[4] = (uint8_t)(msg[0] + msg[1] + msg[2] + msg[3]);
    for (uint8_t i = 0; i < 5; i++)
        data = (data << 8) | msg[i];
    return data;
}

void test_bresser_3ch_v1_preamble_and_checksum(void)
{
    const uint64_t data = bresser_v1_data();
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 4; i++)
        append_pair(&idx, 750, 750);
    for (int8_t bit = 39; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(&idx, one ? 500 : 250, one ? 250 : 500);
    }

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_bresser_3ch(BRESSER_3CH, idx));
    TEST_ASSERT_EQUAL_UINT16(40, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_bresser_3ch_v1_rejects_bad_checksum(void)
{
    uint64_t data = bresser_v1_data() ^ 1u;
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 4; i++)
        append_pair(&idx, 750, 750);
    for (int8_t bit = 39; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(&idx, one ? 500 : 250, one ? 250 : 500);
    }
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_bresser_3ch(BRESSER_3CH, idx));
}

void test_bresser_3ch_v0_ppm_and_zero_tail(void)
{
    const uint64_t data = 0x94212FF2AULL;
    uint16_t idx = 0;
    append_pair(&idx, 475, 3900);
    for (int8_t bit = 35; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(&idx, 475, one ? 1900 : 950);
    }
    for (uint8_t i = 0; i < 16; i++)
        append_pair(&idx, 475, 950);
    append_pair(&idx, 475, 3900);
    SubGhzWeatherFields fields;
    TEST_ASSERT_TRUE(subghz_weather_parse(BRESSER_3CH, data, 36, &fields));

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_bresser_3ch(BRESSER_3CH, idx));
    TEST_ASSERT_EQUAL_UINT16(36, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

static void append_pcm_bit(uint16_t *idx, bool *level, uint16_t *run, bool bit)
{
    if (*run == 0)
    {
        *level = bit;
        *run = 124;
    }
    else if (*level == bit)
    {
        *run += 124;
    }
    else
    {
        subghz_decenc_ctl.pulse_times[(*idx)++] = *run;
        *level = bit;
        *run = 124;
    }
}

static void append_pcm_bytes(uint16_t *idx, bool *level, uint16_t *run,
                             const uint8_t *bytes, uint8_t count)
{
    for (uint8_t i = 0; i < count; i++)
    {
        for (int8_t bit = 7; bit >= 0; bit--)
            append_pcm_bit(idx, level, run, (bytes[i] & (1u << bit)) != 0);
    }
}

static uint16_t build_pcm_frame(const uint8_t *sync, uint8_t sync_len,
                                const uint8_t *payload, uint8_t payload_len)
{
    uint16_t idx = 0;
    bool level = false;
    uint16_t run = 0;
    append_pcm_bytes(&idx, &level, &run, sync, sync_len);
    append_pcm_bytes(&idx, &level, &run, payload, payload_len);
    if (run != 0)
        subghz_decenc_ctl.pulse_times[idx++] = run;
    return idx;
}

static void bresser_5in1_payload(uint8_t msg[26])
{
    for (uint8_t i = 0; i < 13; i++)
        msg[i] = (uint8_t)(0x10u + i * 9u);
    msg[1] = 0x98;
    msg[7] = 0xDC;
    msg[8] = 0xFF;
    msg[9] = 0xBA;
    msg[12] = 0xFF;
    for (uint8_t i = 0; i < 13; i++)
        msg[i + 13] = (uint8_t)~msg[i];
    msg[14] = 0x67;
}

static void bresser_6in1_payload(uint8_t msg[18])
{
    memset(msg, 0, 18);
    msg[2] = 0x00;
    msg[3] = 0x00;
    msg[4] = 0x67;
    msg[5] = 0x89;
    msg[6] = 0x12;
    msg[12] = 0x23;
    msg[13] = 0x42;
    msg[14] = 0x45;
    msg[16] = 0x00;
    int sum = add_bytes(&msg[2], 15);
    msg[17] = (uint8_t)(0xFF - (sum & 0xFF));
    uint16_t digest = lfsr_digest16(&msg[2], 15, 0x8810, 0x5412);
    msg[0] = (uint8_t)(digest >> 8);
    msg[1] = (uint8_t)digest;
}

void test_bresser_5in1_pcm_full_payload(void)
{
    static const uint8_t sync[] = {0xAA, 0xAA, 0xAA, 0x2D, 0xD4};
    uint8_t msg[26];
    bresser_5in1_payload(msg);
    uint16_t pc = build_pcm_frame(sync, sizeof(sync), msg, sizeof(msg));

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_bresser_5in1(BRESSER_5IN1, pc));
    TEST_ASSERT_EQUAL_UINT16(208, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(0x67, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT32(0x67, weather_data.id);
    TEST_ASSERT_EQUAL_INT16(23, weather_data.temp_raw);
    TEST_ASSERT_EQUAL_UINT8(45, weather_data.humidity);
    TEST_ASSERT_EQUAL_UINT8(1, weather_data.valid);
}

void test_bresser_5in1_rejects_complement_mismatch(void)
{
    static const uint8_t sync[] = {0xAA, 0xAA, 0xAA, 0x2D, 0xD4};
    uint8_t msg[26];
    bresser_5in1_payload(msg);
    msg[0] ^= 1u;
    uint16_t pc = build_pcm_frame(sync, sizeof(sync), msg, sizeof(msg));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_bresser_5in1(BRESSER_5IN1, pc));
}

void test_bresser_6in1_pcm_full_payload(void)
{
    static const uint8_t sync[] = {0xAA, 0xAA, 0x2D, 0xD4};
    uint8_t msg[18];
    bresser_6in1_payload(msg);
    uint16_t pc = build_pcm_frame(sync, sizeof(sync), msg, sizeof(msg));

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_bresser_6in1(BRESSER_6IN1, pc));
    TEST_ASSERT_EQUAL_UINT16(144, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT32(0x6789, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT32(0x6789, weather_data.id);
    TEST_ASSERT_EQUAL_UINT8(2, weather_data.channel);
    TEST_ASSERT_EQUAL_INT16(234, weather_data.temp_raw);
    TEST_ASSERT_EQUAL_UINT8(45, weather_data.humidity);
    TEST_ASSERT_EQUAL_UINT8(1, weather_data.valid);
}

void test_bresser_6in1_rejects_bad_checksum(void)
{
    static const uint8_t sync[] = {0xAA, 0xAA, 0x2D, 0xD4};
    uint8_t msg[18];
    bresser_6in1_payload(msg);
    msg[17] ^= 1u;
    uint16_t pc = build_pcm_frame(sync, sizeof(sync), msg, sizeof(msg));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_bresser_6in1(BRESSER_6IN1, pc));
}

static uint16_t build_alutech_frame(uint64_t data, uint8_t crc)
{
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 12; i++)
        append_pair(&idx, 400, 400);
    subghz_decenc_ctl.pulse_times[idx - 1] += 3600;
    for (int8_t bit = 63; bit >= 0; bit--)
    {
        bool one = (data & (1ULL << bit)) != 0;
        append_pair(&idx, one ? 400 : 800, one ? 800 : 400);
    }
    for (int8_t bit = 7; bit >= 0; bit--)
    {
        bool one = (crc & (1u << bit)) != 0;
        append_pair(&idx, one ? 400 : 800, one ? 800 : 400);
    }
    subghz_decenc_ctl.pulse_times[idx - 1] += 16000;
    return idx;
}

void test_alutech_split_crc_and_reversed_polarity(void)
{
    const uint64_t data = 0x123456789ABCDEF0ULL;
    uint64_t reversed = subghz_protocol_blocks_reverse_key(data, 64);
    uint8_t crc = reverse8(alutech_at_4n_crc(reversed));
    uint16_t pc = build_alutech_frame(data, crc);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_alutech(ALUTECH_AT4N, pc));
    TEST_ASSERT_EQUAL_UINT16(72, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT64(crc, subghz_decenc_ctl.n32_key2);
}

void test_alutech_rejects_bad_crc(void)
{
    const uint64_t data = 0x123456789ABCDEF0ULL;
    uint64_t reversed = subghz_protocol_blocks_reverse_key(data, 64);
    uint8_t crc = reverse8(alutech_at_4n_crc(reversed)) ^ 1u;
    uint16_t pc = build_alutech_frame(data, crc);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_alutech(ALUTECH_AT4N, pc));
}

void test_pcm_resync_clears_partial_payload(void)
{
    static const uint8_t sync[] = {0xAA, 0xAA, 0xAA, 0x2D, 0xD4};
    uint8_t expected[26];
    bresser_5in1_payload(expected);
    uint16_t idx = 0;
    bool level = false;
    uint16_t run = 0;

    append_pcm_bytes(&idx, &level, &run, sync, sizeof(sync));
    const uint8_t partial = 0xFF;
    append_pcm_bytes(&idx, &level, &run, &partial, 1);
    if (run != 0)
        subghz_decenc_ctl.pulse_times[idx++] = run;
    subghz_decenc_ctl.pulse_times[idx++] = 64;
    if (idx & 1u)
        subghz_decenc_ctl.pulse_times[idx++] = 64;

    level = false;
    run = 0;
    append_pcm_bytes(&idx, &level, &run, sync, sizeof(sync));
    append_pcm_bytes(&idx, &level, &run, expected, sizeof(expected));
    if (run != 0)
        subghz_decenc_ctl.pulse_times[idx++] = run;

    uint8_t actual[26];
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_generic_pcm(
        BRESSER_5IN1, idx, 0xAAAAAA2DD4ULL, 40, actual, 208));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, actual, sizeof(expected));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_doitrand_low_first_frame);
    RUN_TEST(test_dooya_start_and_terminal_frame);
    RUN_TEST(test_megacode_stateful_spacing);
    RUN_TEST(test_bresser_3ch_v1_preamble_and_checksum);
    RUN_TEST(test_bresser_3ch_v1_rejects_bad_checksum);
    RUN_TEST(test_bresser_3ch_v0_ppm_and_zero_tail);
    RUN_TEST(test_bresser_5in1_pcm_full_payload);
    RUN_TEST(test_bresser_5in1_rejects_complement_mismatch);
    RUN_TEST(test_bresser_6in1_pcm_full_payload);
    RUN_TEST(test_bresser_6in1_rejects_bad_checksum);
    RUN_TEST(test_alutech_split_crc_and_reversed_polarity);
    RUN_TEST(test_alutech_rejects_bad_crc);
    RUN_TEST(test_pcm_resync_clears_partial_payload);
    return UNITY_END();
}
