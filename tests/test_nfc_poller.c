/*
 * Host-side unit tests for NFC poller pure-logic helpers.
 *
 * Tests mfc_is_classic_sak() — the SAK-to-MIFARE-Classic classifier used by
 * nfc_poller_is_classic_sak() in production.
 *
 * Compiles the production nfc_poller_helpers.c directly so there is a single
 * source of truth for the function under test.
 */

#include "unity.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Production function under test — provided by nfc_poller_helpers.c */
#include "nfc_poller_helpers.h"

void setUp(void) { }
void tearDown(void) { }

/* --- Positive cases: all known Classic SAK values --- */

void test_apdu_copy_rejects_oversized_response_before_writing(void)
{
    uint8_t destination[8];
    uint8_t source[16];
    memset(destination, 0xA5, sizeof(destination));
    memset(source, 0x5A, sizeof(source));
    TEST_ASSERT_FALSE(nfc_copy_bounded(destination, sizeof(destination), source, sizeof(source)));
    TEST_ASSERT_EQUAL_HEX8(0xA5, destination[0]);
    TEST_ASSERT_TRUE(nfc_copy_bounded(destination, sizeof(destination), source, 8));
    TEST_ASSERT_EQUAL_HEX8(0x5A, destination[7]);
    TEST_ASSERT_FALSE(nfc_copy_bounded(NULL, 8, source, 1));
}

void test_classic_1k_tnp3xxx(void)
{
    TEST_ASSERT_TRUE(mfc_is_classic_sak(0x01));
}

void test_classic_1k(void)
{
    TEST_ASSERT_TRUE(mfc_is_classic_sak(0x08));
}

void test_mifare_mini(void)
{
    TEST_ASSERT_TRUE(mfc_is_classic_sak(0x09));
}

void test_plus_2k_sl2(void)
{
    TEST_ASSERT_TRUE(mfc_is_classic_sak(0x10));
}

void test_plus_4k_sl2(void)
{
    TEST_ASSERT_TRUE(mfc_is_classic_sak(0x11));
}

void test_classic_4k(void)
{
    TEST_ASSERT_TRUE(mfc_is_classic_sak(0x18));
}

void test_classic_2k(void)
{
    TEST_ASSERT_TRUE(mfc_is_classic_sak(0x19));
}

void test_classic_ev1_1k(void)
{
    TEST_ASSERT_TRUE(mfc_is_classic_sak(0x28));
}

void test_classic_ev1_4k(void)
{
    TEST_ASSERT_TRUE(mfc_is_classic_sak(0x38));
}

/* --- Negative cases: SAK values that are NOT Classic --- */

void test_ultralight_t2t(void)
{
    TEST_ASSERT_FALSE(mfc_is_classic_sak(0x00));
}

void test_type4_desfire(void)
{
    TEST_ASSERT_FALSE(mfc_is_classic_sak(0x20));
}

void test_random_value_0xff(void)
{
    TEST_ASSERT_FALSE(mfc_is_classic_sak(0xFF));
}

void test_random_value_0x04(void)
{
    TEST_ASSERT_FALSE(mfc_is_classic_sak(0x04));
}

void test_random_value_0x44(void)
{
    TEST_ASSERT_FALSE(mfc_is_classic_sak(0x44));
}

/* --- Boundary: all 256 SAK values produce correct result --- */

void test_exhaustive_sak_range(void)
{
    const uint8_t classic_saks[] = {0x01, 0x08, 0x09, 0x10, 0x11, 0x18, 0x19, 0x28, 0x38};
    const size_t  num_classic    = sizeof(classic_saks) / sizeof(classic_saks[0]);

    for (unsigned sak = 0; sak <= 0xFF; sak++) {
        bool expected = false;
        for (size_t i = 0; i < num_classic; i++) {
            if (classic_saks[i] == (uint8_t)sak) {
                expected = true;
                break;
            }
        }
        char msg[64];
        snprintf(msg, sizeof(msg), "SAK 0x%02X", sak);
        TEST_ASSERT_EQUAL_MESSAGE(expected, mfc_is_classic_sak((uint8_t)sak), msg);
    }
}

