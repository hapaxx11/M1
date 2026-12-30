/* See COPYING.txt for license details. */

#ifndef NFC_NFCV_RAW_H_
#define NFC_NFCV_RAW_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NFC_NFCA_RAW_ACTIVATION_MAX 55U
#define NFC_NFCB_RAW_ACTIVATION_MAX 89U
#define NFC_NFCB_RAW_FDT_POLL_FC 9000U
#define NFC_FELICA_RAW_FDT_POLL_FC 10000U
#define NFC_FELICA_RAW_ACTIVATION_MAX 60U

uint16_t nfc_nfcv_raw_append_crc(uint8_t *frame, uint16_t length, uint16_t capacity);
uint16_t nfc_nfca_raw_append_crc(uint8_t *frame, uint16_t length, uint16_t capacity);
uint16_t nfc_felica_raw_append_crc(uint8_t *frame, uint16_t length, uint16_t capacity);
bool nfc_felica_raw_crc_valid(const uint8_t *frame, uint16_t length);
bool nfc_felica_raw_format_activation(char *out, size_t capacity,
                                      const uint8_t idm[8], const uint8_t pmm[8]);
uint32_t nfc_nfcb_raw_fwt(uint8_t fwi_adc_fo);
bool nfc_nfca_raw_format_activation(char *out, size_t capacity,
                                    const uint8_t *uid, uint8_t uid_len,
                                    uint8_t atqa0, uint8_t atqa1, uint8_t sak);
bool nfc_nfcb_raw_format_activation(char *out, size_t capacity, const uint8_t uid[4],
                                    uint8_t bit_rate, uint8_t fsci_pro_type,
                                    uint8_t fwi_adc_fo);

#endif
