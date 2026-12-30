/* See COPYING.txt for license details. */

#ifndef CLI_ARGS_H_
#define CLI_ARGS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

const char *cli_skip_spaces(const char *p);
bool cli_option_value(const char *p, const char *short_name, const char *long_name,
                      const char **value);
bool cli_hex_token(const char *value, uint8_t *out, uint16_t capacity,
                   uint16_t *length, const char **next);
const char *cli_uint32_token(const char *value, uint32_t *result);
const char *cli_path_token(const char *value, char *out, size_t capacity);

#endif
