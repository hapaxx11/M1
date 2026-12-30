/* See COPYING.txt for license details. */

#ifndef NFC_T4T_LISTENER_H_
#define NFC_T4T_LISTENER_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    NFC_T4T_FILE_NONE = 0,
    NFC_T4T_FILE_CC,
    NFC_T4T_FILE_NDEF,
} nfc_t4t_file_t;

typedef struct {
    nfc_t4t_file_t selected;
    uint8_t *ndef;
    uint16_t ndef_len;
    uint16_t ndef_capacity;
} nfc_t4t_listener_t;

void nfc_t4t_listener_init(nfc_t4t_listener_t *listener, uint8_t *ndef,
                           uint16_t ndef_len, uint16_t ndef_capacity);
void nfc_t4t_listener_reset(nfc_t4t_listener_t *listener);
uint16_t nfc_t4t_listener_handle(nfc_t4t_listener_t *listener,
                                 const uint8_t *apdu, uint16_t apdu_len,
                                 uint8_t *response, uint16_t response_size);

#endif /* NFC_T4T_LISTENER_H_ */
