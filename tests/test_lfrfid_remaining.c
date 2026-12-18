/* See COPYING.txt for license details. */

#include <string.h>
#include <stdio.h>
#include "unity.h"
#include "lfrfid.h"
#include "lfrfid_bit_lib.h"
#include "lfrfid_protocol_test_utils.h"
#include "lfrfid_protocol_em4100.h"
#include "lfrfid_protocol_h10301.h"
#include "lfrfid_protocol_hid_generic.h"
#include "lfrfid_protocol_indala26.h"
#include "lfrfid_protocol_awid.h"
#include "lfrfid_protocol_pyramid.h"
#include "lfrfid_protocol_paradox.h"
#include "lfrfid_protocol_ioprox.h"
#include "lfrfid_protocol_hid_ex.h"
#include "lfrfid_protocol_fdx_a.h"
#include "lfrfid_protocol_fdx_b.h"
#include "lfrfid_protocol_viking.h"
#include "lfrfid_protocol_electra.h"
#include "lfrfid_protocol_gallagher.h"
#include "lfrfid_protocol_jablotron.h"
#include "lfrfid_protocol_pac_stanley.h"
#include "lfrfid_protocol_securakey.h"
#include "lfrfid_protocol_gproxii.h"
#include "lfrfid_protocol_noralsy.h"
#include "lfrfid_protocol_idteck.h"
#include "lfrfid_protocol_keri.h"
#include "lfrfid_protocol_nexwatch.h"
#include "lfrfid_protocol_indala224.h"
#include "lfrfid_protocol_insta_fob.h"
#include "lfrfid_file.h"
#include "t5577.h"

void em4100_build_frame8_from_uid(uint8_t frame8[8], const uint8_t *uid, uint8_t uid_len);
bool em4100_is_valid(const EM4100_Decoder_t *dec);
void uid_bytes_to_h10301_raw96_bytes(const uint8_t *uid, int uid_len,
                                     uint8_t preamble, uint16_t company,
                                     uint32_t format, uint8_t raw96[12]);

static lfrfid_evt_t s_events[6000];
static Encoded_Data_t s_wave[ENCODED_DATA_MAX];

void setUp(void)
{
    memset(&lfrfid_tag_info, 0, sizeof(lfrfid_tag_info));
    memset(s_events, 0, sizeof(s_events));
    memset(s_wave, 0, sizeof(s_wave));
    lfrfid_encoded_data.data = s_wave;
    lfrfid_encoded_data.length = 0;
    lfrfid_encoded_data.index = 0;
}

void tearDown(void) {}

static size_t fsk(const uint8_t *frame, size_t bits)
{
    return lfrfid_test_fsk_events(frame, bits, s_events, 3000);
}

#define manch(protocol, frame, bits, half_us) \
    lfrfid_test_execute_manch(&protocol, frame, bits, half_us, s_events, 3000)

static size_t psk(const uint8_t *frame, size_t bits)
{
    return lfrfid_test_psk_events(frame, bits, s_events, 3000);
}

static size_t biphase(const uint8_t *frame, size_t bits, bool ones_are_short)
{
    size_t count = 0;
    for(size_t bit = 0; bit < bits; bit++) {
        bool is_short = lfrfid_test_get_bit(frame, bit) == ones_are_short;
        size_t pulses = is_short ? 2 : 1;
        uint16_t duration = is_short ? 256 : 512;
        for(size_t pulse = 0; pulse < pulses; pulse++) {
            s_events[count].t_us = duration;
            s_events[count].edge = count & 1;
            count++;
        }
    }
    return count;
}

static size_t fsk_ioprox(const uint8_t *frame, size_t bits)
{
    size_t count = 0;
    for(size_t bit = 0; bit < bits; bit++) {
        bool value = lfrfid_test_get_bit(frame, bit);
        size_t periods = value ? 6 : 8;
        uint16_t half = value ? 40 : 32;
        for(size_t period = 0; period < periods; period++) {
            for(size_t edge = 0; edge < 2; edge++) {
                s_events[count].t_us = half;
                s_events[count].edge = count & 1;
                count++;
            }
        }
    }
    return count;
}

static void set_bytes(uint8_t *dst, size_t bit_pos, const uint8_t *src, size_t len)
{
    lfrfid_test_copy_bits(dst, bit_pos, src, 0, len * 8);
}

static void set_u32_bits(uint8_t *dst, size_t pos, uint32_t value, uint8_t len)
{
    for(uint8_t i = 0; i < len; i++)
        lfrfid_test_set_bit(dst, pos + i, (value >> (len - 1 - i)) & 1U);
}

static void build_ioprox(uint8_t frame[8])
{
    const uint8_t facility = 0x42;
    const uint8_t version = 0x03;
    const uint8_t code[2] = {0x12, 0x34};
    memset(frame, 0, 8);
    lfrfid_test_set_bit(frame, 17, true);
    set_bytes(frame, 9, &(uint8_t){0xF0}, 1);
    set_bytes(frame, 18, &facility, 1);
    lfrfid_test_set_bit(frame, 26, true);
    set_bytes(frame, 27, &version, 1);
    lfrfid_test_set_bit(frame, 35, true);
    set_bytes(frame, 36, &code[0], 1);
    lfrfid_test_set_bit(frame, 44, true);
    set_bytes(frame, 45, &code[1], 1);
    lfrfid_test_set_bit(frame, 53, true);
    uint8_t checksum = 0xFF - (0xF0 + facility + version + code[0] + code[1]);
    set_bytes(frame, 54, &checksum, 1);
    lfrfid_test_set_bit(frame, 62, true);
    lfrfid_test_set_bit(frame, 63, true);
}

void test_ioprox_matches_upstream_layout(void)
{
    uint8_t frame[8];
    const uint8_t expected[4] = {0x42, 0x03, 0x12, 0x34};
    build_ioprox(frame);
    protocol_ioprox.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_ioprox.decoder.execute(s_events, fsk_ioprox(frame, 64)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 4);
}

static void build_viking(uint8_t frame[11])
{
    const uint8_t id[4] = {0x01, 0x23, 0x45, 0x67};
    memset(frame, 0, 11);
    frame[0] = 0xF2;
    set_bytes(frame, 24, id, 4);
    frame[7] = id[0] ^ id[1] ^ id[2] ^ id[3] ^ 0xF2 ^ 0xA8;
    frame[8] = 0xF2;
}

void test_viking_matches_upstream_layout(void)
{
    uint8_t frame[11];
    const uint8_t expected[4] = {0x01, 0x23, 0x45, 0x67};
    build_viking(frame);
    protocol_viking.decoder.begin(NULL);
    TEST_ASSERT_TRUE(manch(protocol_viking, frame, 88, 128));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 4);
}

static uint64_t u64be(const uint8_t data[8])
{
    uint64_t value = 0;
    for(size_t i = 0; i < 8; i++) value = (value << 8) | data[i];
    return value;
}

