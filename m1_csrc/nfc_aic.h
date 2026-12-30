/* See COPYING.txt for license details. */

#ifndef NFC_AIC_H_
#define NFC_AIC_H_

#include <stdbool.h>
#include <stdint.h>

#define NFC_AIC_SBOX_OFFSET 0U
#define NFC_AIC_TABLE1_OFFSET (9U * 256U)
#define NFC_AIC_TABLE2_OFFSET (NFC_AIC_TABLE1_OFFSET + 5U * 10U * 100U)
#define NFC_AIC_TABLES_SIZE (NFC_AIC_TABLE2_OFFSET + 10U * 10U)

typedef bool (*nfc_aic_table_read_t)(void *context, uint32_t offset, uint8_t *value);

bool nfc_aic_decrypt_spad(const uint8_t encrypted[16], uint8_t decrypted[16],
                          nfc_aic_table_read_t read, void *context);
bool nfc_aic_decode_access(const uint8_t access_code[20], uint8_t serial[6],
                           bool *crc_valid, nfc_aic_table_read_t read, void *context);

#endif /* NFC_AIC_H_ */
