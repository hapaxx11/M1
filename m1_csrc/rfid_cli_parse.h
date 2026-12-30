/* See COPYING.txt for license details. */

#ifndef RFID_CLI_PARSE_H_
#define RFID_CLI_PARSE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lfrfid_carrier.h"

#define RFID_CLI_PROTOCOL_MAX 24U
#define RFID_CLI_DATA_MAX 28U
#define RFID_CLI_PATH_MAX 96U

bool rfid_cli_parse_read(const char *command, lfrfid_read_mode_t *mode);
bool rfid_cli_parse_key_args(const char *args, char *protocol, size_t protocol_size,
                             uint8_t *data, size_t data_capacity, uint8_t *data_len);
bool rfid_cli_parse_path_args(const char *args, char *path, size_t path_capacity);
bool rfid_cli_parse_raw_read_args(const char *args, bool *psk,
                                  char *path, size_t path_capacity);

#endif