void test_electra_returns_first_epilogue_bytes(void)
{
    const uint8_t uid[5] = {0x01, 0x23, 0x45, 0x67, 0x89};
    const uint8_t epilogue[8] = {0x7E, 0x71, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA};
    uint8_t base[8];
    uint8_t frame[16];
    em4100_build_frame8_from_uid(base, uid, 5);
    set_bytes(frame, 0, base, 8);
    set_bytes(frame, 64, epilogue, 8);
    uint64_t base_value = u64be(base);
    (void)base_value;

    protocol_electra.decoder.begin(NULL);
    TEST_ASSERT_TRUE(manch(protocol_electra, frame, 128, 256));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(uid, lfrfid_tag_info.uid, 5);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(epilogue, &lfrfid_tag_info.uid[5], 3);
}

static void build_gproxii_ex(uint8_t frame[12], bool bad_parity)
{
    uint8_t decoded[9] = {
        0x90, 0x6B, 0x01, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00,
    };
    if (bad_parity)
        lfrfid_test_set_bit(decoded, 32, !lfrfid_test_get_bit(decoded, 32));
    memset(frame, 0, 12);
    for(size_t bit = 0; bit < 6; bit++) lfrfid_test_set_bit(frame, bit, bit != 5);
    for(size_t i = 1; i < 9; i++) decoded[i] ^= decoded[0];
    for(size_t i = 0; i < 9; i++) decoded[i] = lfrfid_test_reverse8(decoded[i]);
    for(size_t group = 0; group < 18; group++) {
        for(size_t bit = 0; bit < 4; bit++) {
            lfrfid_test_set_bit(frame, 6 + group * 5 + bit,
                                lfrfid_test_get_bit(decoded, group * 4 + bit));
        }
    }
}

static void build_gproxii(uint8_t frame[12])
{
    build_gproxii_ex(frame, false);
}

void test_gproxii_reverses_and_dexors_card_data(void)
{
    const uint8_t expected[9] = {0x90, 0x6B, 0x01, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00};
    uint8_t frame[12];
    build_gproxii(frame);
    protocol_gproxii.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_gproxii.decoder.execute(s_events, biphase(frame, 96, true)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 9);
}

static void build_noralsy(uint8_t frame[12])
{
    for(size_t i = 0; i < 12; i++) frame[i] = (uint8_t)(i + 1);
    for(size_t bit = 0; bit < 12; bit++) lfrfid_test_set_bit(frame, bit, (0xBB0 >> (11 - bit)) & 1);
    uint8_t chk1 = 0;
    for(size_t bit = 32; bit < 72; bit += 4) chk1 ^= bl_get_bits(frame, bit, 4);
    bl_set_bits(frame, 72, chk1, 4);
    uint8_t chk2 = 0;
    for(size_t bit = 0; bit < 76; bit += 4) chk2 ^= bl_get_bits(frame, bit, 4);
    bl_set_bits(frame, 76, chk2, 4);
}

void test_noralsy_uses_upstream_checksum_regions(void)
{
    uint8_t frame[12];
    build_noralsy(frame);
    protocol_noralsy.decoder.begin(NULL);
    TEST_ASSERT_TRUE(manch(protocol_noralsy, frame, 96, 128));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(frame, lfrfid_tag_info.uid, 12);
}

static void build_keri(uint8_t frame[16])
{
    const uint8_t id[4] = {0x92, 0x34, 0x56, 0x78};
    memset(frame, 0, 13);
    frame[0] = 0xE0;
    lfrfid_test_set_bit(frame, 32, true);
    set_bytes(frame, 32, id, 4);
    frame[8] = 0xE0;
    lfrfid_test_set_bit(frame, 96, true);
    set_bytes(frame, 96, id, 4);
}

void test_keri_requires_full_preamble_and_matching_frames(void)
{
    const uint8_t expected[4] = {0x92, 0x34, 0x56, 0x78};
    uint8_t frame[16];
    build_keri(frame);
    protocol_keri.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_keri.decoder.execute(s_events, psk(frame, 128)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 4);
}

static uint8_t nex_parity(const uint8_t hex[5])
{
    uint8_t p = 0;
    for(size_t i = 0; i < 5; i++) {
        p ^= hex[i] >> 4;
        p ^= hex[i] & 0x0F;
    }
    return ((p >> 3) & 1) | (((p >> 1) & 1) << 1) |
           (((p >> 2) & 1) << 2) | ((p & 1) << 3);
}

static uint32_t nex_descramble(uint32_t scrambled)
{
    static const uint8_t map[32] = {
        31,27,23,19,15,11,7,3,30,26,22,18,14,10,6,2,
        29,25,21,17,13,9,5,1,28,24,20,16,12,8,4,0,
    };
    uint32_t id = 0;
    for(size_t i = 0; i < 32; i++) {
        if(scrambled & (1UL << map[i])) id |= 1UL << (31 - i);
    }
    return id;
}

static void build_nexwatch(uint8_t frame[12])
{
    memset(frame, 0, 12);
    frame[0] = 0x56;
    set_bytes(frame, 40, (const uint8_t[]){0x13, 0x57, 0x9B, 0xDF}, 4);
    bl_set_bits(frame, 72, 3, 4);
    uint8_t hex[5];
    for(size_t i = 0; i < 5; i++) hex[i] = bl_get_bits(frame, 40 + i * 8, 8);
    hex[4] &= 0xF0;
    bl_set_bits(frame, 76, nex_parity(hex), 4);
    frame[10] = 0xA5;
}

void test_nexwatch_descrambles_like_upstream(void)
{
    const uint32_t scrambled = 0x13579BDF;
    const uint32_t expected = nex_descramble(scrambled);
    uint8_t frame[12];
    build_nexwatch(frame);
    protocol_nexwatch.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_nexwatch.decoder.execute(s_events, psk(frame, 96)));
    const uint8_t raw[8] = {0, 0x13, 0x57, 0x9B, 0xDF, 0x3A, 0xA5, 0};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, lfrfid_tag_info.uid, 8);
    char rendered[64];
    char expected_text[32];
    protocol_nexwatch.render_data(NULL, rendered);
    snprintf(expected_text, sizeof(expected_text), "ID: %lu", (unsigned long)expected);
    TEST_ASSERT_NOT_NULL(strstr(rendered, expected_text));
    TEST_ASSERT_NOT_NULL(strstr(rendered, "Mode: 3"));
}

void test_indala224_decodes_full_payload(void)
{
    uint8_t expected[28];
    uint8_t phase[32] = {0};
    memset(expected, 0, sizeof(expected));
    lfrfid_test_set_bit(expected, 0, true);
    for(size_t bit = 30; bit < 224; bit++)
        lfrfid_test_set_bit(expected, bit, ((bit - 30) % 13) < 6);
    lfrfid_test_set_bit(expected, 223, true);
    lfrfid_test_set_bit(phase, 0, true);
    for(size_t bit = 0; bit < 224; bit++) {
        lfrfid_test_set_bit(phase, bit + 1,
                            lfrfid_test_get_bit(phase, bit) ^ lfrfid_test_get_bit(expected, bit));
    }
    lfrfid_test_set_bit(phase, 224, true);

    protocol_indala224.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_indala224.decoder.execute(s_events, psk(phase, 256)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 28);
}

void test_insta_fob_decodes_data_blocks(void)
{
    const uint8_t data[8] = {0x00, 0x10, 0x70, 0x60, 1, 2, 3, 4};
    uint8_t frame[29] = {0};
    set_bytes(frame, 7, data, 8);
    protocol_insta_fob.decoder.begin(NULL);
    TEST_ASSERT_TRUE(manch(protocol_insta_fob, frame, 232, 128));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(data, lfrfid_tag_info.uid, 8);
}

