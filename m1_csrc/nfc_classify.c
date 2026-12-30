/* See COPYING.txt for license details. */

/**
 * @file   nfc_classify.c
 * @brief  Pure-logic NFC-A device classification.
 *
 * Extracted from nfc_ctx.c (Phase B blocker removal).
 * Zero HAL/RTOS/display deps — fully testable on the host.
 */

#include "nfc_classify.h"
#include <string.h>

/* =========================================================================
 * nfc_classify_family  (was nfc_classify_family_from_nfca in nfc_ctx.c)
 * =========================================================================*/

uint8_t nfc_classify_family(uint8_t sak, const uint8_t atqa[2])
{
    switch (sak) {
    case 0x01:
    case 0x08:
    case 0x09:
    case 0x10:
    case 0x11:
    case 0x18:
    case 0x19:
    case 0x28:
    case 0x38:
        return NFC_CLASSIFY_FAM_CLASSIC;
    default:
        break;
    }

    if (sak == 0x00 && atqa && atqa[0] == 0x44)
        return NFC_CLASSIFY_FAM_ULTRALIGHT;

    if (sak == 0x20 || sak == 0x60)
        return NFC_CLASSIFY_FAM_T4T;

    return NFC_CLASSIFY_FAM_GENERIC;
}

uint8_t nfc_mfc_plus_sl2_size(uint8_t sak)
{
    return sak == 0x10U ? 2U : (sak == 0x11U ? 4U : 0U);
}

static uint8_t nfc_mfc_plus_ats_pattern(const uint8_t *ats, size_t ats_len)
{
    static const uint8_t patterns[][7] = {
        {0xC1, 0x05, 0x2F, 0x2F, 0x00, 0x35, 0xC7},
        {0xC1, 0x05, 0x2F, 0x2F, 0x01, 0xBC, 0xD6},
        {0xC1, 0x05, 0x21, 0x30, 0x00, 0xF6, 0xD1},
        {0xC1, 0x05, 0x21, 0x30, 0x10, 0xF6, 0xD1},
    };
    if (!ats || ats_len < 2U) return 0;
    size_t offset = 2U + ((ats[1] & 0x10U) != 0) + ((ats[1] & 0x20U) != 0) +
                    ((ats[1] & 0x40U) != 0);
    if (offset > ats_len || ats_len - offset != 7U) return 0;
    for (uint8_t i = 0; i < 4U; i++)
        if (memcmp(ats + offset, patterns[i], 7U) == 0) return i + 1U;
    return 0;
}

bool nfc_mfc_plus_identify(uint8_t sak, uint8_t atqa0,
                           const uint8_t *ats, size_t ats_len,
                           nfc_mfc_plus_info_t *info)
{
    if (!info) return false;
    memset(info, 0, sizeof(*info));
    uint8_t sl2_size = nfc_mfc_plus_sl2_size(sak);
    if (sl2_size) {
        info->type = NFC_MFC_PLUS_TYPE_X;
        info->size = sl2_size;
        info->security_level = 2;
        return true;
    }

    uint8_t pattern = nfc_mfc_plus_ats_pattern(ats, ats_len);
    if (!pattern) return false;
    info->type = pattern == 1U ? NFC_MFC_PLUS_TYPE_S :
                 (pattern == 2U ? NFC_MFC_PLUS_TYPE_X : NFC_MFC_PLUS_TYPE_SE);
    if (sak == 0x08U) {
        info->size = info->type == NFC_MFC_PLUS_TYPE_SE ? 1U : 2U;
        info->security_level = 1;
        return true;
    }
    if (sak == 0x18U && info->type != NFC_MFC_PLUS_TYPE_SE) {
        info->size = 4U;
        info->security_level = 1;
        return true;
    }
    if (sak == 0x20U) {
        info->security_level = 3;
        if (info->type == NFC_MFC_PLUS_TYPE_SE) info->size = 1U;
        else if ((atqa0 & 0x0FU) == 0x04U) info->size = 2U;
        else if ((atqa0 & 0x0FU) == 0x02U) info->size = 4U;
        else return false;
        return true;
    }
    memset(info, 0, sizeof(*info));
    return false;
}

const char *nfc_mfc_plus_type_name(uint8_t type)
{
    switch (type) {
    case NFC_MFC_PLUS_TYPE_S: return "S";
    case NFC_MFC_PLUS_TYPE_X: return "X";
    case NFC_MFC_PLUS_TYPE_SE: return "SE";
    case NFC_MFC_PLUS_TYPE_EV1: return "EV1";
    case NFC_MFC_PLUS_TYPE_EV2: return "EV2";
    default: return "Unknown";
    }
}

bool nfc_mfc_plus_ev_identify(const uint8_t *version, size_t length, uint8_t sak,
                              nfc_mfc_plus_info_t *info)
{
    if (!info) return false;
    memset(info, 0, sizeof(*info));
    if (!version || length != 28U || (version[1] & 0x0FU) != 0x02U) return false;
    info->type = version[3] == 0x11U ? NFC_MFC_PLUS_TYPE_EV1 :
                 (version[3] == 0x22U ? NFC_MFC_PLUS_TYPE_EV2 : NFC_MFC_PLUS_TYPE_UNKNOWN);
    info->size = version[5] == 0x16U ? 2U : (version[5] == 0x18U ? 4U : 0U);
    info->security_level = sak == 0x20U ? 3U : 1U;
    return true;
}

bool nfc_mfc_plus_identify_card(uint8_t sak, uint8_t atqa0,
                                const uint8_t *ats, size_t ats_len,
                                const uint8_t *version, size_t version_len,
                                nfc_mfc_plus_info_t *info)
{
    if (nfc_mfc_plus_ev_identify(version, version_len, sak, info)) return true;
    return nfc_mfc_plus_identify(sak, atqa0, ats, ats_len, info);
}

/* =========================================================================
 * nfc_classify_nfca  (pure-logic core of FillNfcContextFromDevice)
 * =========================================================================*/

void nfc_classify_nfca(const uint8_t *nfcid, uint8_t nfcid_len,
                       uint8_t atqa0, uint8_t atqa1, uint8_t sak,
                       nfc_classify_result_t *result)
{
    if (!result) return;
    memset(result, 0, sizeof(*result));

    result->tech = NFC_CLASSIFY_TECH_A;

    /* UID: clamp to 10 bytes max; zero if nfcid is NULL */
    if (nfcid) {
        uint8_t len = nfcid_len;
        if (len > sizeof(result->uid)) len = (uint8_t)sizeof(result->uid);
        result->uid_len = len;
        if (len > 0) memcpy(result->uid, nfcid, len);
    }

    /* ATQA */
    result->atqa[0]  = atqa0;
    result->atqa[1]  = atqa1;
    result->has_atqa = true;

    /* SAK */
    result->sak     = sak;
    result->has_sak = true;

    /* Family classification */
    result->family = nfc_classify_family(sak, result->atqa);
}