void test_nfcv_system_info_with_dsfid_and_afi(void)
{
    uint8_t response[15] = {0};
    response[1] = 0x07;
    response[12] = 63;
    response[13] = 0xE3;
    nfcv_memory_info_t info;
    TEST_ASSERT_TRUE(nfcv_parse_system_information(response, sizeof(response), &info));
    TEST_ASSERT_EQUAL_UINT16(64, info.block_count);
    TEST_ASSERT_EQUAL_UINT8(4, info.block_size);
}

void test_nfcv_system_info_rejects_missing_or_short_memory_info(void)
{
    uint8_t response[12] = {0};
    nfcv_memory_info_t info;
    response[1] = 0x03;
    TEST_ASSERT_FALSE(nfcv_parse_system_information(response, sizeof(response), &info));
    response[1] = 0x04;
    TEST_ASSERT_FALSE(nfcv_parse_system_information(response, 11, &info));
    response[0] = 0x01;
    TEST_ASSERT_FALSE(nfcv_parse_system_information(response, sizeof(response), &info));
}

void test_nfcv_system_info_captures_optional_fields(void)
{
    uint8_t response[15] = {0};
    response[1] = 0x0F;
    response[10] = 0x12;
    response[11] = 0x34;
    response[12] = 63;
    response[13] = 0xE3;
    response[14] = 0x56;
    nfcv_memory_info_t info;
    TEST_ASSERT_TRUE(nfcv_parse_system_information(response, sizeof(response), &info));
    TEST_ASSERT_EQUAL_HEX8(0x0F, info.flags);
    TEST_ASSERT_EQUAL_HEX8(0x12, info.dsfid);
    TEST_ASSERT_EQUAL_HEX8(0x34, info.afi);
    TEST_ASSERT_EQUAL_HEX8(0x56, info.ic_ref);
    TEST_ASSERT_EQUAL_UINT16(64, info.block_count);
    TEST_ASSERT_EQUAL_UINT8(4, info.block_size);
}

void test_nfcv_security_status_is_exact_and_bounded(void)
{
    uint8_t response[] = {0, 0x00, 0x01, 0x00, 0x01};
    uint8_t security[4];
    TEST_ASSERT_TRUE(nfcv_parse_security_status(response, sizeof(response), 4, security));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(response + 1, security, sizeof(security));
    TEST_ASSERT_FALSE(nfcv_parse_security_status(response, sizeof(response), 3, security));
    TEST_ASSERT_FALSE(nfcv_parse_security_status(response, sizeof(response), 0, security));
    TEST_ASSERT_FALSE(nfcv_parse_security_status(NULL, sizeof(response), 4, security));
    TEST_ASSERT_FALSE(nfcv_parse_security_status(response, sizeof(response), 4, NULL));
    response[0] = 1;
    TEST_ASSERT_FALSE(nfcv_parse_security_status(response, sizeof(response), 4, security));
}

