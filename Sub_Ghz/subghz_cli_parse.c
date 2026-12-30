/* See COPYING.txt for license details. */

#include "subghz_cli_parse.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli_args.h"

bool subghz_cli_parse_tx(const char *command, SubGhzCliTxArgs *out)
{
    SubGhzCliTxArgs parsed = {0x74BADEUL, 433920000UL, 403UL, 10UL};
    const char *cursor;
    char *end;

    if (!command || !out || strncmp(command, "subghz tx", 9U) != 0 ||
        (command[9] != '\0' && command[9] != ' ' && command[9] != '\t'))
        return false;
    cursor = cli_skip_spaces(command + 9U);
    if (*cursor == '\0') {
        *out = parsed;
        return true;
    }

    unsigned long key = strtoul(cursor, &end, 16);
    if (end == cursor || (*end != '\0' && *end != ' ' && *end != '\t')) return false;
    cursor = cli_uint32_token(cli_skip_spaces(end), &parsed.frequency);
    if (!cursor) return false;
    cursor = cli_uint32_token(cli_skip_spaces(cursor), &parsed.te);
    if (!cursor) return false;
    cursor = cli_uint32_token(cli_skip_spaces(cursor), &parsed.repeat);
    if (!cursor) return false;
    if (*cursor != '\0') {
        uint32_t device;
        cursor = cli_uint32_token(cli_skip_spaces(cursor), &device);
        if (!cursor || device != 0U || *cursor != '\0') return false;
    }
    if (key > 0xFFFFFFUL || parsed.frequency < 300000000UL ||
        parsed.frequency > 932000000UL || parsed.te == 0U || parsed.te > 21845UL ||
        parsed.repeat == 0U || parsed.repeat > 255UL)
        return false;
    parsed.key = (uint32_t)key;
    *out = parsed;
    return true;
}

static bool subghz_cli_parse_rx_command(const char *command, const char *prefix,
                                        bool allow_device, uint32_t *frequency)
{
    uint32_t value = 433920000UL;
    size_t prefix_length;
    const char *cursor;

    if (!command || !frequency) return false;
    prefix_length = strlen(prefix);
    if (strncmp(command, prefix, prefix_length) != 0 ||
        (command[prefix_length] != '\0' && command[prefix_length] != ' ' &&
         command[prefix_length] != '\t'))
        return false;
    cursor = cli_skip_spaces(command + prefix_length);
    if (*cursor != '\0') {
        cursor = cli_uint32_token(cursor, &value);
        if (!cursor) return false;
        if (*cursor != '\0') {
            uint32_t device;
            cursor = cli_uint32_token(cli_skip_spaces(cursor), &device);
            if (!allow_device || !cursor || device != 0U || *cursor != '\0') return false;
        }
    }
    if (value < 300000000UL || value > 932000000UL) return false;
    *frequency = value;
    return true;
}

bool subghz_cli_parse_rx(const char *command, uint32_t *frequency)
{
    return subghz_cli_parse_rx_command(command, "subghz rx", true, frequency);
}

bool subghz_cli_parse_rx_raw(const char *command, uint32_t *frequency)
{
    return subghz_cli_parse_rx_command(command, "subghz rx_raw", false, frequency);
}

bool subghz_cli_parse_carrier(const char *command, bool transmit, uint32_t *frequency)
{
    return subghz_cli_parse_rx_command(command,
        transmit ? "subghz tx_carrier" : "subghz rx_carrier", false, frequency);
}

static bool subghz_cli_parse_path(const char *command, const char *prefix,
                                  char *path, size_t capacity, bool allow_arguments,
                                  const char **arguments)
{
    size_t prefix_length;
    const char *arg;
    const char *path_arg;
    size_t length;

    if (command == NULL || path == NULL || capacity == 0 || arguments == NULL)
        return false;
    prefix_length = strlen(prefix);
    if (strncmp(command, prefix, prefix_length) != 0 ||
        (command[prefix_length] != '\0' && command[prefix_length] != ' '))
        return false;

    arg = command + prefix_length;
    while (*arg == ' ')
        arg++;
    if (*arg == '\0')
        arg = "0:/SUBGHZ/test.sub";
    length = strcspn(arg, " ");
    if (length == 0 || length >= capacity)
        return false;
    path_arg = arg;
    arg += length;
    while (*arg == ' ')
        arg++;
    if (!allow_arguments && *arg != '\0')
        return false;
    memcpy(path, path_arg, length);
    path[length] = '\0';
    *arguments = arg;
    return true;
}

bool subghz_cli_parse_decode_raw(const char *command, char *path, size_t capacity)
{
    const char *arguments;
    return subghz_cli_parse_path(command, "subghz decode_raw", path, capacity,
                                 false, &arguments) && *arguments == '\0';
}

bool subghz_cli_parse_chat(const char *command, uint32_t *frequency,
                           const char **message)
{
    uint32_t parsed_frequency = 433920000UL;
    const char *cursor;
    if (!command || !frequency || !message ||
        strncmp(command, "subghz chat", 11U) != 0 ||
        (command[11] != '\0' && command[11] != ' ' && command[11] != '\t'))
        return false;
    cursor = cli_skip_spaces(command + 11U);
    if (*cursor != '\0') {
        cursor = cli_uint32_token(cursor, &parsed_frequency);
        if (!cursor) return false;
        if (*cursor != '\0') {
            uint32_t device;
            cursor = cli_uint32_token(cli_skip_spaces(cursor), &device);
            if (!cursor || device != 0U) return false;
        }
    }
    if (parsed_frequency < 300000000UL || parsed_frequency > 932000000UL)
        return false;
    cursor = cli_skip_spaces(cursor);
    if (strlen(cursor) > 60U) return false;
    *frequency = parsed_frequency;
    *message = cursor;
    return true;
}

bool subghz_cli_parse_encrypt(const char *command,
                              char *source, size_t source_capacity,
                              char *destination, size_t destination_capacity,
                              uint8_t iv[16])
{
    const char *cursor;
    const char *end;
    const char *prefix;
    uint16_t iv_length = 0U;
    if (!command || !source || !destination || !iv) return false;
    if (strncmp(command, "subghz encrypt_keeloq", 21U) == 0)
        prefix = "subghz encrypt_keeloq";
    else if (strncmp(command, "subghz encrypt_raw", 18U) == 0)
        prefix = "subghz encrypt_raw";
    else
        return false;
    if (!subghz_cli_parse_path(command, prefix, source, source_capacity,
                               true, &cursor))
        return false;
    cursor = cli_path_token(cli_skip_spaces(cursor), destination, destination_capacity);
    if (!cursor) return false;
    if (!cli_hex_token(cli_skip_spaces(cursor), iv, 16U, &iv_length, &end) ||
        iv_length != 16U || *end != '\0')
        return false;
    return true;
}

bool subghz_cli_parse_tx_from_file(const char *command, char *path, size_t capacity,
                                   uint32_t *repeat)
{
    const char *arguments;
    uint32_t count = 10U;

    if (repeat == NULL ||
        !subghz_cli_parse_path(command, "subghz tx_from_file", path, capacity,
                               true, &arguments))
        return false;
    if (*arguments != '\0') {
        arguments = cli_uint32_token(arguments, &count);
        if (!arguments) return false;
        if (*arguments != '\0') {
            uint32_t device;
            arguments = cli_uint32_token(cli_skip_spaces(arguments), &device);
            if (!arguments || device != 0U || *arguments != '\0') return false;
        }
    }
    if (count == 0U || count > 255U) return false;
    *repeat = count;
    return true;
}
