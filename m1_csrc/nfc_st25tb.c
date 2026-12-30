/* See COPYING.txt for license details. */

#include "nfc_st25tb.h"

static const nfc_st25tb_features_t s_features[NFC_ST25TB_TYPE_NUM] = {
    [NFC_ST25TB_TYPE_512AT] = {16, "512AT"},
    [NFC_ST25TB_TYPE_512AC] = {16, "512AC"},
    [NFC_ST25TB_TYPE_X512] = {16, "X512"},
    [NFC_ST25TB_TYPE_02K] = {64, "2K"},
    [NFC_ST25TB_TYPE_04K] = {128, "4K"},
    [NFC_ST25TB_TYPE_X4K] = {128, "X4K"},
};

const nfc_st25tb_features_t *nfc_st25tb_features(uint8_t type)
{
    return type < NFC_ST25TB_TYPE_NUM ? &s_features[type] : NULL;
}

const nfc_st25tb_features_t *nfc_st25tb_identify_uid(const uint8_t *uid, size_t uid_len,
                                                      uint8_t *type)
{
    if (!uid || uid_len != NFC_ST25TB_UID_SIZE || !type) return NULL;
    switch (uid[5] >> 2) {
    case 0x0:
    case 0x3: *type = NFC_ST25TB_TYPE_X4K; break;
    case 0x4: *type = NFC_ST25TB_TYPE_X512; break;
    case 0x6: *type = NFC_ST25TB_TYPE_512AC; break;
    case 0x7: *type = NFC_ST25TB_TYPE_04K; break;
    case 0xC: *type = NFC_ST25TB_TYPE_512AT; break;
    case 0xF: *type = NFC_ST25TB_TYPE_02K; break;
    default: *type = NFC_ST25TB_TYPE_UNKNOWN; return NULL;
    }
    return nfc_st25tb_features(*type);
}