static void build_awid(uint8_t frame[13])
{
    const uint8_t decoded[9] = {26, 1, 2, 3, 4, 5, 6, 7, 8};
    memset(frame, 0, 13);
    frame[0] = 1;
    for(size_t group = 0; group < 22; group++) {
        uint8_t value = bl_get_bits(decoded, group * 3, 3) << 1;
        value |= lfrfid_test_parity(decoded, group * 3, 3) ? 0 : 1;
        bl_set_bits(frame, 8 + group * 4, value, 4);
    }
    frame[12] = 1;
}

void test_awid_decodes_66_bit_payload(void)
{
    const uint8_t expected[9] = {26, 1, 2, 3, 4, 5, 6, 7, 0};
    uint8_t frame[13];
    build_awid(frame);
    protocol_awid.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_awid.decoder.execute(s_events, fsk(frame, 104)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 9);
}

static void build_paradox(uint8_t frame[13])
{
    const uint8_t decoded[6] = {1, 2, 3, 4, 5, 0};
    memset(frame, 0, 13);
    frame[0] = 0x0F;
    for(size_t bit = 0; bit < 44; bit++) {
        bool value = lfrfid_test_get_bit(decoded, bit);
        lfrfid_test_set_bit(frame, 8 + bit * 2, value);
        lfrfid_test_set_bit(frame, 8 + bit * 2 + 1, !value);
    }
    frame[12] = 0x0F;
}

void test_paradox_decodes_manchester_payload(void)
{
    const uint8_t expected[6] = {1, 2, 3, 4, 5, 0};
    uint8_t frame[13];
    build_paradox(frame);
    protocol_paradox.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_paradox.decoder.execute(s_events, fsk(frame, 104)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 6);
}

static void build_hidex(uint8_t frame[25])
{
    const uint8_t decoded[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0};
    memset(frame, 0, 25);
    frame[0] = HID_EX_PREAMBLE;
    for(size_t bit = 0; bit < 92; bit++) {
        bool value = lfrfid_test_get_bit(decoded, bit);
        lfrfid_test_set_bit(frame, 8 + bit * 2, value);
        lfrfid_test_set_bit(frame, 8 + bit * 2 + 1, !value);
    }
    frame[24] = HID_EX_PREAMBLE;
}

void test_hidex_decodes_extended_payload(void)
{
    const uint8_t expected[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0};
    uint8_t frame[25];
    build_hidex(frame);
    protocol_hid_ex.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_hid_ex.decoder.execute(s_events, fsk(frame, 200)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 12);
    TEST_ASSERT_EQUAL_STRING("HIDExt", protocol_hid_ex.name);
}

static void build_gallagher(uint8_t frame[14])
{
    memset(frame, 0, 14);
    frame[0] = 0x7F;
    frame[1] = 0xEA;
    for(size_t i = 0; i < 8; i++) {
        bl_set_bits(frame, 16 + i * 9, 0, 8);
        lfrfid_test_set_bit(frame, 16 + i * 9 + 8, true);
    }
    uint8_t zeros[8] = {0};
    uint8_t crc = lfrfid_test_crc8(zeros, 8, 0x07, 0x2C, false, false, 0);
    bl_set_bits(frame, 88, crc, 8);
    frame[12] = 0x7F;
    frame[13] = 0xEA;
}

void test_gallagher_accepts_valid_crc_frame(void)
{
    uint8_t frame[14];
    build_gallagher(frame);
    protocol_gallagher.decoder.begin(NULL);
    TEST_ASSERT_TRUE(manch(protocol_gallagher, frame, 112, 128));
}

static void build_jablotron(uint8_t frame[10])
{
    const uint8_t data[5] = {1, 2, 3, 4, 5};
    memset(frame, 0, 10);
    frame[0] = frame[1] = 0xFF;
    set_bytes(frame, 16, data, 5);
    uint8_t checksum = 0;
    for(size_t i = 0; i < 5; i++) checksum += data[i];
    checksum ^= 0x3A;
    frame[7] = checksum;
    frame[8] = frame[9] = 0xFF;
}

void test_jablotron_decodes_payload_and_checksum(void)
{
    const uint8_t expected[5] = {1, 2, 3, 4, 5};
    uint8_t frame[10];
    build_jablotron(frame);
    protocol_jablotron.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_jablotron.decoder.execute(s_events, biphase(frame, 80, false)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 5);
}

static size_t hex_char(uint8_t value, char *out)
{
    const char *hex = "0123456789ABCDEF";
    out[0] = hex[(value >> 4) & 0xF];
    out[1] = hex[value & 0xF];
    return 2;
}

static void build_pac(uint8_t frame[17])
{
    const uint8_t id[4] = {1, 2, 3, 4};
    uint8_t idbytes[10] = {'2', '0'};
    for(size_t i = 0; i < 4; i++) hex_char(id[i], (char *)&idbytes[2 + i * 2]);

    memset(frame, 0, 17);
    for(size_t i = 0; i < 16; i++) frame[i] = 0x40 >> ((i + 3) % 5 * 2);
    frame[0] = 0xFF;
    frame[1] = 0x20;
    uint8_t checksum = 0;
    for(size_t i = 2; i < 13; i++) {
        uint8_t shift = 7 - (i + 3) % 4 * 2;
        size_t index = i + (i - 1) / 4;
        uint16_t pattern;
        if(i < 12) {
            pattern = lfrfid_test_reverse8(idbytes[i - 2]);
            pattern |= lfrfid_test_parity((const uint8_t *)&pattern, 0, 8) ? 0 : 1;
            if(i > 3) checksum ^= idbytes[i - 2];
        } else {
            pattern = (lfrfid_test_reverse8(checksum) & 0xFE) |
                      (lfrfid_test_parity(&checksum, 0, 8) ? 0 : 1);
        }
        pattern <<= shift;
        frame[index] |= pattern >> 8;
        frame[index + 1] |= pattern & 0xFF;
    }
}

void test_pac_stanley_decodes_ascii_credential(void)
{
    const uint8_t expected[4] = {1, 2, 3, 4};
    uint8_t frame[17];
    build_pac(frame);
    size_t count = 0;
    s_events[count].t_us = 2304;
    s_events[count++].edge = 1;
    for(size_t bit = 8; bit < 128; bit++) {
        s_events[count].t_us = 256;
        s_events[count++].edge = lfrfid_test_get_bit(frame, bit);
    }
    s_events[count].t_us = 2304;
    s_events[count++].edge = 1;
    protocol_pac_stanley.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_pac_stanley.decoder.execute(s_events, count));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 4);
}

