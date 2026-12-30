/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_scanner.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

void test_scanner_identifies_nfca_variants(void)
{
    rfalNfcDevice dev = {.type = 0xFF};
    TEST_ASSERT_EQUAL_UINT16(0U, nfc_scanner_protocols(NULL));
    TEST_ASSERT_EQUAL_UINT16(0U, nfc_scanner_protocols(&dev));

    dev.type = RFAL_NFC_LISTEN_TYPE_NFCA;
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_3A, nfc_scanner_protocols(&dev));
    dev.rfInterface = RFAL_NFC_INTERFACE_ISODEP;
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_3A | NFC_SCANNER_ISO14443_4A,
                             nfc_scanner_protocols(&dev));
    dev.dev.nfca.type = RFAL_NFCA_T2T;
    TEST_ASSERT_TRUE(nfc_scanner_protocols(&dev) & NFC_SCANNER_MF_ULTRALIGHT);
    dev.dev.nfca.selRes.sak = 0x08;
    TEST_ASSERT_TRUE(nfc_scanner_protocols(&dev) & NFC_SCANNER_MF_CLASSIC);
}

void test_scanner_identifies_other_base_technologies(void)
{
    rfalNfcDevice dev = {0};
    dev.type = RFAL_NFC_LISTEN_TYPE_NFCB;
    dev.rfInterface = RFAL_NFC_INTERFACE_ISODEP;
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_3B | NFC_SCANNER_ISO14443_4B,
                             nfc_scanner_protocols(&dev));
    dev.type = RFAL_NFC_LISTEN_TYPE_NFCV;
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO15693_3, nfc_scanner_protocols(&dev));
    dev.type = RFAL_NFC_LISTEN_TYPE_NFCF;
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_FELICA, nfc_scanner_protocols(&dev));
    dev.type = RFAL_NFC_LISTEN_TYPE_ST25TB;
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ST25TB, nfc_scanner_protocols(&dev));
}

void test_scanner_identifies_plus_from_ats_and_slix_from_uid(void)
{
    rfalNfcDevice dev = {.type = RFAL_NFC_LISTEN_TYPE_NFCA};
    const uint8_t ats[] = {0x0C, 0x70, 0x00, 0x00, 0x00,
                           0xC1, 0x05, 0x2F, 0x2F, 0x01, 0xBC, 0xD6};
    dev.dev.nfca.selRes.sak = 0x08;
    dev.dev.nfca.sensRes.anticollisionInfo = 0x04;
    memcpy(dev.proto.isoDep.activation.A.Listener.ATS, ats, sizeof(ats));
    dev.proto.isoDep.activation.A.Listener.ATSLen = sizeof(ats);
    TEST_ASSERT_TRUE(nfc_scanner_protocols(&dev) & NFC_SCANNER_MF_PLUS);

    dev.proto.isoDep.activation.A.Listener.ATSLen = 0U;
    dev.dev.nfca.selRes.sak = 0x10;
    TEST_ASSERT_TRUE(nfc_scanner_protocols(&dev) & NFC_SCANNER_MF_PLUS);

    const uint8_t slix_uid[] = {0xE0, 0x04, 0x01, 0x10, 0, 0, 0, 0};
    dev.type = RFAL_NFC_LISTEN_TYPE_NFCV;
    dev.nfcid = slix_uid;
    dev.nfcidLen = sizeof(slix_uid);
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO15693_3 | NFC_SCANNER_SLIX,
                             nfc_scanner_protocols(&dev));
}

void test_scanner_version_probe_distinguishes_desfire_and_ntag4xx(void)
{
    rfalNfcDevice dev = {
        .type = RFAL_NFC_LISTEN_TYPE_NFCA,
        .rfInterface = RFAL_NFC_INTERFACE_ISODEP,
    };
    uint8_t version[29] = {0};
    uint16_t base = NFC_SCANNER_ISO14443_3A | NFC_SCANNER_ISO14443_4A;
    TEST_ASSERT_EQUAL_UINT16(base | NFC_SCANNER_MF_DESFIRE,
                             nfc_scanner_protocols_ex(&dev, version, 28));

    version[0] = 0x04;
    version[1] = 0x04;
    version[2] = 0x02;
    version[3] = 0x30;
    uint16_t protocols = nfc_scanner_protocols_ex(&dev, version, 28);
    TEST_ASSERT_TRUE(protocols & NFC_SCANNER_NTAG4XX);
    TEST_ASSERT_FALSE(protocols & NFC_SCANNER_MF_DESFIRE);
    TEST_ASSERT_EQUAL_UINT16(base,
                             nfc_scanner_protocols_ex(&dev, version, 27));
    TEST_ASSERT_EQUAL_UINT16(base, nfc_scanner_protocols(&dev));
}

