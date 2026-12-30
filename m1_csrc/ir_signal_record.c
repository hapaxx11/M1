/* See COPYING.txt for license details. */

/**
 * @file   ir_signal_record.c
 * @brief  Pure-logic IR signal record helpers — no HAL, RTOS, FatFS, or display deps.
 *
 * All functions are hardware-independent and testable on the host.
 *
 * M1 Project
 */

#include "ir_signal_record.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "cli_args.h"

/* =========================================================================
 * Protocol mapping
 * =========================================================================*/

typedef struct {
	const char *name;
	uint8_t protocol;
} ir_protocol_map_t;

static const ir_protocol_map_t ir_protocol_map[] = {
	{ "NEC", IRMP_NEC_PROTOCOL },
	{ "NECext", IRMP_NEC_PROTOCOL },
	{ "NEC42", IRMP_NEC42_PROTOCOL },
	{ "NEC42ext", IRMP_NEC42_PROTOCOL },
	{ "NEC16", IRMP_NEC16_PROTOCOL },
	{ "Samsung32", IRMP_SAMSUNG32_PROTOCOL },
	{ "Samsung", IRMP_SAMSUNG32_PROTOCOL },
	{ "Samsung48", IRMP_SAMSUNG48_PROTOCOL },
	{ "RC5", IRMP_RC5_PROTOCOL },
	{ "RC5X", IRMP_RC5_PROTOCOL },
	{ "RC6", IRMP_RC6_PROTOCOL },
	{ "SIRC", IRMP_SIRCS_PROTOCOL },
	{ "SIRC15", IRMP_SIRCS_PROTOCOL },
	{ "SIRC20", IRMP_SIRCS_PROTOCOL },
	{ "Sony12", IRMP_SIRCS_PROTOCOL },
	{ "Sony15", IRMP_SIRCS_PROTOCOL },
	{ "Sony20", IRMP_SIRCS_PROTOCOL },
	{ "Kaseikyo", IRMP_KASEIKYO_PROTOCOL },
	{ "Panasonic", IRMP_KASEIKYO_PROTOCOL },
	{ "Matsushita", IRMP_MATSUSHITA_PROTOCOL },
	{ "RCA", IRMP_RCA_PROTOCOL },
	{ "Pioneer", IRMP_PIONEER_PROTOCOL },
	{ "Denon", IRMP_DENON_PROTOCOL },
	{ "Sharp", IRMP_DENON_PROTOCOL },
	{ "JVC", IRMP_JVC_PROTOCOL },
	{ "LG", IRMP_LGAIR_PROTOCOL },
	{ "Apple", IRMP_APPLE_PROTOCOL },
	{ "Nokia", IRMP_NOKIA_PROTOCOL },
	{ "Bose", IRMP_BOSE_PROTOCOL },
	{ "RCMM", IRMP_RCMM32_PROTOCOL },
	{ NULL, IRMP_UNKNOWN_PROTOCOL }
};

static bool ir_protocol_name_equal(const char *a, const char *b, bool fold_case)
{
	while (*a != '\0' && *b != '\0') {
		char ca = *a++;
		char cb = *b++;
		if (fold_case) {
			if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
			if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
		}
		if (ca != cb)
			return false;
	}
	return *a == *b;
}

static uint8_t ir_protocol_lookup(const char *name, bool fold_case)
{
	if (name == NULL)
		return IRMP_UNKNOWN_PROTOCOL;

	for (const ir_protocol_map_t *entry = ir_protocol_map;
	     entry->name != NULL; entry++) {
		if (ir_protocol_name_equal(name, entry->name, fold_case))
			return entry->protocol;
	}
	return IRMP_UNKNOWN_PROTOCOL;
}

uint8_t ir_map_flipper_protocol(const char *name)
{
	return ir_protocol_lookup(name, false);
}

uint8_t ir_map_flipper_protocol_icase(const char *name)
{
	return ir_protocol_lookup(name, true);
}

const char *ir_map_irmp_protocol(uint8_t irmp_id)
{
	for (const ir_protocol_map_t *entry = ir_protocol_map;
	     entry->name != NULL; entry++) {
		if (entry->protocol == irmp_id)
			return entry->name;
	}
	return "Unknown";
}

