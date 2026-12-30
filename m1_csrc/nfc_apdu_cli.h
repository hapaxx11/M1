/* See COPYING.txt for license details. */

#ifndef NFC_APDU_CLI_H_
#define NFC_APDU_CLI_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NFC_APDU_CLI_MAX_PAYLOADS 4U
#define NFC_APDU_CLI_PAYLOAD_MAX 256U

typedef enum {
    NFC_APDU_PROTOCOL_AUTO = 0,
    NFC_APDU_PROTOCOL_4A,
    NFC_APDU_PROTOCOL_4B,
    NFC_APDU_PROTOCOL_15,
    NFC_APDU_PROTOCOL_FELICA,
} nfc_apdu_protocol_t;

typedef struct {
    nfc_apdu_protocol_t protocol;
    uint8_t count;
    uint16_t length[NFC_APDU_CLI_MAX_PAYLOADS];
    uint8_t payload[NFC_APDU_CLI_MAX_PAYLOADS][NFC_APDU_CLI_PAYLOAD_MAX];
    uint32_t timeout;
    bool raw_mode;
    bool append_crc;
    bool select;
    bool keep_field;
    uint8_t mfu_mode;
} nfc_apdu_cli_request_t;

bool nfc_apdu_cli_parse(const char *command, nfc_apdu_cli_request_t *request);
bool nfc_raw_cli_parse(const char *command, nfc_apdu_cli_request_t *request);
bool nfc_mfu_cli_parse(const char *command, nfc_apdu_cli_request_t *request);
bool nfc_emulate_cli_parse(const char *command, char *path, size_t capacity);

#endif
