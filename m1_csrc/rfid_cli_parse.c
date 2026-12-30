/* See COPYING.txt for license details. */

#include "rfid_cli_parse.h"

#include <string.h>

#include "cli_args.h"

bool rfid_cli_parse_read(const char *command, lfrfid_read_mode_t *mode)
{
    if (!command || !mode || strncmp(command, "rfid read", 9U) != 0 ||
        (command[9] != '\0' && command[9] != ' ' && command[9] != '\t'))
        return false;
    const char *args = cli_skip_spaces(command + 9U);
    if (*args == '\0') *mode = LFRFID_READ_MODE_AUTO;
    else if (strcmp(args, "normal") == 0 || strcmp(args, "ask") == 0)
        *mode = LFRFID_READ_MODE_ASK_ONLY;
    else if (strcmp(args, "indala") == 0 || strcmp(args, "psk") == 0)
        *mode = LFRFID_READ_MODE_PSK_ONLY;
    else
        return false;
    return true;
}

bool rfid_cli_parse_key_args(const char *args, char *protocol, size_t protocol_size,
                             uint8_t *data, size_t data_capacity, uint8_t *data_len)
{
    if (!args || !protocol || !data || !data_len) return false;
    const char *next = cli_path_token(cli_skip_spaces(args), protocol, protocol_size);
    if (!next) return false;
    uint16_t length = 0U;
    if (!cli_hex_token(cli_skip_spaces(next), data, (uint16_t)data_capacity,
                       &length, &next))
        return false;
    if (*cli_skip_spaces(next) != '\0' || length == 0U || length > UINT8_MAX)
        return false;
    *data_len = (uint8_t)length;
    return true;
}

bool rfid_cli_parse_path_args(const char *args, char *path, size_t path_capacity)
{
    if (!args || !path) return false;
    const char *next = cli_path_token(cli_skip_spaces(args), path, path_capacity);
    return next && *cli_skip_spaces(next) == '\0';
}

bool rfid_cli_parse_raw_read_args(const char *args, bool *psk,
                                  char *path, size_t path_capacity)
{
    char mode[8];
    if (!args || !psk) return false;
    const char *next = cli_path_token(cli_skip_spaces(args), mode, sizeof(mode));
    if (!next) return false;
    if (strcmp(mode, "normal") == 0 || strcmp(mode, "ask") == 0) *psk = false;
    else if (strcmp(mode, "indala") == 0 || strcmp(mode, "psk") == 0) *psk = true;
    else return false;
    return rfid_cli_parse_path_args(next, path, path_capacity);
}
