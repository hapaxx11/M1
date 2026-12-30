/* See COPYING.txt for license details. */

#ifndef NFC_SCANNER_H_
#define NFC_SCANNER_H_

#include <stdint.h>
#include <stdbool.h>
#include "rfal_nfc.h"

enum {
    NFC_SCANNER_ISO14443_3A = 1U << 0,
    NFC_SCANNER_ISO14443_4A = 1U << 1,
    NFC_SCANNER_MF_ULTRALIGHT = 1U << 2,
    NFC_SCANNER_MF_CLASSIC = 1U << 3,
    NFC_SCANNER_ISO14443_3B = 1U << 4,
    NFC_SCANNER_ISO14443_4B = 1U << 5,
    NFC_SCANNER_ISO15693_3 = 1U << 6,
    NFC_SCANNER_FELICA = 1U << 7,
    NFC_SCANNER_ST25TB = 1U << 8,
    NFC_SCANNER_MF_PLUS = 1U << 9,
    NFC_SCANNER_SLIX = 1U << 10,
    NFC_SCANNER_MF_DESFIRE = 1U << 11,
    NFC_SCANNER_NTAG4XX = 1U << 12,
    NFC_SCANNER_TYPE4_TAG = 1U << 13,
    NFC_SCANNER_EMV = 1U << 14,
};

uint16_t nfc_scanner_protocols(const rfalNfcDevice *dev);
uint16_t nfc_scanner_protocols_ex(const rfalNfcDevice *dev,
                                  const uint8_t *version, uint8_t version_len);
const char *nfc_scanner_protocol_name(uint16_t protocol);
uint16_t nfc_scanner_protocol_parent(uint16_t protocol);
bool nfc_scanner_apdu_success(const uint8_t *response, uint16_t length);

#endif
