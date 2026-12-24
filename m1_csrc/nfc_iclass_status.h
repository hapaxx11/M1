/* See COPYING.txt for license details. */

#ifndef NFC_ICLASS_STATUS_H_
#define NFC_ICLASS_STATUS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    NFC_ICLASS_AUTH_UNKNOWN = 0,
    NFC_ICLASS_AUTH_NOT_REQUIRED,
    NFC_ICLASS_AUTH_OK_KD,
    NFC_ICLASS_AUTH_FAILED,
} nfc_iclass_auth_t;

typedef struct {
    uint16_t read_blocks;
    uint16_t unread_blocks;
    nfc_iclass_auth_t auth;
    bool legacy;
    bool legacy_known;
} nfc_iclass_status_t;

bool nfc_iclass_status_from_dump(const uint8_t *blocks, const uint8_t *valid_bits,
                                 size_t valid_bits_bytes, uint32_t block_count,
                                 nfc_iclass_status_t *out);
const char *nfc_iclass_auth_status_text(const nfc_iclass_status_t *status);
const char *nfc_iclass_capacity_text(uint32_t block_count);

#endif /* NFC_ICLASS_STATUS_H_ */