bool ir_cli_parse_rx(const char *command, bool *raw)
{
	if (!command || !raw) return false;
	*raw = strcmp(command, "ir rx raw") == 0;
	return *raw || strcmp(command, "ir rx") == 0;
}

bool ir_cli_parse_tx(const char *command, IRMP_DATA *out)
{
	char protocol_name[16];
	char *end;
	const char *cursor;
	unsigned long address;
	unsigned long command_value;
	uint8_t protocol;

	if (command == NULL || out == NULL ||
	    strncmp(command, "ir tx ", 6) != 0)
		return false;

	cursor = cli_path_token(command + 6, protocol_name, sizeof(protocol_name));
	if (cursor == NULL) return false;
	cursor = cli_skip_spaces(cursor);
	address = strtoul(cursor, &end, 16);
	if (end == cursor || (*end != ' ' && *end != '\t')) return false;
	cursor = cli_skip_spaces(end);
	command_value = strtoul(cursor, &end, 16);
	if (end == cursor || *end != '\0') return false;

	protocol = ir_map_flipper_protocol(protocol_name);
	if (protocol == IRMP_UNKNOWN_PROTOCOL || address > 0xFFFFUL ||
	    command_value > 0xFFFFUL)
		return false;

	out->protocol = protocol;
	out->address = (uint16_t)address;
	out->command = (uint16_t)command_value;
	out->flags = 0;
	return true;
}

bool ir_cli_parse_raw_tx(const char *command, uint32_t *frequency,
                         uint8_t *duty_percent, int32_t *samples,
                         uint16_t capacity, uint16_t *sample_count)
{
	unsigned long parsed_frequency = 0;
	unsigned long parsed_duty = 0;
	uint16_t count = 0;
	const char *cursor;
	const char *timings;
	char *end;

	if (command == NULL || frequency == NULL || duty_percent == NULL ||
	    samples == NULL || sample_count == NULL || capacity == 0)
		return false;

	if (strncmp(command, "ir tx RAW F:", 12) != 0)
		return false;
	parsed_frequency = strtoul(command + 12, &end, 10);
	if (end == command + 12) return false;
	cursor = cli_skip_spaces(end);
	if (strncmp(cursor, "DC:", 3) != 0) return false;
	parsed_duty = strtoul(cursor + 3, &end, 10);
	if (end == cursor + 3 || parsed_frequency < 10000UL ||
	    parsed_frequency > 1000000UL || parsed_duty == 0 || parsed_duty > 100UL)
		return false;

	timings = end;
	cursor = timings;
	while (*cursor != '\0') {
		unsigned long value;

		while (*cursor == ' ' || *cursor == '\t')
			cursor++;
		if (*cursor == '\0')
			break;
		if (count == capacity)
			return false;
		value = strtoul(cursor, &end, 10);
		if (end == cursor || value == 0 || value > INT32_MAX ||
		    (*end != '\0' && *end != ' ' && *end != '\t'))
			return false;
		count++;
		cursor = end;
	}
	if (count == 0)
		return false;

	cursor = timings;
	for (uint16_t i = 0; i < count; i++) {
		samples[i] = (int32_t)strtoul(cursor, &end, 10);
		cursor = end;
	}
	*frequency = (uint32_t)parsed_frequency;
	*duty_percent = (uint8_t)parsed_duty;
	*sample_count = count;
	return true;
}

bool ir_cli_universal_remote(const char *remote)
{
	static const char *const names[] = { "tv", "audio", "projector", "fan" };

	if (remote == NULL)
		return false;
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		if (ir_protocol_name_equal(remote, names[i], false))
			return true;
	}
	return false;
}

bool ir_cli_universal_signal(const char *signal)
{
	if (signal == NULL || *signal == '\0')
		return false;
	for (const unsigned char *p = (const unsigned char *)signal; *p != '\0'; p++) {
		if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
		      (*p >= '0' && *p <= '9') || *p == '_' || *p == '-'))
			return false;
	}
	return true;
}