static void build_securakey(uint8_t frame[12])
{
    const uint8_t decoded[6] = {0, 0x42, 0x12, 0x34, 0x15, 0x66};
    memset(frame, 0, 12);
    set_u32_bits(frame, 0, 0x3FE5A, 19);
    if (!lfrfid_test_parity(decoded, 8, 12))
        lfrfid_test_set_bit(frame, 35, true);
    if (lfrfid_test_parity(decoded, 20, 12))
        lfrfid_test_set_bit(frame, 63, true);
    lfrfid_test_copy_bits(frame, 36, decoded, 8, 1);
    lfrfid_test_copy_bits(frame, 38, decoded, 9, 7);
    lfrfid_test_copy_bits(frame, 45, decoded, 16, 1);
    lfrfid_test_copy_bits(frame, 47, decoded, 17, 8);
    lfrfid_test_copy_bits(frame, 56, decoded, 25, 7);
    lfrfid_test_copy_bits(frame, 65, decoded, 32, 8);
    lfrfid_test_copy_bits(frame, 74, decoded, 40, 8);
}

void test_securakey_decodes_rkkt26_fields(void)
{
    uint8_t frame[12];
    build_securakey(frame);
    protocol_securakey.decoder.begin(NULL);
    TEST_ASSERT_TRUE(manch(protocol_securakey, frame, 96, 160));
    TEST_ASSERT_EQUAL_UINT8(0x42, lfrfid_tag_info.uid[1]);
    TEST_ASSERT_EQUAL_UINT8(0x12, lfrfid_tag_info.uid[2]);
    TEST_ASSERT_EQUAL_UINT8(0x34, lfrfid_tag_info.uid[3]);
    TEST_ASSERT_EQUAL_UINT8(0x15, lfrfid_tag_info.uid[4]);
    TEST_ASSERT_EQUAL_UINT8(0x66, lfrfid_tag_info.uid[5]);
}

static void build_pyramid(uint8_t frame[19])
{
    const uint8_t fc = 0x42;
    const uint8_t card[2] = {0x12, 0x34};
    uint8_t pre[16] = {0};
    memset(frame, 0, 19);
    lfrfid_test_set_bit(frame, 15, true);
    lfrfid_test_set_bit(frame, 23, true);
    lfrfid_test_set_bit(frame, 143, true);
    lfrfid_test_set_bit(pre, 79, true);

    uint8_t wiegand[3] = {fc, card[0], card[1]};
    lfrfid_test_set_bit(pre, 80, lfrfid_test_parity(wiegand, 0, 12));
    lfrfid_test_copy_bits(pre, 81, wiegand, 0, 24);
    lfrfid_test_set_bit(pre, 105, !lfrfid_test_parity(wiegand, 12, 12));

    for(size_t word = 0; word < 102; word += 7) {
        size_t out = 8 + word + word / 7;
        uint8_t parity = 0;
        for(size_t bit = 0; bit < 7; bit++) {
            bool value = lfrfid_test_get_bit(pre, 8 + word + bit);
            parity ^= value;
            lfrfid_test_set_bit(frame, out++, value);
        }
        lfrfid_test_set_bit(frame, out, !parity);
    }

    uint8_t checksum_data[13];
    for(size_t i = 0; i < 13; i++) checksum_data[i] = bl_get_bits(frame, 16 + i * 8, 8);
    uint8_t crc = lfrfid_test_crc8(checksum_data, 13, 0x31, 0, true, true, 0);
    bl_set_bits(frame, 120, crc, 8);
}

void test_pyramid_decodes_facility_and_card(void)
{
    const uint8_t expected[4] = {26, 0x42, 0x12, 0x34};
    uint8_t frame[19];
    build_pyramid(frame);
    protocol_pyramid.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_pyramid.decoder.execute(s_events, fsk(frame, 152)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 4);
}

void test_em4100_decodes_valid_frame(void)
{
    const uint8_t expected[5] = {1, 2, 3, 4, 5};
    uint8_t frame[8];
    em4100_build_frame8_from_uid(frame, expected, 5);
    EM4100_Decoder_t dec = {0};
    memcpy(dec.frame_buffer, frame, 8);
    dec.bit_count = 64;
    TEST_ASSERT_TRUE(em4100_is_valid(&dec));
    protocol_em4100.decoder.begin(NULL);
    TEST_ASSERT_TRUE(manch(protocol_em4100, frame, 64, 256));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 5);
}

void test_em4100_decodes_merged_full_period_events(void)
{
    const uint8_t expected[5] = {1, 2, 3, 4, 5};
    uint8_t frame[8];
    em4100_build_frame8_from_uid(frame, expected, 5);
    size_t count = 0;
    for(size_t bit = 0; bit < 64; bit++) {
        for(size_t half = 0; half < 2; half++) {
            uint8_t edge = lfrfid_test_get_bit(frame, bit) ? (half == 0 ? 0 : 1)
                                                           : (half == 0 ? 1 : 0);
            if(count && s_events[count - 1].edge == edge) {
                s_events[count - 1].t_us += 256;
            } else {
                s_events[count].t_us = 256;
                s_events[count].edge = edge;
                count++;
            }
        }
    }
    bool detected = false;
    protocol_em4100.decoder.begin(NULL);
    for(size_t offset = 0; offset < count; offset += FRAME_CHUNK_SIZE) {
        size_t chunk = count - offset < FRAME_CHUNK_SIZE ? count - offset : FRAME_CHUNK_SIZE;
        detected |= protocol_em4100.decoder.execute(s_events + offset, chunk);
    }
    TEST_ASSERT_TRUE(detected);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 5);
}

void test_em4100_32_and_16_decode_valid_frames(void)
{
    const uint8_t expected[5] = {1, 2, 3, 4, 5};
    uint8_t frame[8];
    em4100_build_frame8_from_uid(frame, expected, 5);
    protocol_em4100_32.decoder.begin(NULL);
    TEST_ASSERT_TRUE(manch(protocol_em4100_32, frame, 64, 128));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 5);

    memset(&lfrfid_tag_info, 0, sizeof(lfrfid_tag_info));
    protocol_em4100_16.decoder.begin(NULL);
    TEST_ASSERT_TRUE(manch(protocol_em4100_16, frame, 64, 64));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 5);
}

static void build_indala26(uint8_t frame[16])
{
    memset(frame, 0, 13);
    frame[0] = 0xA0;
    lfrfid_test_set_bit(frame, 32, true);
    set_u32_bits(frame, 33, 0x3ABCDE, 22);
    bl_set_bits(frame, 55, 0x0A, 5);
    bl_set_bits(frame, 62, 0x01, 2);
    frame[8] = 0xA0;
    lfrfid_test_set_bit(frame, 96, true);
}

void test_indala26_decodes_psk_payload(void)
{
    uint8_t frame[16];
    const uint8_t expected[4] = {0xEA, 0xF3, 0x79, 0x48};
    build_indala26(frame);
    protocol_indala26.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_indala26.decoder.execute(s_events, psk(frame, 128)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 4);
}

void test_idteck_decodes_data_after_preamble(void)
{
    const uint8_t expected[8] = {0x49, 0x44, 0x54, 0x4B, 1, 2, 3, 4};
    uint8_t frame[16] = {0x49, 0x44, 0x54, 0x4B, 1, 2, 3, 4, 5, 6, 7, 8};
    protocol_idteck.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_idteck.decoder.execute(s_events, psk(frame, 128)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 8);
}

