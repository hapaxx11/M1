/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

uint8_t subghz_decode_revers_rb2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_somfy_keytis(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_came_atomo(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_came_twee(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honeywell(uint16_t p, uint16_t pulsecount);

const SubGhzProtocolDef subghz_protocol_registry[] = {
    [REVERS_RB2] = {
        .name = "Revers_RB2",
        .type = SubGhzProtocolTypeDynamic,
        .timing = {
            .te_short = 250,
            .te_long = 500,
            .te_delta = 160,
            .min_count_bit_for_found = 64,
        },
    },
    [SOMFY_KEYTIS] = {
        .name = "Somfy Keytis",
        .type = SubGhzProtocolTypeDynamic,
        .timing = {
            .te_short = 640,
            .te_long = 1280,
            .te_delta = 250,
            .min_count_bit_for_found = 80,
        },
    },
    [CAME_ATOMO] = {
        .name = "CAME Atomo",
        .type = SubGhzProtocolTypeDynamic,
        .timing = {
            .te_short = 600,
            .te_long = 1200,
            .te_delta = 250,
            .min_count_bit_for_found = 62,
        },
    },
    [CAME_TWEE] = {
        .name = "CAME TWEE",
        .type = SubGhzProtocolTypeDynamic,
        .timing = {
            .te_short = 500,
            .te_long = 1000,
            .te_delta = 250,
            .min_count_bit_for_found = 54,
        },
    },
    [HONEYWELL] = {
        .name = "Honeywell Sec",
        .type = SubGhzProtocolTypeStatic,
        .timing = {
            .te_short = 143,
            .te_long = 280,
            .te_delta = 51,
            .min_count_bit_for_found = 64,
        },
    },
};

void setUp(void)
{
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
}

void tearDown(void) {}

static void append_manchester_bit(uint16_t *idx, ManchesterState *state,
                                  bool data, uint16_t te_short, uint16_t te_long)
{
    ManchesterState target = data ? ManchesterStateMid1 : ManchesterStateMid0;
    if (*state == ManchesterStateMid1)
    {
        if (target == ManchesterStateMid1)
        {
            subghz_decenc_ctl.pulse_times[(*idx)++] = te_short;
            subghz_decenc_ctl.pulse_times[(*idx)++] = te_short;
        }
        else
        {
            subghz_decenc_ctl.pulse_times[(*idx)++] = te_long;
        }
    }
    else
    {
        if (target == ManchesterStateMid1)
        {
            subghz_decenc_ctl.pulse_times[(*idx)++] = te_long;
        }
        else
        {
            subghz_decenc_ctl.pulse_times[(*idx)++] = te_short;
            subghz_decenc_ctl.pulse_times[(*idx)++] = te_short;
        }
    }
    *state = target;
}

static void append_manchester_data(uint16_t *idx, ManchesterState *state,
                                   uint64_t data, uint8_t bits,
                                   uint16_t te_short, uint16_t te_long)
{
    for (int8_t bit = (int8_t)bits - 1; bit >= 0; bit--)
        append_manchester_bit(idx, state, (data & (1ULL << bit)) != 0,
                              te_short, te_long);
}

static uint16_t build_revers_pulses(uint64_t data, bool preamble)
{
    uint16_t idx = 0;
    ManchesterState state = ManchesterStateMid1;

    if (preamble)
    {
        subghz_decenc_ctl.pulse_times[idx++] = 250;
        subghz_decenc_ctl.pulse_times[idx++] = 600;
        for (uint8_t i = 0; i < 5; i++)
            subghz_decenc_ctl.pulse_times[idx++] = 250;
    }
    append_manchester_data(&idx, &state, data, 64, 250, 500);
    return idx;
}

void test_revers_rb2_full_frame(void)
{
    const uint64_t data = 0xFF123456789A0200ULL;
    uint16_t pc = build_revers_pulses(data, false);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_revers_rb2(REVERS_RB2, pc));
    TEST_ASSERT_EQUAL_UINT16(64, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)((data & 0xFFFFFFFFFFFFULL) >> 10),
                             subghz_decenc_ctl.n32_serialnumber);
}

void test_revers_rb2_rejects_bad_header(void)
{
    uint16_t pc = build_revers_pulses(0xFE123456789A0200ULL, false);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_revers_rb2(REVERS_RB2, pc));
}