bool ir_cli_parse_universal(const char *command, bool *list,
                            char *remote, size_t remote_size,
                            char *signal, size_t signal_size)
{
	if (!command || !list || !remote || !signal ||
	    strncmp(command, "ir universal ", 13U) != 0)
		return false;
	const char *cursor = cli_path_token(command + 13U, remote, remote_size);
	if (!cursor) return false;
	cursor = cli_skip_spaces(cursor);
	if (strcmp(remote, "list") == 0) {
		*list = true;
		cursor = cli_path_token(cursor, remote, remote_size);
		return cursor && *cli_skip_spaces(cursor) == '\0' && ir_cli_universal_remote(remote);
	}
	*list = false;
	cursor = cli_path_token(cursor, signal, signal_size);
	return cursor && *cli_skip_spaces(cursor) == '\0' &&
	       ir_cli_universal_remote(remote) && ir_cli_universal_signal(signal);
}

/* =========================================================================
 * File-name helpers
 * =========================================================================*/

bool ir_is_ir_file(const char *fname)
{
	size_t len;

	if (fname == NULL)
		return false;

	len = strlen(fname);
	if (len < 4)
		return false;

	return (strcmp(&fname[len - 3], ".ir") == 0);
}

/* =========================================================================
 * Path manipulation
 * =========================================================================*/

void ir_path_append(char *base, const char *item, size_t base_size)
{
	size_t len;

	if (base == NULL || item == NULL || base_size == 0)
		return;

	len = strlen(base);

	if (len > 0 && base[len - 1] != '/')
	{
		if (len + 1 < base_size)
		{
			base[len] = '/';
			base[len + 1] = '\0';
			len++;
		}
	}

	strncat(base, item, base_size - len - 1);
	base[base_size - 1] = '\0';
}

void ir_path_go_up(char *path)
{
	size_t len;
	int i;

	if (path == NULL)
		return;

	len = strlen(path);
	if (len == 0)
		return;

	/* Remove trailing slash */
	if (path[len - 1] == '/')
	{
		path[len - 1] = '\0';
		len--;
	}

	/* Find the last slash and truncate */
	for (i = (int)len - 1; i >= 0; i--)
	{
		if (path[i] == '/')
		{
			path[i] = '\0';
			return;
		}
	}

	/* No slash found - clear the path */
	path[0] = '\0';
}

/* =========================================================================
 * String helpers
 * =========================================================================*/

bool ir_str_contains_icase(const char *haystack, const char *needle)
{
	size_t hl, nl, i, j;
	char h, n;

	if (needle == NULL || needle[0] == '\0')
		return true;
	if (haystack == NULL)
		return false;

	hl = strlen(haystack);
	nl = strlen(needle);
	if (nl > hl)
		return false;

	for (i = 0; i <= hl - nl; i++)
	{
		bool match = true;
		for (j = 0; j < nl; j++)
		{
			h = haystack[i + j];
			n = needle[j];
			if (h >= 'A' && h <= 'Z')
				h = (char)(h + 32);
			if (n >= 'A' && n <= 'Z')
				n = (char)(n + 32);
			if (h != n)
			{
				match = false;
				break;
			}
		}
		if (match)
			return true;
	}
	return false;
}

/* =========================================================================
 * Hex byte parser
 * =========================================================================*/

#include <ctype.h>
#include <stdlib.h>

uint8_t ir_parse_hex_bytes(const char *str, uint8_t *out, uint8_t max_len)
{
	uint8_t count = 0;
	const char *p = str;

	if (str == NULL || out == NULL || max_len == 0)
		return 0;

	while (*p != '\0' && count < max_len)
	{
		while (*p == ' ' || *p == '\t')
			p++;

		if (*p == '\0')
			break;

		if (isxdigit((unsigned char)p[0]) && isxdigit((unsigned char)p[1]))
		{
			unsigned int val = 0;
			char hex[3] = { p[0], p[1], '\0' };
			val = (unsigned int)strtoul(hex, NULL, 16);
			out[count++] = (uint8_t)val;
			p += 2;
		}
		else if (isxdigit((unsigned char)p[0]))
		{
			/* Single hex digit */
			unsigned int val = 0;
			char hex[2] = { p[0], '\0' };
			val = (unsigned int)strtoul(hex, NULL, 16);
			out[count++] = (uint8_t)val;
			p += 1;
		}
		else
		{
			/* Skip invalid character */
			p++;
		}
	}

	return count;
}

