/* See COPYING.txt for license details. */

#ifndef NFC_ST25TB_H_
#define NFC_ST25TB_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NFC_ST25TB_UID_SIZE 8U
#define NFC_ST25TB_BLOCK_SIZE 4U
#define NFC_ST25TB_SYSTEM_OTP_BLOCK 0xFFU
#define NFC_ST25TB_TYPE_UNKNOWN 0xFFU

typedef enum {
    NFC_ST25TB_TYPE_512AT,
    NFC_ST25TB_TYPE_512AC,
    NFC_ST25TB_TYPE_X512,
    NFC_ST25TB_TYPE_02K,
    NFC_ST25TB_TYPE_04K,
    NFC_ST25TB_TYPE_X4K,
    NFC_ST25TB_TYPE_NUM,
} nfc_st25tb_type_t;

typedef struct {
    uint8_t blocks_total;
    const char *type_name;
} nfc_st25tb_features_t;

const nfc_st25tb_features_t *nfc_st25tb_features(uint8_t type);
const nfc_st25tb_features_t *nfc_st25tb_identify_uid(const uint8_t *uid, size_t uid_len,
                                                      uint8_t *type);

#endif