void test_emv_tlv_reads_nested_and_long_form_fields(void)
{
    const uint8_t response[] = {0x6F, 0x07, 0xA5, 0x05, 0x4F, 0x03, 0x01, 0x02, 0x03};
    nfc_emv_tlv_t tlv;
    uint16_t offset = 0;
    TEST_ASSERT_TRUE(nfc_emv_tlv_next(response, sizeof(response), &offset, &tlv));
    TEST_ASSERT_EQUAL_HEX16(0x6F, tlv.tag);
    TEST_ASSERT_TRUE(tlv.constructed);
    TEST_ASSERT_EQUAL_UINT16(7, tlv.value_len);
    TEST_ASSERT_EQUAL_UINT16(sizeof(response), offset);

    offset = 0;
    TEST_ASSERT_TRUE(nfc_emv_tlv_next(tlv.value, tlv.value_len, &offset, &tlv));
    TEST_ASSERT_EQUAL_HEX16(0xA5, tlv.tag);
    TEST_ASSERT_TRUE(tlv.constructed);
    offset = 0;
    TEST_ASSERT_TRUE(nfc_emv_tlv_next(tlv.value, tlv.value_len, &offset, &tlv));
    TEST_ASSERT_EQUAL_HEX16(0x4F, tlv.tag);
    TEST_ASSERT_FALSE(tlv.constructed);
    const uint8_t aid[] = {1, 2, 3};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(aid, tlv.value, sizeof(aid));

    const uint8_t long_short[] = {0x5A, 0x81, 0x02, 0xAA, 0xBB};
    offset = 0;
    TEST_ASSERT_TRUE(nfc_emv_tlv_next(long_short, sizeof(long_short), &offset, &tlv));
    TEST_ASSERT_EQUAL_UINT16(2, tlv.value_len);
    TEST_ASSERT_EQUAL_HEX8(0xAA, tlv.value[0]);

    uint8_t long_word[260] = {0x5A, 0x82, 0x01, 0x00};
    offset = 0;
    TEST_ASSERT_TRUE(nfc_emv_tlv_next(long_word, sizeof(long_word), &offset, &tlv));
    TEST_ASSERT_EQUAL_UINT16(256, tlv.value_len);
    TEST_ASSERT_EQUAL_UINT16(sizeof(long_word), offset);
}

void test_emv_tlv_rejects_malformed_fields_without_advancing(void)
{
    static const uint8_t truncated_tag[] = {0x9F};
    static const uint8_t unsupported_tag[] = {0x9F, 0x81, 0x00};
    static const uint8_t indefinite[] = {0x5A, 0x80, 0x00};
    static const uint8_t truncated_length[] = {0x5A, 0x82, 0x01};
    static const uint8_t truncated_value[] = {0x5A, 0x02, 0xAA};
    static const uint8_t padding[] = {0x00, 0x00};
    const uint8_t *cases[] = {
        truncated_tag, unsupported_tag, indefinite, truncated_length, truncated_value, padding,
    };
    const uint16_t lengths[] = {
        sizeof(truncated_tag), sizeof(unsupported_tag), sizeof(indefinite),
        sizeof(truncated_length), sizeof(truncated_value), sizeof(padding),
    };
    for (uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        nfc_emv_tlv_t tlv;
        uint16_t offset = 0;
        TEST_ASSERT_FALSE(nfc_emv_tlv_next(cases[i], lengths[i], &offset, &tlv));
        TEST_ASSERT_EQUAL_UINT16(0, offset);
    }
    nfc_emv_tlv_t tlv;
    uint16_t offset = 0;
    TEST_ASSERT_FALSE(nfc_emv_tlv_next(NULL, 0, &offset, &tlv));
    TEST_ASSERT_FALSE(nfc_emv_tlv_next(padding, sizeof(padding), NULL, &tlv));
    TEST_ASSERT_FALSE(nfc_emv_tlv_next(padding, sizeof(padding), &offset, NULL));
}

void test_emv_track2_extracts_packed_pan_and_expiration(void)
{
    const uint8_t track[] = {0x12, 0x34, 0x56, 0x78, 0x90,
                             0x12, 0x34, 0x56, 0xD2, 0x51, 0x23};
    const uint8_t expected_pan[] = {0x12, 0x34, 0x56, 0x78, 0x90, 0x12, 0x34, 0x56};
    uint8_t pan[10];
    uint8_t pan_len = 0;
    uint8_t year = 0;
    uint8_t month = 0;
    TEST_ASSERT_TRUE(nfc_emv_track2_parse(track, sizeof(track), pan, &pan_len, &year, &month));
    TEST_ASSERT_EQUAL_UINT8(8, pan_len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_pan, pan, sizeof(expected_pan));
    TEST_ASSERT_EQUAL_HEX8(0x25, year);
    TEST_ASSERT_EQUAL_HEX8(0x12, month);
}

