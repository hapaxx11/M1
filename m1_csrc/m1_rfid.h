/* See COPYING.txt for license details. */

/*
*
*  m1_rfid.h
*
*  M1 RFID functions
*
* M1 Project
*
*/
#ifndef M1_RFID_H_
#define M1_RFID_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void menu_125khz_rfid_init(void);
void menu_125khz_rfid_deinit(void);

void rfid_125khz_read(void);
void rfid_125khz_read_ask(void);
void rfid_125khz_read_psk(void);
void rfid_125khz_pet_scan(void);
void rfid_125khz_saved(void);
void rfid_125khz_add_manually(void);
void rfid_125khz_utilities(void);

bool rfid_rpc_load(const char *path);
bool rfid_rpc_set_key(uint8_t protocol, const uint8_t *data, size_t data_len);
bool rfid_raw_capture_path(const char *path, bool psk);
bool rfid_raw_analyze_path(const char *path);
bool rfid_rpc_loaded(void);
bool rfid_rpc_emulate_start(void);
bool rfid_rpc_write(void);
bool rfid_cli_write(void);
int rfid_rpc_read(uint8_t mode, uint8_t *result, size_t capacity);
int rfid_cli_read(uint8_t mode, uint8_t *result, size_t capacity);
bool rfid_rpc_stop(void);


/////////////////////////////////////////////////////////////////////////////




#endif /* M1_RFID_H_ */
