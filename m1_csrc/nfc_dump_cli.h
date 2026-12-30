/* See COPYING.txt for license details. */

#ifndef NFC_DUMP_CLI_H_
#define NFC_DUMP_CLI_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NFC_DUMP_CLI_PATH_MAX 128U
#define NFC_DUMP_CLI_DEFAULT_TIMEOUT_MS 5000U

typedef enum {
    NFC_DUMP_PROTOCOL_AUTO = 0,
    NFC_DUMP_PROTOCOL_14_3A,
    NFC_DUMP_PROTOCOL_14_3B,
    NFC_DUMP_PROTOCOL_14_4A,
    NFC_DUMP_PROTOCOL_14_4B,
    NFC_DUMP_PROTOCOL_15,
    NFC_DUMP_PROTOCOL_FELICA,
    NFC_DUMP_PROTOCOL_MFU,
    NFC_DUMP_PROTOCOL_MFC,
    NFC_DUMP_PROTOCOL_MFP,
    NFC_DUMP_PROTOCOL_DES,
    NFC_DUMP_PROTOCOL_SLIX,
    NFC_DUMP_PROTOCOL_ST25,
    NFC_DUMP_PROTOCOL_NTAG4,
    NFC_DUMP_PROTOCOL_T4T,
} nfc_dump_protocol_t;

typedef struct {
    char path[NFC_DUMP_CLI_PATH_MAX];
    uint32_t timeout_ms;
    uint8_t key[16];
    uint8_t key_len;
    nfc_dump_protocol_t protocol;
} nfc_dump_cli_request_t;

bool nfc_dump_cli_parse(const char *command, nfc_dump_cli_request_t *request);
bool nfc_dump_protocol_is_nfca(nfc_dump_protocol_t protocol);
bool nfc_dump_protocol_matches(nfc_dump_protocol_t protocol, uint8_t tech, uint8_t family,
                               uint8_t atqa0, uint8_t sak, bool iso_dep,
                               const uint8_t *ats, size_t ats_len,
                               const uint8_t *uid, size_t uid_len);

#endif