void test_emv_track2_pads_odd_pan_and_rejects_bad_tracks(void)
{
    const uint8_t odd[] = {0x12, 0x34, 0x56, 0x78, 0x90,
                           0x12, 0x34, 0x5D, 0x25, 0x12};
    uint8_t pan[10];
    uint8_t pan_len;
    uint8_t year;
    uint8_t month;
    TEST_ASSERT_TRUE(nfc_emv_track2_parse(odd, sizeof(odd), pan, &pan_len, &year, &month));
    TEST_ASSERT_EQUAL_UINT8(8, pan_len);
    TEST_ASSERT_EQUAL_HEX8(0x5F, pan[7]);
    TEST_ASSERT_EQUAL_HEX8(0x25, year);
    TEST_ASSERT_EQUAL_HEX8(0x12, month);

    const uint8_t no_separator[] = {0x12, 0x34, 0x56};
    const uint8_t bad_month[] = {0x12, 0xD2, 0x50, 0x00};
    const uint8_t short_date[] = {0x12, 0xD2, 0x51};
    const uint8_t bad_digit[] = {0x1A, 0xD2, 0x51, 0x23};
    const uint8_t excess_pan[] = {
        0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0xD2, 0x51, 0x23,
    };
    TEST_ASSERT_FALSE(nfc_emv_track2_parse(no_separator, sizeof(no_separator),
                                           pan, &pan_len, &year, &month));
    TEST_ASSERT_FALSE(nfc_emv_track2_parse(bad_month, sizeof(bad_month),
                                           pan, &pan_len, &year, &month));
    TEST_ASSERT_FALSE(nfc_emv_track2_parse(short_date, sizeof(short_date),
                                           pan, &pan_len, &year, &month));
    TEST_ASSERT_FALSE(nfc_emv_track2_parse(bad_digit, sizeof(bad_digit),
                                           pan, &pan_len, &year, &month));
    TEST_ASSERT_FALSE(nfc_emv_track2_parse(excess_pan, sizeof(excess_pan),
                                           pan, &pan_len, &year, &month));
    TEST_ASSERT_FALSE(nfc_emv_track2_parse(NULL, 0, pan, &pan_len, &year, &month));
}

void test_emv_pdol_substitutes_momentum_values_and_builds_gpo(void)
{
    const uint8_t pdol[] = {
        0x9F, 0x02, 0x06, 0x9F, 0x1A, 0x02, 0x9F, 0x37, 0x04,
        0x95, 0x05, 0x9C, 0x01, 0x5F, 0x2A, 0x02, 0x8F, 0x03,
    };
    const uint8_t expected[] = {
        0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x01, 0x24,
        0x82, 0x3D, 0xDE, 0x7A, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x01, 0x24, 0x00, 0x00, 0x00,
    };
    uint8_t apdu[64];
    uint16_t apdu_len = 0;
    TEST_ASSERT_TRUE(nfc_emv_build_gpo(pdol, sizeof(pdol), apdu, sizeof(apdu), &apdu_len));
    TEST_ASSERT_EQUAL_UINT16(sizeof(expected) + 8U, apdu_len);
    const uint8_t header[] = {0x80, 0xA8, 0x00, 0x00, 0x19, 0x83, 0x17};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(header, apdu, sizeof(header));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, &apdu[7], sizeof(expected));
    TEST_ASSERT_EQUAL_HEX8(0x00, apdu[apdu_len - 1U]);
}