void test_revers_rb2_rejects_bad_stop_code(void)
{
    uint16_t pc = build_revers_pulses(0xFF123456789A0201ULL, false);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_revers_rb2(REVERS_RB2, pc));
}

static uint64_t somfy_keytis_data(void)
{
    uint8_t frame[7] = {0xA4, 0xF0, 0x12, 0x34, 0x56, 0x78, 0x9A};
    uint8_t checksum = 0;
    uint64_t data = 0;

    for (uint8_t i = 0; i < 7; i++)
        checksum ^= frame[i] ^ (frame[i] >> 4);
    frame[1] |= checksum & 0x0F;
    for (uint8_t i = 1; i < 7; i++)
        frame[i] ^= frame[i - 1];
    for (uint8_t i = 0; i < 7; i++)
        data = (data << 8) | frame[i];
    return data;
}

static uint16_t build_somfy_pulses(uint64_t data, uint32_t seed)
{
    uint16_t idx = 0;
    ManchesterState state = ManchesterStateMid0;

    for (uint8_t i = 0; i < 2; i++)
    {
        subghz_decenc_ctl.pulse_times[idx++] = 2560;
        subghz_decenc_ctl.pulse_times[idx++] = 2560;
    }
    subghz_decenc_ctl.pulse_times[idx++] = 4480;
    append_manchester_data(&idx, &state, data, 56, 640, 1280);
    append_manchester_data(&idx, &state, seed, 24, 640, 1280);
    if ((idx & 1u) == 0)
        subghz_decenc_ctl.pulse_times[idx++] = 640;
    subghz_decenc_ctl.pulse_times[idx++] = 3200;
    return idx;
}

