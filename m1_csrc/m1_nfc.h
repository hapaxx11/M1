/* See COPYING.txt for license details. */

/*
*
*  m1_nfc.h
*
*  M1 NFC functions
*
* M1 Project
*
*/

#ifndef M1_NFC_H_
#define M1_NFC_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rfal_nfc.h"

void nfc_read(void);
void nfc_detect_reader(void);
void nfc_iclass_extract_keys(void);
void nfc_saved(void);
void nfc_extra_actions(void);
void nfc_add_manually(void);

void menu_nfc_init(void);
void menu_nfc_deinit(void);
bool nfc_read_sync(uint32_t timeout_ms);
ReturnCode nfc_apdu_session_start(uint8_t protocol, bool raw_mode, rfalNfcDevice **device);
void nfc_apdu_session_stop(void);

int nfc_rpc_apdu(uint8_t protocol, const uint8_t *tx, uint16_t tx_len,
                 uint8_t *rx, size_t rx_capacity);
int nfc_rpc_read(uint8_t *result, size_t capacity, uint32_t timeout_ms);
bool nfc_rpc_load(const char *path);
bool nfc_rpc_loaded(void);
bool nfc_rpc_emulate_start(void);
bool nfc_rpc_stop(void);

#endif /* M1_NFC_H_ */