void test_emv_gpo_supports_empty_pdol_and_rejects_bad_input(void)
{
    uint8_t apdu[32];
    uint16_t apdu_len = 99;
    const uint8_t empty_gpo[] = {0x80, 0xA8, 0x00, 0x00, 0x02, 0x83, 0x00, 0x00};
    TEST_ASSERT_TRUE(nfc_emv_build_gpo(NULL, 0, apdu, sizeof(apdu), &apdu_len));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(empty_gpo, apdu, sizeof(empty_gpo));
    TEST_ASSERT_EQUAL_UINT16(sizeof(empty_gpo), apdu_len);

    const uint8_t known[] = {0x9F, 0x02, 0x06};
    TEST_ASSERT_TRUE(nfc_emv_build_gpo(known, sizeof(known), apdu, 14, &apdu_len));
    TEST_ASSERT_EQUAL_UINT16(14, apdu_len);
    TEST_ASSERT_FALSE(nfc_emv_build_gpo(known, sizeof(known), apdu, 13, &apdu_len));
    TEST_ASSERT_EQUAL_UINT16(0, apdu_len);

    apdu_len = 99;
    TEST_ASSERT_FALSE(nfc_emv_build_gpo(known, sizeof(known), apdu, 7, &apdu_len));
    TEST_ASSERT_EQUAL_UINT16(0, apdu_len);

    const uint8_t truncated_tag[] = {0x9F};
    const uint8_t missing_length[] = {0x9F, 0x5A};
    const uint8_t excessive_value[] = {0x9F, 0x5A, 0x02};
    const uint8_t long_length[] = {0x5A, 0x81};
    TEST_ASSERT_FALSE(nfc_emv_build_gpo(truncated_tag, sizeof(truncated_tag),
                                        apdu, sizeof(apdu), &apdu_len));
    TEST_ASSERT_FALSE(nfc_emv_build_gpo(missing_length, sizeof(missing_length),
                                        apdu, sizeof(apdu), &apdu_len));
    TEST_ASSERT_FALSE(nfc_emv_build_gpo(excessive_value, sizeof(excessive_value),
                                        apdu, sizeof(apdu), &apdu_len));
    TEST_ASSERT_FALSE(nfc_emv_build_gpo(long_length, sizeof(long_length),
                                        apdu, sizeof(apdu), &apdu_len));
    TEST_ASSERT_FALSE(nfc_emv_build_gpo(NULL, 1, apdu, sizeof(apdu), &apdu_len));
    TEST_ASSERT_FALSE(nfc_emv_build_gpo(NULL, 0, apdu, sizeof(apdu), NULL));
}

void test_emv_response_decodes_nested_ppse_application(void)
{
    const uint8_t response[] = {
        0x6F, 0x17, 0xA5, 0x15,
        0x4F, 0x04, 0xA0, 0x00, 0x00, 0x04,
        0x50, 0x04, 'T', 'E', 'S', 'T',
        0x87, 0x01, 0x01,
        0x9F, 0x38, 0x03, 0x9F, 0x02, 0x06,
        0x90, 0x00,
    };
    nfc_emv_application_t app;
    memset(&app, 0, sizeof(app));
    TEST_ASSERT_TRUE(nfc_emv_response_parse(response, sizeof(response), &app));
    TEST_ASSERT_EQUAL_UINT32(NFC_EMV_FIELD_AID | NFC_EMV_FIELD_LABEL |
                             NFC_EMV_FIELD_PRIORITY | NFC_EMV_FIELD_PDOL, app.present);
    TEST_ASSERT_EQUAL_UINT8(4, app.aid_len);
    const uint8_t aid[] = {0xA0, 0x00, 0x00, 0x04};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(aid, app.aid, sizeof(aid));
    TEST_ASSERT_EQUAL_STRING("TEST", app.application_label);
    TEST_ASSERT_EQUAL_UINT8(1, app.priority);
    TEST_ASSERT_EQUAL_UINT16(3, app.pdol_len);
    const uint8_t pdol[] = {0x9F, 0x02, 0x06};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(pdol, app.pdol, sizeof(pdol));
}

