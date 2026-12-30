/* See COPYING.txt for license details. */

#include "cli_args.h"

#include <string.h>

const char *cli_skip_spaces(const char *p)
{
    while (*p == ' ' || *p == '\t')
        p++;
    return p;
}

bool cli_option_value(const char *p, const char *short_name, const char *long_name,
                      const char **value)
{
    size_t length = strlen(short_name);
    if (strncmp(p, short_name, length) == 0 &&
        (p[length] == ' ' || p[length] == '\t')) {
        *value = cli_skip_spaces(p + length);
        return true;
    }
    length = strlen(long_name);
    if (strncmp(p, long_name, length) == 0 &&
        (p[length] == ' ' || p[length] == '\t')) {
        *value = cli_skip_spaces(p + length);
        return true;
    }
    return false;
}

static int cli_hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

bool cli_hex_token(const char *value, uint8_t *out, uint16_t capacity,
                   uint16_t *length, const char **next)
{
    const char *end = value;
    while (*end != '\0' && *end != ' ' && *end != '\t')
        end++;
    size_t digits = (size_t)(end - value);
    if ((digits & 1U) != 0U || digits > (size_t)capacity * 2U)
        return false;
    uint16_t count = 0U;
    while (value < end) {
        int high = cli_hex_nibble(value[0]);
        int low = cli_hex_nibble(value[1]);
        if (high < 0 || low < 0)
            return false;
        out[count++] = (uint8_t)((high << 4) | low);
        value += 2;
    }
    *length = count;
    *next = end;
    return true;
}

const char *cli_uint32_token(const char *value, uint32_t *result)
{
    uint32_t parsed = 0U;
    size_t digits = 0U;
    while (value[digits] >= '0' && value[digits] <= '9') {
        uint32_t digit = (uint32_t)(value[digits] - '0');
        if (parsed > (UINT32_MAX - digit) / 10U)
            return NULL;
        parsed = parsed * 10U + digit;
        digits++;
    }
    if (digits == 0U ||
        (value[digits] != '\0' && value[digits] != ' ' && value[digits] != '\t'))
        return NULL;
    *result = parsed;
    return value + digits;
}

const char *cli_path_token(const char *value, char *out, size_t capacity)
{
    size_t length = 0U;
    while (value[length] != '\0' && value[length] != ' ' && value[length] != '\t') {
        if ((unsigned char)value[length] < 0x20U || length >= capacity - 1U)
            return NULL;
        out[length] = value[length];
        length++;
    }
    if (length == 0U)
        return NULL;
    out[length] = '\0';
    return value + length;
}
