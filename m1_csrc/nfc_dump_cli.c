/* See COPYING.txt for license details. */

#include "nfc_dump_cli.h"

#include <stddef.h>
#include <string.h>

#include "nfc_classify.h"
#include "nfc_slix.h"
#include "ff.h"
#include "nfc_ctx.h"

#include "cli_args.h"

static const char *parse_path(const char *value, char path[NFC_DUMP_CLI_PATH_MAX])
{
    return cli_path_token(value, path, NFC_DUMP_CLI_PATH_MAX);
}

static const char *parse_timeout(const char *value, uint32_t *timeout_ms)
{
    uint32_t timeout;
    const char *next = cli_uint32_token(value, &timeout);
    if (next == NULL || timeout == 0U || timeout > 10000U)
        return NULL;
    *timeout_ms = timeout;
    return next;
}

static const char *parse_key(const char *value, uint8_t key[16], uint8_t *key_len)
{
    uint16_t length;
    const char *next;
    if (!cli_hex_token(value, key, 16U, &length, &next) ||
        (length != 4U && length != 16U))
        return NULL;
    *key_len = (uint8_t)length;
    return next;
}

static bool protocol_parse(const char *value, nfc_dump_protocol_t *protocol, const char **next)
{
    static const struct {
        const char *name;
        nfc_dump_protocol_t protocol;
    } protocols[] = {
        {"14_3a", NFC_DUMP_PROTOCOL_14_3A}, {"14_3b", NFC_DUMP_PROTOCOL_14_3B},
        {"14_4a", NFC_DUMP_PROTOCOL_14_4A}, {"14_4b", NFC_DUMP_PROTOCOL_14_4B},
        {"15", NFC_DUMP_PROTOCOL_15}, {"felica", NFC_DUMP_PROTOCOL_FELICA},
        {"mfu", NFC_DUMP_PROTOCOL_MFU}, {"mfc", NFC_DUMP_PROTOCOL_MFC},
        {"mfp", NFC_DUMP_PROTOCOL_MFP}, {"des", NFC_DUMP_PROTOCOL_DES},
        {"slix", NFC_DUMP_PROTOCOL_SLIX}, {"st25", NFC_DUMP_PROTOCOL_ST25},
        {"ntag4", NFC_DUMP_PROTOCOL_NTAG4}, {"t4t", NFC_DUMP_PROTOCOL_T4T},
    };
    for (size_t i = 0U; i < sizeof(protocols) / sizeof(protocols[0]); i++) {
        size_t length = strlen(protocols[i].name);
        if (strncmp(value, protocols[i].name, length) == 0 &&
            (value[length] == '\0' || value[length] == ' ' || value[length] == '\t')) {
            *protocol = protocols[i].protocol;
            *next = value + length;
            return true;
        }
    }
    return false;
}

bool nfc_dump_protocol_is_nfca(nfc_dump_protocol_t protocol)
{
    switch (protocol) {
    case NFC_DUMP_PROTOCOL_14_3A:
    case NFC_DUMP_PROTOCOL_14_4A:
    case NFC_DUMP_PROTOCOL_MFU:
    case NFC_DUMP_PROTOCOL_MFC:
    case NFC_DUMP_PROTOCOL_MFP:
    case NFC_DUMP_PROTOCOL_DES:
    case NFC_DUMP_PROTOCOL_NTAG4:
    case NFC_DUMP_PROTOCOL_T4T:
        return true;
    default:
        return false;
    }
}

bool nfc_dump_protocol_matches(nfc_dump_protocol_t protocol, uint8_t tech, uint8_t family,
                               uint8_t atqa0, uint8_t sak, bool iso_dep,
                               const uint8_t *ats, size_t ats_len,
                               const uint8_t *uid, size_t uid_len)
{
    nfc_mfc_plus_info_t plus;
    bool is_plus = tech == M1NFC_TECH_A &&
                   nfc_mfc_plus_identify_card(sak, atqa0, ats, ats_len, NULL, 0U, &plus);
    switch (protocol) {
    case NFC_DUMP_PROTOCOL_AUTO: return true;
    case NFC_DUMP_PROTOCOL_14_3A: return tech == M1NFC_TECH_A;
    case NFC_DUMP_PROTOCOL_14_3B: return tech == M1NFC_TECH_B;
    case NFC_DUMP_PROTOCOL_14_4A: return tech == M1NFC_TECH_A && iso_dep;
    case NFC_DUMP_PROTOCOL_14_4B: return tech == M1NFC_TECH_B && iso_dep;
    case NFC_DUMP_PROTOCOL_15: return tech == M1NFC_TECH_V && family == M1NFC_FAM_15693;
    case NFC_DUMP_PROTOCOL_FELICA: return tech == M1NFC_TECH_F && family == M1NFC_FAM_FELICA;
    case NFC_DUMP_PROTOCOL_MFU: return family == M1NFC_FAM_ULTRALIGHT;
    case NFC_DUMP_PROTOCOL_MFC: return family == M1NFC_FAM_CLASSIC && !is_plus;
    case NFC_DUMP_PROTOCOL_MFP: return is_plus;
    case NFC_DUMP_PROTOCOL_DES: return family == M1NFC_FAM_DESFIRE;
    case NFC_DUMP_PROTOCOL_SLIX:
        return family == M1NFC_FAM_15693 && nfc_slix_type_name(uid, uid_len) != NULL;
    case NFC_DUMP_PROTOCOL_ST25: return family == M1NFC_FAM_ST25TB;
    case NFC_DUMP_PROTOCOL_NTAG4: return family == M1NFC_FAM_NTAG4XX;
    case NFC_DUMP_PROTOCOL_T4T: return family == M1NFC_FAM_T4T;
    default: return false;
    }
}

bool nfc_dump_cli_parse(const char *command, nfc_dump_cli_request_t *request)
{
    const char *p;
    bool have_path = false;
    bool have_timeout = false;
    bool have_key = false;
    bool have_protocol = false;

    if (command == NULL || request == NULL)
        return false;
    memset(request, 0, sizeof(*request));
    request->timeout_ms = NFC_DUMP_CLI_DEFAULT_TIMEOUT_MS;
    if (strncmp(command, "nfc dump", 8U) != 0 ||
        (command[8] != '\0' && command[8] != ' ' && command[8] != '\t'))
        return false;

    p = cli_skip_spaces(command + 8U);
    while (*p != '\0') {
        const char *value;
        if (!have_path && cli_option_value(p, "-f", "--file", &value)) {
            p = parse_path(value, request->path);
            if (p == NULL)
                return false;
            have_path = true;
        } else if (!have_timeout && cli_option_value(p, "-t", "--timeout", &value)) {
            p = parse_timeout(value, &request->timeout_ms);
            if (p == NULL)
                return false;
            have_timeout = true;
        } else if (!have_key && cli_option_value(p, "-k", "--key", &value)) {
            p = parse_key(value, request->key, &request->key_len);
            if (p == NULL)
                return false;
            have_key = true;
        } else if (!have_protocol && cli_option_value(p, "-p", "--protocol", &value)) {
            if (!protocol_parse(value, &request->protocol, &p))
                return false;
            have_protocol = true;
        } else {
            return false;
        }
        p = cli_skip_spaces(p);
    }
    return true;
}
