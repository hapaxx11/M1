/* See COPYING.txt for license details. */

#ifndef NFC_SLIX_LISTENER_H_
#define NFC_SLIX_LISTENER_H_

#include "nfc_nfcv_listener.h"
#include "nfc_slix.h"

typedef struct {
    nfcv_listener_t *nfcv;
    uint8_t (*passwords)[4];
    nfc_slix_nxp_info_t *nxp_info;
    uint8_t *signature;
    uint32_t (*random_word)(void);
    uint16_t random;
    uint8_t password_features;
    uint8_t password_match;
    bool accept_all_passwords;
    bool nxp_info_valid;
    bool signature_valid;
} nfc_slix_listener_t;

uint8_t nfc_slix_listener_block_access(void *context, uint8_t command,
                                       uint16_t first, uint16_t count, const uint8_t *data);

size_t nfc_slix_listener_handle(void *context, uint8_t command,
                                const uint8_t *data, size_t data_length,
                                uint8_t *response, size_t response_capacity);

#endif /* NFC_SLIX_LISTENER_H_ */
