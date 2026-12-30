/* See COPYING.txt for license details. */

#ifndef SUBGHZ_CLI_PARSE_H
#define SUBGHZ_CLI_PARSE_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t key;
    uint32_t frequency;
    uint32_t te;
    uint32_t repeat;
} SubGhzCliTxArgs;

bool subghz_cli_parse_tx(const char *command, SubGhzCliTxArgs *out);
bool subghz_cli_parse_rx(const char *command, uint32_t *frequency);
bool subghz_cli_parse_rx_raw(const char *command, uint32_t *frequency);
bool subghz_cli_parse_carrier(const char *command, bool transmit, uint32_t *frequency);
bool subghz_cli_parse_decode_raw(const char *command, char *path, size_t capacity);
bool subghz_cli_parse_tx_from_file(const char *command, char *path, size_t capacity,
                                   uint32_t *repeat);
bool subghz_cli_parse_chat(const char *command, uint32_t *frequency,
                           const char **message);
bool subghz_cli_parse_encrypt(const char *command,
                              char *source, size_t source_capacity,
                              char *destination, size_t destination_capacity,
                              uint8_t iv[16]);

#endif