void test_somfy_keytis_split_payload_and_fields(void)
{
    const uint64_t data = somfy_keytis_data();
    const uint32_t seed = 0xC40019;
    uint16_t pc = build_somfy_pulses(data, seed);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_somfy_keytis(SOMFY_KEYTIS, pc));
    TEST_ASSERT_EQUAL_UINT16(80, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT64(seed, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT32(0x56789A, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT32(0x1234, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(4, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT8(3, subghz_capture_key2_len(
        SOMFY_KEYTIS, subghz_decenc_ctl.n32_serialnumber));
}

void test_somfy_keytis_rejects_bad_crc(void)
{
    uint16_t pc = build_somfy_pulses(somfy_keytis_data() ^ 1u, 0xC40019);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_somfy_keytis(SOMFY_KEYTIS, pc));
}

void test_somfy_keytis_requires_sync(void)
{
    ManchesterState state = ManchesterStateMid1;
    uint16_t idx = 0;
    append_manchester_data(&idx, &state, somfy_keytis_data(), 56, 640, 1280);
    append_manchester_data(&idx, &state, 0xC40019, 24, 640, 1280);

    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_somfy_keytis(SOMFY_KEYTIS, idx));
}

void test_came_atomo_manchester_frame(void)
{
    const uint64_t data = (1ULL << 60) |
        (0x123456789ABCDEFULL & 0x0FFFFFFFFFFFFFFFULL);
    const uint64_t raw = ~data & 0x0FFFFFFFFFFFFFFFULL;
    ManchesterState state = ManchesterStateMid1;
    uint16_t idx = 0;
    subghz_decenc_ctl.pulse_times[idx++] = 1200;
    subghz_decenc_ctl.pulse_times[idx++] = 12000;
    subghz_decenc_ctl.pulse_times[idx++] = 1200;
    subghz_decenc_ctl.pulse_times[idx++] = 600;
    append_manchester_data(&idx, &state, raw, 60, 600, 1200);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_came_atomo(CAME_ATOMO, idx));
    TEST_ASSERT_EQUAL_UINT16(62, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

void test_came_twee_manchester_frame(void)
{
    const uint64_t data = 0x003FFF7201234567ULL & 0x003FFFFFFFFFFFFFULL;
    const uint64_t raw = ~data & 0x003FFFFFFFFFFFFFULL;
    ManchesterState state = ManchesterStateMid1;
    uint16_t idx = 0;
    subghz_decenc_ctl.pulse_times[idx++] = 500;
    subghz_decenc_ctl.pulse_times[idx++] = 51000;
    append_manchester_data(&idx, &state, raw, 54, 500, 1000);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_came_twee(CAME_TWEE, idx));
    TEST_ASSERT_EQUAL_UINT16(54, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
}

static uint16_t honeywell_crc16(const uint8_t *msg, uint8_t len, uint16_t polynomial)
{
    uint16_t remainder = 0;
    for (uint8_t byte = 0; byte < len; byte++)
    {
        remainder ^= (uint16_t)msg[byte] << 8;
        for (uint8_t bit = 0; bit < 8; bit++)
            remainder = (remainder & 0x8000u) ?
                (uint16_t)((remainder << 1) ^ polynomial) : (uint16_t)(remainder << 1);
    }
    return remainder;
}

static uint64_t honeywell_data(uint16_t preamble, bool valid_crc)
{
    uint8_t body[4] = {0x2A, 0xBC, 0x80, 0x12};
    uint16_t crc = honeywell_crc16(body, 4, 0x8050);
    if (!valid_crc)
        crc ^= 1;
    return ((uint64_t)preamble << 48) | ((uint64_t)body[0] << 40) |
           ((uint64_t)body[1] << 32) | ((uint64_t)body[2] << 24) |
           ((uint64_t)body[3] << 16) | crc;
}

static uint16_t build_honeywell_pulses(uint64_t data)
{
    ManchesterState state = ManchesterStateMid1;
    uint16_t idx = 0;
    append_manchester_data(&idx, &state, data, 64, 143, 280);
    return idx;
}

void test_honeywell_manchester_crc(void)
{
    const uint64_t data = honeywell_data(0xFFFE, true);
    uint16_t pc = build_honeywell_pulses(data);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_honeywell(HONEYWELL, pc));
    TEST_ASSERT_EQUAL_UINT16(64, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT64(data, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)((data >> 24) & 0xFFFFFU),
                             subghz_decenc_ctl.n32_serialnumber);
}

void test_honeywell_normalizes_short_preamble(void)
{
    uint64_t data = honeywell_data(0x3FFE, true);
    uint16_t pc = build_honeywell_pulses(data);

    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_honeywell(HONEYWELL, pc));
    TEST_ASSERT_EQUAL_UINT64((0xFFFEULL << 48) | (data & 0xFFFFFFFFFFFFULL),
                             subghz_decenc_ctl.n64_decodedvalue);
}

void test_honeywell_rejects_bad_crc(void)
{
    uint16_t pc = build_honeywell_pulses(honeywell_data(0xFFFE, false));
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_honeywell(HONEYWELL, pc));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_revers_rb2_full_frame);
    RUN_TEST(test_revers_rb2_rejects_bad_header);
    RUN_TEST(test_revers_rb2_rejects_bad_stop_code);
    RUN_TEST(test_somfy_keytis_split_payload_and_fields);
    RUN_TEST(test_somfy_keytis_rejects_bad_crc);
    RUN_TEST(test_somfy_keytis_requires_sync);
    RUN_TEST(test_came_atomo_manchester_frame);
    RUN_TEST(test_came_twee_manchester_frame);
    RUN_TEST(test_honeywell_manchester_crc);
    RUN_TEST(test_honeywell_normalizes_short_preamble);
    RUN_TEST(test_honeywell_rejects_bad_crc);
    return UNITY_END();
}