void test_scanner_apdu_success_requires_exact_sw1_sw2(void)
{
    const uint8_t selected[] = {0x70, 0x00, 0x90, 0x00};
    TEST_ASSERT_TRUE(nfc_scanner_apdu_success(selected, sizeof(selected)));
    TEST_ASSERT_TRUE(nfc_scanner_apdu_success(selected + 2, 2));
    TEST_ASSERT_FALSE(nfc_scanner_apdu_success(selected, 1));
    TEST_ASSERT_FALSE(nfc_scanner_apdu_success(NULL, 2));
    const uint8_t failed[] = {0x6A, 0x82};
    TEST_ASSERT_FALSE(nfc_scanner_apdu_success(failed, sizeof(failed)));
}

void test_scanner_names_and_hierarchy_match_momentum(void)
{
    TEST_ASSERT_EQUAL_STRING("Iso14443_3a", nfc_scanner_protocol_name(NFC_SCANNER_ISO14443_3A));
    TEST_ASSERT_EQUAL_STRING("Iso14443_4a", nfc_scanner_protocol_name(NFC_SCANNER_ISO14443_4A));
    TEST_ASSERT_EQUAL_STRING("MfUltralight", nfc_scanner_protocol_name(NFC_SCANNER_MF_ULTRALIGHT));
    TEST_ASSERT_EQUAL_STRING("MfClassic", nfc_scanner_protocol_name(NFC_SCANNER_MF_CLASSIC));
    TEST_ASSERT_EQUAL_STRING("Iso14443_3b", nfc_scanner_protocol_name(NFC_SCANNER_ISO14443_3B));
    TEST_ASSERT_EQUAL_STRING("Iso14443_4b", nfc_scanner_protocol_name(NFC_SCANNER_ISO14443_4B));
    TEST_ASSERT_EQUAL_STRING("Iso15693_3", nfc_scanner_protocol_name(NFC_SCANNER_ISO15693_3));
    TEST_ASSERT_EQUAL_STRING("Felica", nfc_scanner_protocol_name(NFC_SCANNER_FELICA));
    TEST_ASSERT_EQUAL_STRING("St25tb", nfc_scanner_protocol_name(NFC_SCANNER_ST25TB));
    TEST_ASSERT_EQUAL_STRING("MfPlus", nfc_scanner_protocol_name(NFC_SCANNER_MF_PLUS));
    TEST_ASSERT_EQUAL_STRING("Slix", nfc_scanner_protocol_name(NFC_SCANNER_SLIX));
    TEST_ASSERT_EQUAL_STRING("MfDesfire", nfc_scanner_protocol_name(NFC_SCANNER_MF_DESFIRE));
    TEST_ASSERT_EQUAL_STRING("Ntag4xx", nfc_scanner_protocol_name(NFC_SCANNER_NTAG4XX));
    TEST_ASSERT_EQUAL_STRING("Type4Tag", nfc_scanner_protocol_name(NFC_SCANNER_TYPE4_TAG));
    TEST_ASSERT_EQUAL_STRING("Emv", nfc_scanner_protocol_name(NFC_SCANNER_EMV));
    TEST_ASSERT_NULL(nfc_scanner_protocol_name(0U));
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_3A,
                             nfc_scanner_protocol_parent(NFC_SCANNER_MF_CLASSIC));
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_3A,
                             nfc_scanner_protocol_parent(NFC_SCANNER_ISO14443_4A));
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_3B,
                             nfc_scanner_protocol_parent(NFC_SCANNER_ISO14443_4B));
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_4A,
                             nfc_scanner_protocol_parent(NFC_SCANNER_MF_PLUS));
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO15693_3,
                             nfc_scanner_protocol_parent(NFC_SCANNER_SLIX));
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_4A,
                             nfc_scanner_protocol_parent(NFC_SCANNER_MF_DESFIRE));
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_4A,
                             nfc_scanner_protocol_parent(NFC_SCANNER_NTAG4XX));
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_4A,
                             nfc_scanner_protocol_parent(NFC_SCANNER_TYPE4_TAG));
    TEST_ASSERT_EQUAL_UINT16(NFC_SCANNER_ISO14443_4A,
                             nfc_scanner_protocol_parent(NFC_SCANNER_EMV));
    TEST_ASSERT_EQUAL_UINT16(0U, nfc_scanner_protocol_parent(NFC_SCANNER_ISO15693_3));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_scanner_identifies_nfca_variants);
    RUN_TEST(test_scanner_identifies_other_base_technologies);
    RUN_TEST(test_scanner_identifies_plus_from_ats_and_slix_from_uid);
    RUN_TEST(test_scanner_version_probe_distinguishes_desfire_and_ntag4xx);
    RUN_TEST(test_scanner_apdu_success_requires_exact_sw1_sw2);
    RUN_TEST(test_scanner_names_and_hierarchy_match_momentum);
    return UNITY_END();
}
