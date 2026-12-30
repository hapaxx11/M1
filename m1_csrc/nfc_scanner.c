/* See COPYING.txt for license details. */

#include "nfc_scanner.h"

#include <stddef.h>
#include "nfc_poller_helpers.h"
#include "nfc_classify.h"
#include "nfc_slix.h"
#include "nfc_desfire.h"
#include "nfc_ntag.h"

uint16_t nfc_scanner_protocols(const rfalNfcDevice *dev)
{
    uint16_t protocols = 0U;
    if (dev == NULL)
        return 0U;
    switch (dev->type) {
    case RFAL_NFC_LISTEN_TYPE_NFCA:
        protocols = NFC_SCANNER_ISO14443_3A;
        if (dev->rfInterface == RFAL_NFC_INTERFACE_ISODEP)
            protocols |= NFC_SCANNER_ISO14443_4A;
        nfc_mfc_plus_info_t plus;
        const uint8_t *ats = (const uint8_t *)&dev->proto.isoDep.activation.A.Listener.ATS;
        if (nfc_mfc_plus_identify_card(dev->dev.nfca.selRes.sak,
                                       dev->dev.nfca.sensRes.anticollisionInfo, ats,
                                       dev->proto.isoDep.activation.A.Listener.ATSLen,
                                       NULL, 0U, &plus))
            protocols |= NFC_SCANNER_MF_PLUS;
        if (dev->dev.nfca.type == RFAL_NFCA_T2T)
            protocols |= NFC_SCANNER_MF_ULTRALIGHT;
        if (mfc_is_classic_sak(dev->dev.nfca.selRes.sak))
            protocols |= NFC_SCANNER_MF_CLASSIC;
        break;
    case RFAL_NFC_LISTEN_TYPE_NFCB:
        protocols = NFC_SCANNER_ISO14443_3B;
        if (dev->rfInterface == RFAL_NFC_INTERFACE_ISODEP)
            protocols |= NFC_SCANNER_ISO14443_4B;
        break;
    case RFAL_NFC_LISTEN_TYPE_NFCV:
        protocols = NFC_SCANNER_ISO15693_3;
        if (nfc_slix_type_name(dev->nfcid, dev->nfcidLen) != NULL)
            protocols |= NFC_SCANNER_SLIX;
        break;
    case RFAL_NFC_LISTEN_TYPE_NFCF:
        protocols = NFC_SCANNER_FELICA;
        break;
    case RFAL_NFC_LISTEN_TYPE_ST25TB:
        protocols = NFC_SCANNER_ST25TB;
        break;
    default:
        break;
    }
    return protocols;
}

uint16_t nfc_scanner_protocols_ex(const rfalNfcDevice *dev,
                                  const uint8_t *version, uint8_t version_len)
{
    uint16_t protocols = nfc_scanner_protocols(dev);
    if (dev && dev->type == RFAL_NFC_LISTEN_TYPE_NFCA &&
        dev->rfInterface == RFAL_NFC_INTERFACE_ISODEP && version) {
        if (ntag4xx_type_name(version, version_len)) {
            protocols |= NFC_SCANNER_NTAG4XX;
        } else {
            nfc_desfire_version_info_t parsed;
            if (nfc_desfire_version_parse(version, version_len, &parsed))
                protocols |= NFC_SCANNER_MF_DESFIRE;
        }
    }
    return protocols;
}

const char *nfc_scanner_protocol_name(uint16_t protocol)
{
    switch (protocol) {
    case NFC_SCANNER_ISO14443_3A: return "Iso14443_3a";
    case NFC_SCANNER_ISO14443_4A: return "Iso14443_4a";
    case NFC_SCANNER_MF_ULTRALIGHT: return "MfUltralight";
    case NFC_SCANNER_MF_CLASSIC: return "MfClassic";
    case NFC_SCANNER_ISO14443_3B: return "Iso14443_3b";
    case NFC_SCANNER_ISO14443_4B: return "Iso14443_4b";
    case NFC_SCANNER_ISO15693_3: return "Iso15693_3";
    case NFC_SCANNER_FELICA: return "Felica";
    case NFC_SCANNER_ST25TB: return "St25tb";
    case NFC_SCANNER_MF_PLUS: return "MfPlus";
    case NFC_SCANNER_SLIX: return "Slix";
    case NFC_SCANNER_MF_DESFIRE: return "MfDesfire";
    case NFC_SCANNER_NTAG4XX: return "Ntag4xx";
    case NFC_SCANNER_TYPE4_TAG: return "Type4Tag";
    case NFC_SCANNER_EMV: return "Emv";
    default: return NULL;
    }
}

uint16_t nfc_scanner_protocol_parent(uint16_t protocol)
{
    if (protocol == NFC_SCANNER_MF_PLUS || protocol == NFC_SCANNER_MF_DESFIRE ||
        protocol == NFC_SCANNER_NTAG4XX || protocol == NFC_SCANNER_TYPE4_TAG ||
        protocol == NFC_SCANNER_EMV)
        return NFC_SCANNER_ISO14443_4A;
    if (protocol == NFC_SCANNER_ISO14443_4A || protocol == NFC_SCANNER_MF_ULTRALIGHT ||
        protocol == NFC_SCANNER_MF_CLASSIC)
        return NFC_SCANNER_ISO14443_3A;
    if (protocol == NFC_SCANNER_ISO14443_4B)
        return NFC_SCANNER_ISO14443_3B;
    if (protocol == NFC_SCANNER_SLIX)
        return NFC_SCANNER_ISO15693_3;
    return 0U;
}

bool nfc_scanner_apdu_success(const uint8_t *response, uint16_t length)
{
    return response && length >= 2U && response[length - 2U] == 0x90U &&
           response[length - 1U] == 0x00U;
}