void test_h10301_decodes_standard_credential(void)
{
    const uint8_t uid[3] = {0x42, 0x12, 0x34};
    uint8_t frame[12];
    uid_bytes_to_h10301_raw96_bytes(uid, 3, 0x1D, 0x1556, 0x155556, frame);
    protocol_h10301.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_h10301.decoder.execute(s_events, fsk(frame, 96)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(uid, lfrfid_tag_info.uid, 3);
}

void test_remaining_protocols_have_encoders_and_writers(void)
{
    const LFRFIDProtocolBase *protocols[] = {
        &protocol_awid, &protocol_pyramid, &protocol_paradox, &protocol_hid_ex,
        &protocol_viking, &protocol_electra, &protocol_gallagher, &protocol_jablotron,
        &protocol_pac_stanley, &protocol_securakey, &protocol_gproxii, &protocol_noralsy,
        &protocol_idteck, &protocol_keri, &protocol_nexwatch, &protocol_indala224,
        &protocol_insta_fob, &protocol_indala26,
    };
    for (size_t p = 0; p < sizeof(protocols) / sizeof(protocols[0]); p++) {
        const LFRFIDProtocolBase *protocol = protocols[p];
        TEST_ASSERT_NOT_NULL(protocol->encoder.begin);
        TEST_ASSERT_NOT_NULL(protocol->write.begin);
        for (size_t i = 0; i < sizeof(lfrfid_tag_info.uid); i++)
            lfrfid_tag_info.uid[i] = (uint8_t)(i + 1);
        if (protocol == &protocol_gproxii) {
            const uint8_t uid[9] = {0x90, 0x6B, 0x01, 0, 0, 0, 0, 0x80, 0};
            memcpy(lfrfid_tag_info.uid, uid, sizeof(uid));
        } else if (protocol == &protocol_awid) {
            lfrfid_tag_info.uid[0] = 26;
        } else if (protocol == &protocol_keri) {
            lfrfid_tag_info.uid[0] |= 0x80;
        } else if (protocol == &protocol_pyramid) {
            const uint8_t uid[4] = {26, 0x42, 0x12, 0x34};
            memcpy(lfrfid_tag_info.uid, uid, sizeof(uid));
        } else if (protocol == &protocol_securakey) {
            const uint8_t uid[6] = {0, 0x42, 0x12, 0x34, 0x15, 0x66};
            memcpy(lfrfid_tag_info.uid, uid, sizeof(uid));
        }
        char message[80];
        snprintf(message, sizeof(message), "%s encoder", protocol->name);
        TEST_ASSERT_TRUE_MESSAGE(protocol->encoder.begin(&lfrfid_tag_info), message);
        TEST_ASSERT_GREATER_THAN_UINT16_MESSAGE(0, lfrfid_encoded_data.length, message);
        TEST_ASSERT_LESS_OR_EQUAL_UINT16_MESSAGE(ENCODED_DATA_MAX,
                                                 lfrfid_encoded_data.length, message);
        if (protocol == &protocol_indala224)
            TEST_ASSERT_EQUAL_UINT16(225 * 32, lfrfid_encoded_data.length);

        LFRFIDProgram write = {.type = LFRFIDProgramTypeT5577};
        TEST_ASSERT_NOT_NULL_MESSAGE(protocol->write.begin, protocol->name);
        protocol->write.begin(&lfrfid_tag_info, &write);
        TEST_ASSERT_GREATER_THAN_UINT32(1, write.t5577.max_blocks);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(T5577_BLOCK_COUNT, write.t5577.max_blocks);
    }
}

static void wave_to_events(size_t step_group)
{
    size_t count = 0;
    for (size_t i = 0; i < lfrfid_encoded_data.length; i += step_group) {
        uint32_t duration = 0;
        for (size_t j = 0; j < step_group && i + j < lfrfid_encoded_data.length; j++)
            duration += lfrfid_encoded_data.data[i + j].time_us;
        s_events[count].t_us = duration;
        s_events[count].edge = lfrfid_encoded_data.data[i].bsrr == 0x00000004;
        count++;
    }
    lfrfid_encoded_data.length = count;
}

static void assert_repeated_encoder_roundtrip_group_repeat(const LFRFIDProtocolBase *protocol,
                                              const uint8_t *expected, size_t expected_size,
                                              uint32_t expected_max_blocks, size_t step_group,
                                              size_t repeats)
{
    memcpy(lfrfid_tag_info.uid, expected, expected_size);
    TEST_ASSERT_TRUE(protocol->encoder.begin(&lfrfid_tag_info));
    wave_to_events(step_group);
    const size_t frame_events = lfrfid_encoded_data.length;
    const size_t total_events = frame_events * repeats;
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(sizeof(s_events) / sizeof(s_events[0]), total_events);
    for (size_t repeat = 1; repeat < repeats; repeat++)
        memcpy(&s_events[frame_events * repeat], s_events, frame_events * sizeof(s_events[0]));

    protocol->decoder.begin(NULL);
    bool decoded = false;
    for (size_t offset = 0; offset < total_events; offset += FRAME_CHUNK_SIZE)
    {
        size_t remaining = total_events - offset;
        size_t chunk = remaining < FRAME_CHUNK_SIZE ? remaining : FRAME_CHUNK_SIZE;
        if (protocol->decoder.execute(&s_events[offset], chunk))
        {
            decoded = true;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(decoded, protocol->name);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, expected_size);

    LFRFIDProgram write = {.type = LFRFIDProgramTypeT5577};
    TEST_ASSERT_NOT_NULL(protocol->write.begin);
    protocol->write.begin(&lfrfid_tag_info, &write);
    TEST_ASSERT_EQUAL_UINT32(expected_max_blocks, write.t5577.max_blocks);
    TEST_ASSERT_EQUAL_UINT32((expected_max_blocks - 1U) << T5577_MAXBLOCK_SHIFT,
                             write.t5577.block_data[0] & (7U << T5577_MAXBLOCK_SHIFT));
}

static void assert_repeated_encoder_roundtrip_group(const LFRFIDProtocolBase *protocol,
                                              const uint8_t *expected, size_t expected_size,
                                              uint32_t expected_max_blocks, size_t step_group)
{
    assert_repeated_encoder_roundtrip_group_repeat(protocol, expected, expected_size,
                                                   expected_max_blocks, step_group, 2U);
}

static void assert_repeated_encoder_roundtrip(const LFRFIDProtocolBase *protocol,
                                              const uint8_t *expected, size_t expected_size,
                                              uint32_t expected_max_blocks)
{
    assert_repeated_encoder_roundtrip_group(protocol, expected, expected_size,
                                            expected_max_blocks, 1U);
}

void test_pac_encoder_roundtrip(void)
{
    const uint8_t expected[4] = {1, 2, 3, 4};
    memcpy(lfrfid_tag_info.uid, expected, 4);
    TEST_ASSERT_TRUE(protocol_pac_stanley.encoder.begin(&lfrfid_tag_info));
    wave_to_events(1);
    size_t count = lfrfid_encoded_data.length;
    protocol_pac_stanley.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_pac_stanley.decoder.execute(s_events, count));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 4);

    LFRFIDProgram write = {.type = LFRFIDProgramTypeT5577};
    TEST_ASSERT_NOT_NULL(protocol_pac_stanley.write.begin);
    protocol_pac_stanley.write.begin(&lfrfid_tag_info, &write);
    TEST_ASSERT_EQUAL_UINT32(5U, write.t5577.max_blocks);
    TEST_ASSERT_EQUAL_UINT32(T5577_TRANS_BL_1_4,
                             write.t5577.block_data[0] & (7U << T5577_MAXBLOCK_SHIFT));
    TEST_ASSERT_EQUAL_UINT32(0U, write.t5577.block_data[5]);
}

