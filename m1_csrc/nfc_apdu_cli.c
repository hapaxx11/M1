/* See COPYING.txt for license details. */

#include "nfc_apdu_cli.h"

#include <stddef.h>
#include <string.h>
#include "cli_args.h"

static bool payload_parse(const char **cursor, uint8_t *out, uint16_t *out_len)
{
    return cli_hex_token(*cursor, out, NFC_APDU_CLI_PAYLOAD_MAX, out_len, cursor);
}

static const char *const raw_protocol_names[] = {
    "14a", "iso14a", "14b", "iso14b", "15", "felica",
};
static const nfc_apdu_protocol_t raw_protocol_values[] = {
    NFC_APDU_PROTOCOL_4A, NFC_APDU_PROTOCOL_4A, NFC_APDU_PROTOCOL_4B,
    NFC_APDU_PROTOCOL_4B, NFC_APDU_PROTOCOL_15, NFC_APDU_PROTOCOL_FELICA,
};

bool nfc_emulate_cli_parse(const char *command, char *path, size_t capacity)
{
    const char *p;
    const char *end;

    if (command == NULL || path == NULL || capacity == 0U ||
        strncmp(command, "nfc emulate", 11U) != 0 ||
        (command[11] != ' ' && command[11] != '\t'))
        return false;
    p = cli_skip_spaces(command + 11U);
    if (!cli_option_value(p, "-f", "--file", &p) && *p == '-')
        return false;
    end = cli_path_token(p, path, capacity);
    return end != NULL && *cli_skip_spaces(end) == '\0';
}

bool nfc_apdu_cli_parse(const char *command, nfc_apdu_cli_request_t *request)
{
    const char *p;
    const char *value;
    bool have_data = false;

    if (command == NULL || request == NULL)
        return false;
    memset(request, 0, sizeof(*request));
    if (strncmp(command, "nfc apdu", 8U) != 0 ||
        (command[8] != '\0' && command[8] != ' ' && command[8] != '\t'))
        return false;

    p = cli_skip_spaces(command + 8U);
    if (cli_option_value(p, "-p", "--protocol", &value)) {
        if (strncmp(value, "4a", 2U) == 0 && (value[2] == ' ' || value[2] == '\t'))
            request->protocol = NFC_APDU_PROTOCOL_4A;
        else if (strncmp(value, "4b", 2U) == 0 && (value[2] == ' ' || value[2] == '\t'))
            request->protocol = NFC_APDU_PROTOCOL_4B;
        else if (strncmp(value, "15", 2U) == 0 && (value[2] == ' ' || value[2] == '\t'))
            request->protocol = NFC_APDU_PROTOCOL_15;
        else
            return false;
        p = cli_skip_spaces(value + 2U);
    }

    if (!cli_option_value(p, "-d", "--data", &value))
        return false;
    p = value;
    while (*p != '\0') {
        if (request->count >= NFC_APDU_CLI_MAX_PAYLOADS)
            return false;
        if (!payload_parse(&p, request->payload[request->count],
                           &request->length[request->count]))
            return false;
        request->count++;
        have_data = true;
        p = cli_skip_spaces(p);
    }
    return have_data;
}

static bool raw_flag_is(const char *p, const char *short_name, const char *long_name)
{
    size_t length = strlen(short_name);
    if (strncmp(p, short_name, length) == 0 &&
        (p[length] == '\0' || p[length] == ' ' || p[length] == '\t'))
        return true;
    length = strlen(long_name);
    return strncmp(p, long_name, length) == 0 &&
           (p[length] == '\0' || p[length] == ' ' || p[length] == '\t');
}

bool nfc_raw_cli_parse(const char *command, nfc_apdu_cli_request_t *request)
{
    const char *p;
    bool have_protocol = false;
    bool have_data = false;

    if (command == NULL || request == NULL)
        return false;
    memset(request, 0, sizeof(*request));
    if (strncmp(command, "nfc raw", 7U) != 0 ||
        (command[7] != '\0' && command[7] != ' ' && command[7] != '\t'))
        return false;
    request->raw_mode = true;
    p = cli_skip_spaces(command + 7U);

    while (*p != '\0') {
        const char *value;
        if (!have_protocol && cli_option_value(p, "-p", "--protocol", &value)) {
            size_t i;
            for (i = 0U; i < sizeof(raw_protocol_names) / sizeof(raw_protocol_names[0]); i++) {
                size_t length = strlen(raw_protocol_names[i]);
                if (strncmp(value, raw_protocol_names[i], length) == 0 &&
                    (value[length] == '\0' || value[length] == ' ' || value[length] == '\t')) {
                    request->protocol = raw_protocol_values[i];
                    p = cli_skip_spaces(value + length);
                    break;
                }
            }
            if (i == sizeof(raw_protocol_names) / sizeof(raw_protocol_names[0]))
                return false;
            have_protocol = true;
        } else if (!have_data && cli_option_value(p, "-d", "--data", &value)) {
            p = value;
            if (!payload_parse(&p, request->payload[0], &request->length[0]))
                return false;
            request->count = 1U;
            have_data = true;
            p = cli_skip_spaces(p);
        } else if (!request->append_crc && raw_flag_is(p, "-c", "--crc")) {
            request->append_crc = true;
            p = cli_skip_spaces(p + (p[1] == '-' ? 5U : 2U));
        } else if (!request->select && raw_flag_is(p, "-s", "--select")) {
            request->select = true;
            p = cli_skip_spaces(p + (p[1] == '-' ? 8U : 2U));
        } else if (!request->keep_field && raw_flag_is(p, "-k", "--keep")) {
            request->keep_field = true;
            p = cli_skip_spaces(p + (p[1] == '-' ? 6U : 2U));
        } else if (cli_option_value(p, "-t", "--timeout", &value)) {
            p = cli_uint32_token(value, &request->timeout);
            if (p == NULL)
                return false;
            p = cli_skip_spaces(p);
        } else {
            return false;
        }
    }
    return have_protocol && have_data;
}

bool nfc_mfu_cli_parse(const char *command, nfc_apdu_cli_request_t *request)
{
    const char *p;
    bool write;
    bool have_block = false;
    bool have_data = false;
    if (command == NULL || request == NULL)
        return false;
    if (strcmp(command, "nfc mfu info") == 0) {
        memset(request, 0, sizeof(*request));
        request->protocol = NFC_APDU_PROTOCOL_4A;
        request->count = 1U;
        request->mfu_mode = 3U;
        return true;
    }
    write = strncmp(command, "nfc mfu wrbl", 12U) == 0;
    if ((!write && strncmp(command, "nfc mfu rdbl", 12U) != 0) ||
        (command[12] != '\0' && command[12] != ' ' && command[12] != '\t'))
        return false;
    memset(request, 0, sizeof(*request));
    request->protocol = NFC_APDU_PROTOCOL_4A;
    request->count = 1U;
    request->mfu_mode = write ? 2U : 1U;
    p = cli_skip_spaces(command + 12U);
    while (*p != '\0') {
        const char *value;
        if (!have_block && cli_option_value(p, "-b", "--block", &value)) {
            uint32_t block;
            p = cli_uint32_token(value, &block);
            if (p == NULL || block > 255U)
                return false;
            request->timeout = block;
            have_block = true;
        } else if (write && !have_data && cli_option_value(p, "-d", "--data", &value)) {
            p = value;
            if (!payload_parse(&p, request->payload[0], &request->length[0]) ||
                request->length[0] != 4U)
                return false;
            have_data = true;
        } else {
            return false;
        }
        p = cli_skip_spaces(p);
    }
    return have_block && (have_data || !write);
}