void test_emv_response_decodes_both_gpo_formats(void)
{
    const uint8_t format2[] = {
        0x77, 0x0A, 0x82, 0x02, 0x18, 0x00,
        0x94, 0x04, 0x08, 0x01, 0x01, 0x00, 0x90, 0x00,
    };
    nfc_emv_application_t app;
    memset(&app, 0, sizeof(app));
    TEST_ASSERT_TRUE(nfc_emv_response_parse(format2, sizeof(format2), &app));
    TEST_ASSERT_EQUAL_HEX8(0x18, app.application_interchange_profile[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, app.application_interchange_profile[1]);
    TEST_ASSERT_EQUAL_UINT16(4, app.afl_len);
    const uint8_t afl[] = {0x08, 0x01, 0x01, 0x00};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(afl, app.afl, sizeof(afl));
    TEST_ASSERT_TRUE(app.present & NFC_EMV_FIELD_AIP);
    TEST_ASSERT_TRUE(app.present & NFC_EMV_FIELD_AFL);

    const uint8_t format1[] = {
        0x80, 0x06, 0x18, 0x00, 0x08, 0x01, 0x01, 0x00, 0x90, 0x00,
    };
    memset(&app, 0, sizeof(app));
    TEST_ASSERT_TRUE(nfc_emv_response_parse(format1, sizeof(format1), &app));
    TEST_ASSERT_EQUAL_UINT16(4, app.afl_len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(afl, app.afl, sizeof(afl));
}

void test_emv_response_decodes_records_and_track2(void)
{
    const uint8_t record[] = {
        0x5A, 0x08, 0x12, 0x34, 0x56, 0x78, 0x90, 0x12, 0x34, 0x56,
        0x5F, 0x24, 0x03, 0x25, 0x12, 0x31,
        0x5F, 0x25, 0x03, 0x20, 0x01, 0x02,
        0x5F, 0x20, 0x06, 'T', 'E', 'S', 'T', ' ', 'O',
        0x5F, 0x28, 0x02, 0x01, 0x24,
        0x9F, 0x42, 0x02, 0x03, 0x52,
        0x9F, 0x17, 0x01, 0x02,
        0x9F, 0x36, 0x02, 0x01, 0x02,
        0x9F, 0x13, 0x02, 0x00, 0x08,
        0x9F, 0x4D, 0x02, 0x0A, 0x03,
        0x90, 0x00,
    };
    nfc_emv_application_t app;
    memset(&app, 0, sizeof(app));
    TEST_ASSERT_TRUE(nfc_emv_response_parse(record, sizeof(record), &app));
    TEST_ASSERT_EQUAL_UINT8(8, app.pan_len);
    TEST_ASSERT_EQUAL_HEX8(0x25, app.expiration_year);
    TEST_ASSERT_EQUAL_HEX8(0x12, app.expiration_month);
    TEST_ASSERT_EQUAL_HEX8(0x31, app.expiration_day);
    TEST_ASSERT_EQUAL_HEX8(0x20, app.effective_year);
    TEST_ASSERT_EQUAL_STRING("TEST", app.cardholder_name);
    TEST_ASSERT_EQUAL_HEX16(0x0124, app.country_code);
    TEST_ASSERT_EQUAL_HEX16(0x0352, app.currency_code);
    TEST_ASSERT_EQUAL_UINT8(2, app.pin_try_counter);
    TEST_ASSERT_EQUAL_HEX16(0x0102, app.transaction_counter);
    TEST_ASSERT_EQUAL_HEX16(8, app.last_online_atc);
    TEST_ASSERT_EQUAL_UINT8(10, app.log_sfi);
    TEST_ASSERT_EQUAL_UINT8(3, app.log_records);

    const uint8_t track_record[] = {
        0x57, 0x0B, 0x12, 0x34, 0x56, 0x78, 0x90,
        0x12, 0x34, 0x56, 0xD2, 0x51, 0x23, 0x90, 0x00,
    };
    memset(&app, 0, sizeof(app));
    TEST_ASSERT_TRUE(nfc_emv_response_parse(track_record, sizeof(track_record), &app));
    TEST_ASSERT_EQUAL_UINT8(8, app.pan_len);
    TEST_ASSERT_EQUAL_HEX8(0x25, app.expiration_year);
    TEST_ASSERT_EQUAL_HEX8(0x12, app.expiration_month);
    TEST_ASSERT_TRUE(app.present & NFC_EMV_FIELD_PAN);
}

void test_emv_response_rejects_bad_status_and_field_lengths(void)
{
    nfc_emv_application_t app;
    memset(&app, 0, sizeof(app));
    const uint8_t no_status[] = {0x4F, 0x01, 0x01};
    const uint8_t error_status[] = {0x6A, 0x82};
    uint8_t excess_aid[22] = {0x4F, 0x11};
    excess_aid[20] = 0x90;
    excess_aid[21] = 0x00;
    const uint8_t bad_aip[] = {0x82, 0x01, 0x00, 0x90, 0x00};
    const uint8_t bad_afl[] = {0x94, 0x03, 0x08, 0x01, 0x01, 0x90, 0x00};
    const uint8_t bad_track[] = {0x57, 0x02, 0x12, 0x34, 0x90, 0x00};
    TEST_ASSERT_FALSE(nfc_emv_response_parse(no_status, sizeof(no_status), &app));
    TEST_ASSERT_FALSE(nfc_emv_response_parse(error_status, sizeof(error_status), &app));
    TEST_ASSERT_FALSE(nfc_emv_response_parse(excess_aid, sizeof(excess_aid), &app));
    TEST_ASSERT_FALSE(nfc_emv_response_parse(bad_aip, sizeof(bad_aip), &app));
    TEST_ASSERT_FALSE(nfc_emv_response_parse(bad_afl, sizeof(bad_afl), &app));
    TEST_ASSERT_FALSE(nfc_emv_response_parse(bad_track, sizeof(bad_track), &app));
    TEST_ASSERT_FALSE(nfc_emv_response_parse(NULL, 0, &app));
    TEST_ASSERT_FALSE(nfc_emv_response_parse(error_status, sizeof(error_status), NULL));
}

void test_emv_pan_format_decodes_bcd_and_checks_bounds(void)
{
    const uint8_t even[] = {0x12, 0x34, 0x56, 0x78, 0x90, 0x12, 0x34, 0x56};
    const uint8_t odd[] = {0x12, 0x34, 0x5F};
    char text[20];
    TEST_ASSERT_TRUE(nfc_emv_format_pan(even, sizeof(even), text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("1234567890123456", text);
    TEST_ASSERT_TRUE(nfc_emv_format_pan(odd, sizeof(odd), text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("12345", text);
    TEST_ASSERT_FALSE(nfc_emv_format_pan(even, sizeof(even), text, 16));
    TEST_ASSERT_FALSE(nfc_emv_format_pan(even, 0, text, sizeof(text)));
    const uint8_t invalid[] = {0x1A};
    TEST_ASSERT_FALSE(nfc_emv_format_pan(invalid, sizeof(invalid), text, sizeof(text)));
    TEST_ASSERT_FALSE(nfc_emv_format_pan(NULL, 1, text, sizeof(text)));
    TEST_ASSERT_FALSE(nfc_emv_format_pan(even, sizeof(even), NULL, 0));
}

void test_emv_transaction_log_decode_is_bounded(void)
{
    const uint8_t format[] = {
        0x9F, 0x36, 0x02, 0x9F, 0x02, 0x06, 0x9F, 0x1A, 0x02,
        0x5F, 0x2A, 0x02, 0x9A, 0x03, 0x9F, 0x21, 0x03, 0x8F, 0x02,
    };
    const uint8_t record[] = {
        0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00,
        0x01, 0x24, 0x03, 0x52, 0x25, 0x12, 0x31, 0x12, 0x34, 0x56,
        0xAA, 0xBB,
    };
    nfc_emv_transaction_t transaction;
    TEST_ASSERT_TRUE(nfc_emv_log_decode(record, sizeof(record), format, sizeof(format),
                                        &transaction));
    TEST_ASSERT_EQUAL_HEX16(0x0102, transaction.atc);
    TEST_ASSERT_EQUAL_UINT64(1000, transaction.amount);
    TEST_ASSERT_EQUAL_HEX16(0x0124, transaction.country);
    TEST_ASSERT_EQUAL_HEX16(0x0352, transaction.currency);
    TEST_ASSERT_EQUAL_HEX32(0x251231, transaction.date);
    TEST_ASSERT_EQUAL_HEX32(0x123456, transaction.time);
    TEST_ASSERT_EQUAL_UINT8(0x3F, transaction.fields);
    TEST_ASSERT_FALSE(nfc_emv_log_decode(record, sizeof(record) - 1U, format,
                                         sizeof(format), &transaction));
    uint8_t invalid_amount[sizeof(record)];
    memcpy(invalid_amount, record, sizeof(record));
    invalid_amount[2] = 0xFA;
    TEST_ASSERT_FALSE(nfc_emv_log_decode(invalid_amount, sizeof(invalid_amount), format,
                                         sizeof(format), &transaction));
    const uint8_t bad_atc_format[] = {0x9F, 0x36, 0x01};
    TEST_ASSERT_FALSE(nfc_emv_log_decode(record, sizeof(record), bad_atc_format,
                                         sizeof(bad_atc_format), &transaction));
    TEST_ASSERT_FALSE(nfc_emv_log_decode(NULL, 0, format, sizeof(format), &transaction));
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_apdu_copy_rejects_oversized_response_before_writing);

    /* Positive cases */
    RUN_TEST(test_classic_1k_tnp3xxx);
    RUN_TEST(test_classic_1k);
    RUN_TEST(test_mifare_mini);
    RUN_TEST(test_plus_2k_sl2);
    RUN_TEST(test_plus_4k_sl2);
    RUN_TEST(test_classic_4k);
    RUN_TEST(test_classic_2k);
    RUN_TEST(test_classic_ev1_1k);
    RUN_TEST(test_classic_ev1_4k);

    /* Negative cases */
    RUN_TEST(test_ultralight_t2t);
    RUN_TEST(test_type4_desfire);
    RUN_TEST(test_random_value_0xff);
    RUN_TEST(test_random_value_0x04);
    RUN_TEST(test_random_value_0x44);

    /* Exhaustive */
    RUN_TEST(test_exhaustive_sak_range);
    RUN_TEST(test_nfcv_system_info_with_dsfid_and_afi);
    RUN_TEST(test_nfcv_system_info_rejects_missing_or_short_memory_info);
    RUN_TEST(test_nfcv_system_info_captures_optional_fields);
    RUN_TEST(test_nfcv_security_status_is_exact_and_bounded);
    RUN_TEST(test_emv_tlv_reads_nested_and_long_form_fields);
    RUN_TEST(test_emv_tlv_rejects_malformed_fields_without_advancing);
    RUN_TEST(test_emv_track2_extracts_packed_pan_and_expiration);
    RUN_TEST(test_emv_track2_pads_odd_pan_and_rejects_bad_tracks);
    RUN_TEST(test_emv_pdol_substitutes_momentum_values_and_builds_gpo);
    RUN_TEST(test_emv_gpo_supports_empty_pdol_and_rejects_bad_input);
    RUN_TEST(test_emv_response_decodes_nested_ppse_application);
    RUN_TEST(test_emv_response_decodes_both_gpo_formats);
    RUN_TEST(test_emv_response_decodes_records_and_track2);
    RUN_TEST(test_emv_response_rejects_bad_status_and_field_lengths);
    RUN_TEST(test_emv_pan_format_decodes_bcd_and_checks_bounds);
    RUN_TEST(test_emv_transaction_log_decode_is_bounded);

    return UNITY_END();
}