void test_indala26_encoder_roundtrip(void)
{
    memcpy(lfrfid_tag_info.uid, (const uint8_t[]){0xEA, 0xF3, 0x79, 0x48}, 4);
    TEST_ASSERT_TRUE(protocol_indala26.encoder.begin(&lfrfid_tag_info));
    wave_to_events(32);
    size_t count = lfrfid_encoded_data.length;
    memcpy(&s_events[count], s_events, count * sizeof(s_events[0]));
    count *= 2;
    protocol_indala26.decoder.begin(NULL);
    TEST_ASSERT_TRUE(protocol_indala26.decoder.execute(s_events, count));
    const uint8_t expected[4] = {0xEA, 0xF3, 0x79, 0x48};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, lfrfid_tag_info.uid, 4);
}

void test_awid_encoder_roundtrip_covers_high_group_values(void)
{
    const uint8_t expected[9] = {26, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xC0};
    assert_repeated_encoder_roundtrip(&protocol_awid, expected, sizeof(expected), 4U);
}

void test_gallagher_encoder_roundtrip_preserves_all_fields(void)
{
    const uint8_t expected[8] = {0xA5, 0x00, 0xBC, 0xDE, 0x00, 0xAB, 0xCD, 0xEF};
    assert_repeated_encoder_roundtrip(&protocol_gallagher, expected, sizeof(expected), 4U);
}

void test_jablotron_encoder_roundtrip_uses_checksum_xor(void)
{
    const uint8_t expected[5] = {1, 2, 3, 4, 5};
    assert_repeated_encoder_roundtrip(&protocol_jablotron, expected, sizeof(expected), 3U);
}

void test_additional_frames_repeat_without_decoder_lookahead(void)
{
    const uint8_t hidex[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0};
    assert_repeated_encoder_roundtrip(&protocol_hid_ex, hidex, sizeof(hidex), 7U);
    const uint8_t paradox[6] = {26, 0x42, 0x12, 0x34, 0x56, 0x70};
    assert_repeated_encoder_roundtrip(&protocol_paradox, paradox, sizeof(paradox), 4U);
    const uint8_t pyramid[4] = {26, 0x42, 0x12, 0x34};
    assert_repeated_encoder_roundtrip(&protocol_pyramid, pyramid, sizeof(pyramid), 5U);
    const uint8_t viking[4] = {1, 2, 3, 4};
    assert_repeated_encoder_roundtrip(&protocol_viking, viking, sizeof(viking), 3U);
}

void test_insta_fob_encoder_matches_momentum_transmit_layout(void)
{
    const uint8_t credential[8] = {0x00, 0x10, 0x70, 0x60, 1, 2, 3, 4};
    memcpy(lfrfid_tag_info.uid, credential, sizeof(credential));

    TEST_ASSERT_TRUE(protocol_insta_fob.encoder.begin(&lfrfid_tag_info));
    TEST_ASSERT_EQUAL_UINT16((INSTAFOB_ENCODED_BITS - 1U) * 2U,
                             lfrfid_encoded_data.length);
    for(size_t bit = 0; bit < INSTAFOB_ENCODED_BITS - 1U; bit++) {
        const bool value = bit < INSTAFOB_DECODED_DATA_SIZE * 8U &&
                           (credential[bit / 8U] & (0x80U >> (bit % 8U)));
        const uint32_t first = value ? 0x00040000U : 0x00000004U;
        const uint32_t second = value ? 0x00000004U : 0x00040000U;
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(first, lfrfid_encoded_data.data[bit * 2U].bsrr,
                                         "Manchester first half");
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(second, lfrfid_encoded_data.data[bit * 2U + 1U].bsrr,
                                         "Manchester second half");
        TEST_ASSERT_EQUAL_UINT16(INSTAFOB_HALF_BIT_US,
                                 lfrfid_encoded_data.data[bit * 2U].time_us);
        TEST_ASSERT_EQUAL_UINT16(INSTAFOB_HALF_BIT_US,
                                 lfrfid_encoded_data.data[bit * 2U + 1U].time_us);
    }
}

void test_insta_fob_write_programs_all_configured_blocks(void)
{
    const uint8_t credential[8] = {0x00, 0x10, 0x70, 0x60, 1, 2, 3, 4};
    LFRFIDProgram write = {.type = LFRFIDProgramTypeT5577};
    memcpy(lfrfid_tag_info.uid, credential, sizeof(credential));

    TEST_ASSERT_TRUE(protocol_insta_fob.write.begin(&lfrfid_tag_info, &write));
    TEST_ASSERT_EQUAL_UINT32(8, write.t5577.max_blocks);
    TEST_ASSERT_EQUAL_UINT32(T5577_MOD_MANCHESTER | T5577_BITRATE_RF_32 |
                             T5577_SST_TERM | T5577_TRANS_BL_1_7,
                             write.t5577.block_data[0]);
    TEST_ASSERT_EQUAL_HEX32(0x00107060, write.t5577.block_data[1]);
    TEST_ASSERT_EQUAL_HEX32(0x01020304, write.t5577.block_data[2]);
    for (uint8_t block = 3; block < 8; block++)
        TEST_ASSERT_EQUAL_UINT32(0, write.t5577.block_data[block]);
}

void test_native_hid_ex_generic_alias_remains_accepted(void)
{
    TEST_ASSERT_EQUAL(LFRFIDProtocolHIDExGeneric,
                      lfrfid_get_protocol_by_name("HID Ex Generic"));
}

void test_em4100_variants_encoder_roundtrip(void)
{
    const uint8_t expected[5] = {1, 2, 3, 4, 5};
    const LFRFIDProtocolBase *variants[] = {
        &protocol_em4100, &protocol_em4100_32, &protocol_em4100_16,
    };
    const uint16_t bitrates[] = {64, 32, 16};
    for (size_t i = 0; i < 3; i++) {
        lfrfid_tag_info.bitrate = bitrates[i];
        assert_repeated_encoder_roundtrip(variants[i], expected, sizeof(expected), 3U);
    }
}

void test_fdx_protocols_encoder_roundtrip(void)
{
    assert_repeated_encoder_roundtrip(&protocol_fdx_a,
        (const uint8_t[]){0x03, 0x0C, 0x30, 0xC0, 0x00}, FDX_A_DECODED_SIZE, 4U);
    assert_repeated_encoder_roundtrip(&protocol_fdx_b,
        (const uint8_t[]){1, 2, 3, 4, 5, 6, 7, 8, 0x12, 0x34, 0x56},
        FDX_B_DECODED_SIZE, 5U);
}

void test_hid_protocols_encoder_roundtrip(void)
{
    assert_repeated_encoder_roundtrip(&protocol_h10301,
        (const uint8_t[]){0x42, 0x12, 0x34}, 3U, 4U);
    assert_repeated_encoder_roundtrip(&protocol_hid_generic,
        (const uint8_t[]){0x01, 0x23, 0x45, 0x67, 0x89, 0xA0},
        HID_GENERIC_DECODED_SIZE, 4U);
}