uint16_t ir_parse_int32_array(const char *str, int32_t *out, uint16_t max_count)
{
	uint16_t count = 0;
	const char *p = str;
	char *end;

	if (str == NULL || out == NULL || max_count == 0)
		return 0;

	while (*p != '\0' && count < max_count)
	{
		while (*p == ' ' || *p == '\t')
			p++;

		if (*p == '\0')
			break;

		out[count] = (int32_t)strtol(p, &end, 10);

		if (end == p)
		{
			p++;
			continue;
		}

		count++;
		p = end;
	}

	return count;
}

/* =========================================================================
 * KV-reader block parser
 * =========================================================================*/

bool ir_cmd_parse(const ir_block_reader_t *ops, void *ctx, ir_universal_cmd_t *cmd)
{
	bool got_name    = false;
	bool got_type    = false;
	bool is_parsed   = false;
	bool is_raw_type = false;

	if (ops == NULL || ctx == NULL || cmd == NULL)
		return false;

	memset(cmd, 0, sizeof(ir_universal_cmd_t));

	while (ops->next(ctx))
	{
		if (ops->is_sep(ctx))
			break; /* end of this signal block */

		if (!ops->parse_kv(ctx))
			continue;

		const char *k = ops->get_key(ctx);
		const char *v = ops->get_value(ctx);

		if (strcmp(k, "name") == 0)
		{
			strncpy(cmd->name, v, IR_CMD_NAME_MAX_LEN - 1);
			cmd->name[IR_CMD_NAME_MAX_LEN - 1] = '\0';
			got_name = true;
		}
		else if (strcmp(k, "type") == 0)
		{
			got_type = true;
			if (strcmp(v, "parsed") == 0)
			{
				is_parsed   = true;
				is_raw_type = false;
			}
			else if (strcmp(v, "raw") == 0)
			{
				is_parsed   = false;
				is_raw_type = true;
			}
		}
		else if (strcmp(k, "protocol") == 0 && is_parsed)
		{
			cmd->protocol = ir_map_flipper_protocol(v);
		}
		else if (strcmp(k, "address") == 0 && is_parsed)
		{
			uint8_t hex_buf[4];
			uint8_t n = ir_parse_hex_bytes(v, hex_buf, 4);
			cmd->address = (n >= 2) ? (uint16_t)(hex_buf[0] | ((uint16_t)hex_buf[1] << 8))
			                        : (uint16_t)hex_buf[0];
		}
		else if (strcmp(k, "command") == 0 && is_parsed)
		{
			uint8_t hex_buf[4];
			uint8_t n = ir_parse_hex_bytes(v, hex_buf, 4);
			cmd->command = (n >= 2) ? (uint16_t)(hex_buf[0] | ((uint16_t)hex_buf[1] << 8))
			                        : (uint16_t)hex_buf[0];
		}
		else if (strcmp(k, "frequency") == 0 && is_raw_type)
		{
			cmd->raw_freq = (uint32_t)strtoul(v, NULL, 10);
		}
		else if (strcmp(k, "data") == 0 && is_raw_type)
		{
			const char *p = v;
			uint16_t count = 0;
			while (*p)
			{
				while (*p == ' ')
					p++;
				if (*p == '\0')
					break;
				count++;
				while (*p && *p != ' ')
					p++;
			}
			cmd->raw_count = count;
		}
	}

	if (got_name && got_type)
	{
		if (is_parsed && cmd->protocol != 0)
		{
			cmd->is_raw = false;
			cmd->flags  = 0;
			cmd->valid  = true;
			return true;
		}
		if (is_raw_type && cmd->raw_freq > 0)
		{
			cmd->is_raw = true;
			cmd->valid  = true;
			return true;
		}
	}

	return false;
}

bool ir_cli_parse_decode(const char *command, ir_cli_decode_request_t *request)
{
    const char *p;
    if (command == NULL || request == NULL)
        return false;
    memset(request, 0, sizeof(*request));
    if (strncmp(command, "ir decode", 9U) != 0 ||
        (command[9] != ' ' && command[9] != '\t'))
        return false;
    p = command + 9U;
    while (*p == ' ' || *p == '\t') p++;
    p = cli_path_token(p, request->input, sizeof(request->input));
    if (p == NULL)
        return false;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '\0') {
        p = cli_path_token(p, request->output, sizeof(request->output));
        if (p == NULL)
            return false;
        while (*p == ' ' || *p == '\t') p++;
    }
    return *p == '\0' && strcmp(request->input, request->output) != 0;
}