void test_additional_protocol_encoder_roundtrips(void)
{
    assert_repeated_encoder_roundtrip(&protocol_electra,
        (const uint8_t[]){1, 2, 3, 4, 5, 0x7E, 0x71, 0xAA}, 8U, 5U);
    assert_repeated_encoder_roundtrip(&protocol_securakey,
        (const uint8_t[]){0, 0x42, 0x12, 0x34, 0x15, 0x66}, 6U, 4U);
    assert_repeated_encoder_roundtrip(&protocol_gproxii,
        (const uint8_t[]){0x90, 0x6B, 0x01, 0, 0, 0, 0, 0x80, 0}, 9U, 4U);
    uint8_t noralsy[12];
    build_noralsy(noralsy);
    assert_repeated_encoder_roundtrip(&protocol_noralsy, noralsy, sizeof(noralsy), 4U);
    assert_repeated_encoder_roundtrip_group(&protocol_idteck,
        (const uint8_t[]){0x49, 0x44, 0x54, 0x4B, 1, 2, 3, 4}, 8U, 3U, 32U);
    assert_repeated_encoder_roundtrip_group(&protocol_keri,
        (const uint8_t[]){0x92, 0x34, 0x56, 0x78}, 4U, 3U, 32U);
    assert_repeated_encoder_roundtrip_group(&protocol_nexwatch,
        (const uint8_t[]){0, 0x13, 0x57, 0x9B, 0xDF, 0x3A, 0xA5, 0}, 8U, 4U, 32U);
    assert_repeated_encoder_roundtrip_group_repeat(&protocol_indala224,
        (const uint8_t[]){0x80, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
                          11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 0x80},
        28U, 8U, 32U, 3U);
}

void test_gproxii_rejects_bad_card_parity(void)
{
    uint8_t frame[12];
    build_gproxii_ex(frame, true);
    protocol_gproxii.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_gproxii.decoder.execute(s_events, biphase(frame, 96, true)));
}

void test_nexwatch_rejects_bad_parity(void)
{
    uint8_t frame[12];
    build_nexwatch(frame);
    lfrfid_test_set_bit(frame, 76, !lfrfid_test_get_bit(frame, 76));
    protocol_nexwatch.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_nexwatch.decoder.execute(s_events, psk(frame, 96)));
}

void test_em4100_rejects_bad_row_parity(void)
{
    uint8_t frame[8];
    em4100_build_frame8_from_uid(frame, (const uint8_t[]){1, 2, 3, 4, 5}, 5);
    lfrfid_test_set_bit(frame, 13, !lfrfid_test_get_bit(frame, 13));
    protocol_em4100.decoder.begin(NULL);
    TEST_ASSERT_FALSE(manch(protocol_em4100, frame, 64, 256));
}

void test_h10301_rejects_bad_wiegand_parity(void)
{
    uint8_t frame[12];
    uid_bytes_to_h10301_raw96_bytes((const uint8_t[]){0x42, 0x12, 0x34}, 3,
                                    0x1D, 0x1556, 0x155556, frame);
    lfrfid_test_set_bit(frame, 16, !lfrfid_test_get_bit(frame, 16));
    protocol_h10301.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_h10301.decoder.execute(s_events, fsk(frame, 96)));
}

void test_indala26_rejects_bad_second_preamble(void)
{
    uint8_t frame[16];
    build_indala26(frame);
    lfrfid_test_set_bit(frame, 96, false);
    protocol_indala26.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_indala26.decoder.execute(s_events, psk(frame, 128)));
}

void test_awid_rejects_bad_group_parity(void)
{
    uint8_t frame[13];
    build_awid(frame);
    lfrfid_test_set_bit(frame, 11, !lfrfid_test_get_bit(frame, 11));
    protocol_awid.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_awid.decoder.execute(s_events, fsk(frame, 104)));
}

void test_pyramid_rejects_bad_crc(void)
{
    uint8_t frame[19];
    build_pyramid(frame);
    lfrfid_test_set_bit(frame, 120, !lfrfid_test_get_bit(frame, 120));
    protocol_pyramid.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_pyramid.decoder.execute(s_events, fsk(frame, 152)));
}

void test_paradox_rejects_invalid_manchester_pair(void)
{
    uint8_t frame[13];
    build_paradox(frame);
    lfrfid_test_set_bit(frame, 16, false);
    lfrfid_test_set_bit(frame, 17, false);
    protocol_paradox.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_paradox.decoder.execute(s_events, fsk(frame, 104)));
}

void test_ioprox_rejects_bad_checksum(void)
{
    uint8_t frame[8];
    build_ioprox(frame);
    lfrfid_test_set_bit(frame, 54, !lfrfid_test_get_bit(frame, 54));
    protocol_ioprox.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_ioprox.decoder.execute(s_events, fsk_ioprox(frame, 64)));
}

void test_hidex_rejects_invalid_manchester_pair(void)
{
    uint8_t frame[25];
    build_hidex(frame);
    lfrfid_test_set_bit(frame, 16, false);
    lfrfid_test_set_bit(frame, 17, false);
    protocol_hid_ex.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_hid_ex.decoder.execute(s_events, fsk(frame, 200)));
}

void test_viking_rejects_bad_xor_checksum(void)
{
    uint8_t frame[11];
    build_viking(frame);
    frame[7] ^= 1U;
    protocol_viking.decoder.begin(NULL);
    TEST_ASSERT_FALSE(manch(protocol_viking, frame, 88, 128));
}

void test_electra_rejects_bad_base_parity(void)
{
    uint8_t base[8];
    uint8_t frame[16];
    em4100_build_frame8_from_uid(base, (const uint8_t[]){1, 2, 3, 4, 5}, 5);
    set_bytes(frame, 0, base, 8);
    set_bytes(frame, 64, (const uint8_t[]){0x7E, 0x71, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA}, 8);
    lfrfid_test_set_bit(frame, 13, !lfrfid_test_get_bit(frame, 13));
    protocol_electra.decoder.begin(NULL);
    TEST_ASSERT_FALSE(manch(protocol_electra, frame, 128, 256));
}

void test_gallagher_rejects_bad_crc(void)
{
    uint8_t frame[14];
    build_gallagher(frame);
    lfrfid_test_set_bit(frame, 88, !lfrfid_test_get_bit(frame, 88));
    protocol_gallagher.decoder.begin(NULL);
    TEST_ASSERT_FALSE(manch(protocol_gallagher, frame, 112, 128));
}

void test_jablotron_rejects_bad_checksum(void)
{
    uint8_t frame[10];
    build_jablotron(frame);
    lfrfid_test_set_bit(frame, 56, !lfrfid_test_get_bit(frame, 56));
    protocol_jablotron.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_jablotron.decoder.execute(s_events, biphase(frame, 80, false)));
}

void test_pac_stanley_rejects_bad_parity(void)
{
    uint8_t frame[17];
    build_pac(frame);
    size_t count = 0;
    s_events[count].t_us = 2304;
    s_events[count++].edge = 1;
    for(size_t bit = 8; bit < 128; bit++) {
        bool value = lfrfid_test_get_bit(frame, bit);
        if(bit == 39) value = !value;
        s_events[count].t_us = 256;
        s_events[count++].edge = value;
    }
    s_events[count].t_us = 2304;
    s_events[count++].edge = 1;
    protocol_pac_stanley.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_pac_stanley.decoder.execute(s_events, count));
}

void test_securakey_rejects_nonzero_spacer(void)
{
    uint8_t frame[12];
    build_securakey(frame);
    lfrfid_test_set_bit(frame, 37, true);
    protocol_securakey.decoder.begin(NULL);
    TEST_ASSERT_FALSE(manch(protocol_securakey, frame, 96, 160));
}

void test_noralsy_rejects_bad_checksum(void)
{
    uint8_t frame[12];
    build_noralsy(frame);
    lfrfid_test_set_bit(frame, 72, !lfrfid_test_get_bit(frame, 72));
    protocol_noralsy.decoder.begin(NULL);
    TEST_ASSERT_FALSE(manch(protocol_noralsy, frame, 96, 128));
}

void test_idteck_rejects_wrong_magic(void)
{
    uint8_t frame[16] = {0x49, 0x44, 0x54, 0x4B, 1, 2, 3, 4, 5, 6, 7, 8};
    frame[0] ^= 1U;
    protocol_idteck.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_idteck.decoder.execute(s_events, psk(frame, 128)));
}

void test_keri_rejects_mismatched_repeated_payload(void)
{
    uint8_t frame[16];
    build_keri(frame);
    frame[12] ^= 1U;
    protocol_keri.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_keri.decoder.execute(s_events, psk(frame, 128)));
}

void test_indala224_rejects_bad_second_preamble(void)
{
    uint8_t expected[28];
    uint8_t phase[32] = {0};
    memset(expected, 0, sizeof(expected));
    lfrfid_test_set_bit(expected, 0, true);
    for(size_t bit = 30; bit < 224; bit++)
        lfrfid_test_set_bit(expected, bit, ((bit - 30) % 13) < 6);
    lfrfid_test_set_bit(expected, 223, true);
    lfrfid_test_set_bit(phase, 0, true);
    for(size_t bit = 0; bit < 224; bit++)
        lfrfid_test_set_bit(phase, bit + 1,
                            lfrfid_test_get_bit(phase, bit) ^ lfrfid_test_get_bit(expected, bit));
    lfrfid_test_set_bit(phase, 224, true);
    lfrfid_test_set_bit(phase, 225, true);
    lfrfid_test_set_bit(phase, 226, true);
    protocol_indala224.decoder.begin(NULL);
    TEST_ASSERT_FALSE(protocol_indala224.decoder.execute(s_events, psk(phase, 256)));
}

void test_insta_fob_rejects_wrong_magic(void)
{
    uint8_t frame[29] = {0};
    set_bytes(frame, 7, (const uint8_t[]){0x00, 0x10, 0x70, 0x61, 1, 2, 3, 4}, 8);
    protocol_insta_fob.decoder.begin(NULL);
    TEST_ASSERT_FALSE(manch(protocol_insta_fob, frame, 232, 128));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ioprox_matches_upstream_layout);
    RUN_TEST(test_viking_matches_upstream_layout);
    RUN_TEST(test_electra_returns_first_epilogue_bytes);
    RUN_TEST(test_gproxii_reverses_and_dexors_card_data);
    RUN_TEST(test_noralsy_uses_upstream_checksum_regions);
    RUN_TEST(test_keri_requires_full_preamble_and_matching_frames);
    RUN_TEST(test_nexwatch_descrambles_like_upstream);
    RUN_TEST(test_indala224_decodes_full_payload);
    RUN_TEST(test_insta_fob_decodes_data_blocks);
    RUN_TEST(test_awid_decodes_66_bit_payload);
    RUN_TEST(test_paradox_decodes_manchester_payload);
    RUN_TEST(test_hidex_decodes_extended_payload);
    RUN_TEST(test_gallagher_accepts_valid_crc_frame);
    RUN_TEST(test_jablotron_decodes_payload_and_checksum);
    RUN_TEST(test_pac_stanley_decodes_ascii_credential);
    RUN_TEST(test_securakey_decodes_rkkt26_fields);
    RUN_TEST(test_em4100_decodes_valid_frame);
    RUN_TEST(test_em4100_decodes_merged_full_period_events);
    RUN_TEST(test_em4100_32_and_16_decode_valid_frames);
    RUN_TEST(test_pyramid_decodes_facility_and_card);
    RUN_TEST(test_indala26_decodes_psk_payload);
    RUN_TEST(test_idteck_decodes_data_after_preamble);
    RUN_TEST(test_h10301_decodes_standard_credential);
    RUN_TEST(test_remaining_protocols_have_encoders_and_writers);
    RUN_TEST(test_pac_encoder_roundtrip);
    RUN_TEST(test_indala26_encoder_roundtrip);
    RUN_TEST(test_awid_encoder_roundtrip_covers_high_group_values);
    RUN_TEST(test_gallagher_encoder_roundtrip_preserves_all_fields);
    RUN_TEST(test_jablotron_encoder_roundtrip_uses_checksum_xor);
    RUN_TEST(test_additional_frames_repeat_without_decoder_lookahead);
    RUN_TEST(test_insta_fob_encoder_matches_momentum_transmit_layout);
    RUN_TEST(test_insta_fob_write_programs_all_configured_blocks);
    RUN_TEST(test_native_hid_ex_generic_alias_remains_accepted);
    RUN_TEST(test_em4100_variants_encoder_roundtrip);
    RUN_TEST(test_fdx_protocols_encoder_roundtrip);
    RUN_TEST(test_hid_protocols_encoder_roundtrip);
    RUN_TEST(test_additional_protocol_encoder_roundtrips);
    RUN_TEST(test_gproxii_rejects_bad_card_parity);
    RUN_TEST(test_nexwatch_rejects_bad_parity);
    RUN_TEST(test_em4100_rejects_bad_row_parity);
    RUN_TEST(test_h10301_rejects_bad_wiegand_parity);
    RUN_TEST(test_indala26_rejects_bad_second_preamble);
    RUN_TEST(test_awid_rejects_bad_group_parity);
    RUN_TEST(test_pyramid_rejects_bad_crc);
    RUN_TEST(test_paradox_rejects_invalid_manchester_pair);
    RUN_TEST(test_ioprox_rejects_bad_checksum);
    RUN_TEST(test_hidex_rejects_invalid_manchester_pair);
    RUN_TEST(test_viking_rejects_bad_xor_checksum);
    RUN_TEST(test_electra_rejects_bad_base_parity);
    RUN_TEST(test_gallagher_rejects_bad_crc);
    RUN_TEST(test_jablotron_rejects_bad_checksum);
    RUN_TEST(test_pac_stanley_rejects_bad_parity);
    RUN_TEST(test_securakey_rejects_nonzero_spacer);
    RUN_TEST(test_noralsy_rejects_bad_checksum);
    RUN_TEST(test_idteck_rejects_wrong_magic);
    RUN_TEST(test_keri_rejects_mismatched_repeated_payload);
    RUN_TEST(test_indala224_rejects_bad_second_preamble);
    RUN_TEST(test_insta_fob_rejects_wrong_magic);
    return UNITY_END();
}
