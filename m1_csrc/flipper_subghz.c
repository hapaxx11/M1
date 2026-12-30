/* See COPYING.txt for license details. */

/*
 * flipper_subghz.c
 *
 * Flipper Zero .sub file format parser for Sub-GHz signals
 *
 * M1 Project
 */

/*************************** I N C L U D E S **********************************/

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "flipper_subghz.h"
#include "m1_sub_ghz.h"
#include "subghz_psa_bruteforce.h"
#include "subghz_renault_v1_bruteforce.h"
#include "subghz_honda_v6.h"
#include "subghz_honda_v9.h"
#include "subghz_continental.h"
#include "subghz_honda_v10.h"
#include "subghz_datsun_lada.h"
#include "subghz_toyota_foxfw.h"
#include "subghz_audi_v3.h"
#include "subghz_suzuki_ts002.h"
#include "subghz_alps_fwb1u545.h"
#include "subghz_astrostart_2000.h"
#include "subghz_compustar_1wg3r.h"
#include "subghz_audiovox_pro_oe3b.h"
#include "subghz_urmet.h"
#include "subghz_hitag2_rke.h"

/*************************** D E F I N E S ************************************/

/* FLIPPER_SUBGHZ_RAW_FILETYPE is defined in flipper_subghz.h */
#define FLIPPER_SUBGHZ_KEY_FILETYPE      "Flipper SubGhz Key File"
#define FLIPPER_SUBGHZ_MIN_VERSION       1

/* M1 native .sgh format — filetype prefix and type keywords */
#define M1_SUBGHZ_FILETYPE_PREFIX        "M1 SubGHz"
#define M1_SUBGHZ_NOISE_TYPE             "NOISE"    /* RAW recording */
#define M1_SUBGHZ_PACKET_TYPE            "PACKET"   /* Decoded/key file */

/* Maximum number of int32 samples to parse from a single RAW_Data line */
#define SUBGHZ_LINE_SAMPLES_MAX          256

//************************** S T R U C T U R E S *******************************

/***************************** V A R I A B L E S ******************************/

/********************* F U N C T I O N   P R O T O T Y P E S ******************/

static int subghz_strcasecmp(const char *a, const char *b);
static bool subghz_parse_raw(flipper_file_t *ctx, flipper_subghz_signal_t *out);
static void subghz_parse_counter_mode(const char *value,
                                      flipper_subghz_signal_t *out)
{
	const bool nice = subghz_strcasecmp(out->protocol, "Nice FloR-S") == 0;
	out->nice_counter_replay = false;
	if (subghz_strcasecmp(value, "Static") == 0)
	{
		out->counter_mode = FLIPPER_SUBGHZ_COUNTER_MODE_STATIC;
		out->nice_counter_replay = nice;
	}
	else if (nice)
	{
		char *end;
		const unsigned long mode = strtoul(value, &end, 10);
		out->counter_mode = end != value && *end == '\0' && mode <= 0xFFu
		                        ? (uint8_t)mode
		                        : FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT;
	}
	else
	{
		out->counter_mode = FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT;
	}
}

static bool subghz_parse_key(flipper_file_t *ctx, flipper_subghz_signal_t *out);
static bool m1sgh_parse_raw(flipper_file_t *ctx, flipper_subghz_signal_t *out);
static bool m1sgh_parse_packet(flipper_file_t *ctx, flipper_subghz_signal_t *out);
static const char *stristr(const char *haystack, const char *needle);

static bool subghz_allow_single_byte_key_2(const char *protocol)
{
	return protocol != NULL &&
	       (subghz_strcasecmp(protocol, "Alutech AT-4N") == 0 ||
	        subghz_strcasecmp(protocol, "Microchip-HCS361") == 0 ||
	        subghz_strcasecmp(protocol, "Microchip-HCS362") == 0 ||
	        subghz_strcasecmp(protocol, "Renault 1-Button") == 0 ||
	        subghz_strcasecmp(protocol, "Kia Mobis") == 0 ||
	        subghz_strcasecmp(protocol, "Isuzu Rolling") == 0 ||
	        subghz_strcasecmp(protocol, "Mazda V1") == 0 ||
	        subghz_strcasecmp(protocol, "Suzuki TS002") == 0);
}

static bool subghz_parse_key_2(const char *value, uint64_t *key_2,
                               bool allow_single_byte)
{
	uint8_t key_bytes[9];
	uint8_t count;
	uint8_t i;
	uint64_t v = 0;

	if (key_2 == NULL)
		return false;

	/* Auxiliary fields are 1..8 bytes; keep all bytes big-endian. */
	count = ff_parse_hex_bytes(value, key_bytes, sizeof(key_bytes));
	if (count < (allow_single_byte ? 1 : 2) || count > 8)
		return false;

	for (i = 0; i < count; i++)
		v = (v << 8) | key_bytes[i];
	(void)allow_single_byte;
	*key_2 = v;
	return true;
}

/* Format the low key_2_len bytes of key_2 as "AA BB[ ...]" (big-endian). */
static void subghz_format_key_2(char *buf, size_t size, uint64_t key_2,
                                uint8_t key_2_len)
{
	uint8_t n = 0;

	if (key_2_len > 8)
		key_2_len = 8;
	for (uint8_t i = 0; i < key_2_len; i++)
	{
		int w = snprintf(buf + n, size - n, "%s%02X",
		                 i == 0 ? "" : " ",
		                 (unsigned int)((key_2 >> (8 * (key_2_len - 1 - i))) & 0xFF));
		if (w <= 0 || (size_t)w >= size - n)
			break;
		n += (uint8_t)w;
	}
}

static void subghz_format_key_data(char *buf, size_t size, uint64_t key,
                                     uint64_t tail, uint8_t bits, bool tail_first)
{
	uint8_t n = 0;
	const uint8_t tail_bytes = (bits - 64u) / 8u;
	for (uint8_t i = 0; i < (bits + 7u) / 8u; i++)
	{
		uint8_t value;
		if (tail_first)
			value = i < tail_bytes ? (uint8_t)(tail >> (8u * (tail_bytes - 1u - i)))
			                       : (uint8_t)(key >> (56u - 8u * (i - tail_bytes)));
		else
			value = i < 8u ? (uint8_t)(key >> (56u - 8u * i))
			               : (uint8_t)(tail >> (bits - 8u * (i + 1u)));
		int w = snprintf(buf + n, size - n, "%s%02X", i == 0u ? "" : " ", value);
		if (w <= 0 || (size_t)w >= size - n)
			break;
		n += (uint8_t)w;
	}
}

static void subghz_format_honda_v9_data(char *buf, size_t size,
                                             uint64_t key, uint64_t tail,
                                             uint8_t bits)
{
	uint8_t raw[17];
	for (uint8_t i = 0; i < 8u; i++)
	{
		raw[i] = key >> (56u - 8u * i);
		raw[i + 8u] = tail >> (56u - 8u * i);
	}
	raw[16] = subghz_honda_v9_received_crc(key, tail, bits);
	uint8_t n = 0;
	for (uint8_t i = 0; i < 17u; i++)
	{
		int w = snprintf(buf + n, size - n, "%s%02X", i == 0u ? "" : " ", raw[i]);
		if (w <= 0 || (size_t)w >= size - n)
			break;
		n += (uint8_t)w;
	}
}

static bool subghz_write_urmet_capture(flipper_file_t *ff,
                                       const flipper_subghz_key_capture_t *capture)
{
	if (!capture->urmet_raw || capture->urmet_raw_len < 16u ||
	    capture->urmet_raw_len > URMET_MAX_BYTES)
		return false;
	char raw_text[URMET_MAX_BYTES * 3u];
	int pos = 0;
	for (uint8_t i = 0; i < capture->urmet_raw_len; i++)
		pos += snprintf(raw_text + pos, sizeof(raw_text) - (size_t)pos,
		                i + 1u == capture->urmet_raw_len ? "%02X" : "%02X ",
		                capture->urmet_raw[i]);
	if (!ff_write_kv_str(ff, "Raw", raw_text))
		return false;
	uint8_t gaps[URMET_MAX_GAPS];
	const uint16_t gap_count = urmet_build_gaps(capture->urmet_raw,
	                                            capture->urmet_raw_len, gaps);
	if (gap_count < 2u)
		return false;
	char gap_text[URMET_MAX_GAPS * 3u];
	pos = 0;
	for (uint16_t i = 0; i < gap_count; i++)
		pos += snprintf(gap_text + pos, sizeof(gap_text) - (size_t)pos,
		                i + 1u == gap_count ? "%02X" : "%02X ", gaps[i]);
	return ff_write_kv_str(ff, "Gaps", gap_text);
}

static bool subghz_write_hitag2_capture(flipper_file_t *ff,
                                        const flipper_subghz_key_capture_t *capture)
{
	SubGhzHitag2RkeSignal signal;
	if (!subghz_hitag2_rke_validate_fields(capture->key,
	        (uint32_t)capture->key_2, &signal))
		return false;
	if (!ff_write_kv_uint32(ff, "Ks", (uint32_t)capture->key_2))
		return false;
	uint8_t raw[13];
	subghz_hitag2_rke_frame_data(signal.serial, signal.button, signal.counter,
	                             (uint32_t)capture->key_2, raw);
	char text[40];
	int pos = 0;
	for (uint8_t i = 0; i < 13u; i++)
		pos += snprintf(text + pos, sizeof(text) - (size_t)pos,
		                i == 12u ? "%02X" : "%02X ", raw[i]);
	return ff_write_kv_str(ff, "Data", text);
}

static void subghz_parse_protocol_type(const char *value,
                                      flipper_subghz_signal_t *out)
{
	char *end;
	unsigned long parsed;

	if (value == NULL || out == NULL)
		return;

	parsed = strtoul(value, &end, 0);
	if (end != value && *end == '\0' && parsed <= UINT32_MAX)
	{
		out->protocol_type = (uint32_t)parsed;
		out->has_protocol_type = true;
	}
}

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/*============================================================================*/
/**
 * @brief  Case-insensitive string comparison (portable)
 */
static int subghz_strcasecmp(const char *a, const char *b)
{
	while (*a && *b)
	{
		int ca = tolower((unsigned char)*a);
		int cb = tolower((unsigned char)*b);
		if (ca != cb)
			return ca - cb;
		a++;
		b++;
	}
	return (unsigned char)*a - (unsigned char)*b;
}

/*============================================================================*/
/**
 * @brief  Parse a raw Sub-GHz file body after header validation
 */
static bool subghz_parse_raw(flipper_file_t *ctx, flipper_subghz_signal_t *out)
{
	int32_t line_samples[SUBGHZ_LINE_SAMPLES_MAX];
	uint16_t line_count;
	uint16_t i;

	out->type = FLIPPER_SUBGHZ_TYPE_RAW;
	out->raw_count = 0;

	while (ff_read_line(ctx))
	{
		if (ff_is_separator(ctx))
			continue;

		if (!ff_parse_kv(ctx))
			continue;

		if (subghz_strcasecmp(ff_get_key(ctx), "Frequency") == 0)
		{
			out->frequency = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Preset") == 0)
		{
			strncpy(out->preset, ff_get_value(ctx), FLIPPER_SUBGHZ_PRESET_MAX_LEN - 1);
			out->preset[FLIPPER_SUBGHZ_PRESET_MAX_LEN - 1] = '\0';
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Protocol") == 0)
		{
			strncpy(out->protocol, ff_get_value(ctx), FLIPPER_SUBGHZ_PROTO_MAX_LEN - 1);
			out->protocol[FLIPPER_SUBGHZ_PROTO_MAX_LEN - 1] = '\0';
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "RAW_Data") == 0)
		{
			/* Parse the int32 samples from this line and append to raw_data */
			line_count = ff_parse_int32_array(ff_get_value(ctx),
			                                  line_samples,
			                                  SUBGHZ_LINE_SAMPLES_MAX);

			for (i = 0; i < line_count && out->raw_count < FLIPPER_SUBGHZ_RAW_MAX_SAMPLES; i++)
			{
				/* Clamp int32 values to int16 range */
				int32_t val = line_samples[i];
				if (val > 32767)
					val = 32767;
				else if (val < -32768)
					val = -32768;

				out->raw_data[out->raw_count++] = (int16_t)val;
			}
		}
	}

	return (out->raw_count > 0);
}

static bool subghz_parse_raw_frame(const char *value, flipper_subghz_signal_t *out,
                                   uint8_t expected_len)
{
    uint8_t raw[40] = {0};
    const uint8_t count = ff_parse_hex_bytes(value, raw, expected_len);
    if (count != expected_len)
        return false;
    out->raw_len = expected_len;
    out->key_2 = 0;
    if ((subghz_strcasecmp(out->protocol, "Elero") == 0 ||
         subghz_strcasecmp(out->protocol, "Somfy-IOHC") == 0) &&
        expected_len == out->bit_count / 8u)
    {
        for (uint8_t i = 0; i < expected_len; i++)
            out->raw_tail[i] = raw[i];
        for (uint8_t i = expected_len - 8u; i < expected_len; i++)
            out->key_2 = (out->key_2 << 8) | raw[i];
    }
    else if (subghz_strcasecmp(out->protocol, "HondaV2&V3") == 0 && expected_len == 15u)
    {
        for (uint8_t i = 0; i < 15u; i++)
            out->raw_tail[i] = raw[i];
        for (uint8_t i = 6; i < 14u; i++)
            out->key_2 = (out->key_2 << 8) | raw[i];
    }
    else if (subghz_strcasecmp(out->protocol, "Lexus V0") == 0 && expected_len == 28u)
    {
        for (uint8_t i = 0; i < 28u; i++)
            out->raw_tail[i] = raw[i];
    }
    else if (subghz_strcasecmp(out->protocol, "Honda V5") == 0 && expected_len == 22u)
    {
        for (uint8_t i = 8u; i < 16u; i++)
            out->key_2 = (out->key_2 << 8) | raw[i];
        for (uint8_t i = 0; i < 6u; i++)
            out->raw_tail[i] = raw[16u + i];
    }
    else
    {
        for (uint8_t i = 8u; i < expected_len; i++)
            out->key_2 = (out->key_2 << 8) | raw[i];
    }
    out->has_key_2 = true;
        if (subghz_strcasecmp(out->protocol, "Continental RKE") == 0 ||
        subghz_strcasecmp(out->protocol, "Continental-KR5V2X") == 0)
    {
        uint64_t raw_key = 0;
        for (uint8_t i = 0; i < 8u; i++)
            raw_key = (raw_key << 8) | raw[i];
        out->has_crc = out->key == raw_key;
    }
    else if (subghz_strcasecmp(out->protocol, "Alps FWB1U545") == 0 ||
             subghz_strcasecmp(out->protocol, "Alps-FWB1U545") == 0)
    {
        uint64_t raw_key = 0;
        for (uint8_t i = 1; i < 9u; i++)
            raw_key = (raw_key << 8) | raw[i];
        out->has_crc = out->key == raw_key;
    }
return true;
}

/*============================================================================*/
/**
 * @brief  Parse a key/parsed Sub-GHz file body after header validation
 */
static bool subghz_parse_installer_code(const char *value,
                                        flipper_subghz_signal_t *out)
{
	uint8_t bytes[2];
	if (!value || !out || ff_parse_hex_bytes(value, bytes, 2) != 2)
		return false;
	out->installer_code = ((uint16_t)bytes[0] << 8) | bytes[1];
	out->has_installer_code = true;
	return true;
}

static bool subghz_parse_key(flipper_file_t *ctx, flipper_subghz_signal_t *out)
{
	out->type = FLIPPER_SUBGHZ_TYPE_PARSED;

	while (ff_read_line(ctx))
	{
		if (ff_is_separator(ctx))
			continue;

		if (!ff_parse_kv(ctx))
			continue;

		if (subghz_strcasecmp(ff_get_key(ctx), "Frequency") == 0)
		{
			out->frequency = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Preset") == 0)
		{
			strncpy(out->preset, ff_get_value(ctx), FLIPPER_SUBGHZ_PRESET_MAX_LEN - 1);
			out->preset[FLIPPER_SUBGHZ_PRESET_MAX_LEN - 1] = '\0';
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Protocol") == 0)
		{
			strncpy(out->protocol, ff_get_value(ctx), FLIPPER_SUBGHZ_PROTO_MAX_LEN - 1);
			out->protocol[FLIPPER_SUBGHZ_PROTO_MAX_LEN - 1] = '\0';
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Bit") == 0)
		{
			out->bit_count = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Key") == 0)
		{
			/* Key is in format "00 00 00 00 07 04 D0 03" (8 hex bytes, big-endian) */
			uint8_t key_bytes[8];
			uint8_t count;
			uint8_t i;

			memset(key_bytes, 0, sizeof(key_bytes));
			count = ff_parse_hex_bytes(ff_get_value(ctx), key_bytes, 8);

			out->key = 0;
			for (i = 0; i < count && i < 8; i++)
			{
				out->key = (out->key << 8) | key_bytes[i];
			}
			if (subghz_strcasecmp(out->protocol, "BMW CAS3") == 0 && count != 8u)
				out->bit_count = 0;
		}
		else if ((subghz_strcasecmp(ff_get_key(ctx), "Key_2") == 0 ||
		          subghz_strcasecmp(ff_get_key(ctx), "Key2") == 0) &&
		         out->bit_count == 82u &&
		         (subghz_strcasecmp(out->protocol, "Renault V1") == 0 ||
		          subghz_strcasecmp(out->protocol, "Renault V1 (ARF)") == 0))
		{
			out->key_2 = strtoul(ff_get_value(ctx), NULL, 10) & 0x3FFFFu;
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Key_2") == 0 ||
		         subghz_strcasecmp(ff_get_key(ctx), "Key2") == 0)
		{
			/* Accept 1–8 bytes and retain the complete auxiliary word. */
			if (subghz_parse_key_2(ff_get_value(ctx), &out->key_2,
				                   subghz_allow_single_byte_key_2(out->protocol)))
				out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Ks") == 0 &&
	         subghz_strcasecmp(out->protocol, "Hitag2") == 0)
	{
		out->key_2 = strtoul(ff_get_value(ctx), NULL, 0);
		out->has_key_2 = true;
	}
	else if (subghz_strcasecmp(ff_get_key(ctx), "CRC") == 0 &&
	         subghz_strcasecmp(out->protocol, "Fiat Ducato V0") == 0)
		{
			out->key_2 = strtoul(ff_get_value(ctx), NULL, 10) & 0x7Fu;
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Hdr") == 0 &&
		         subghz_strcasecmp(out->protocol, "VAG Polo") == 0)
		{
			out->key_2 = strtoul(ff_get_value(ctx), NULL, 10) & 0xFFFFu;
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Extra") == 0 &&
		         subghz_strcasecmp(out->protocol, "MARELLI") == 0)
		{
			out->key_2 = strtoul(ff_get_value(ctx), NULL, 10);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data2") == 0 &&
		         (subghz_strcasecmp(out->protocol, "Renault V2") == 0 ||
		          subghz_strcasecmp(out->protocol, "Renault/xHorse V4") == 0))
		{
			char *end;
			const unsigned long tail = strtoul(ff_get_value(ctx), &end, 10);
			if (end != ff_get_value(ctx) && *end == '\0')
			{
				out->key_2 = tail &
			    (subghz_strcasecmp(out->protocol, "Renault/xHorse V4") == 0
			        ? 0xFFFFFFu : 0x3FFFFu);
				out->has_key_2 = true;
			}
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data") == 0 &&
		         (subghz_strcasecmp(out->protocol, "Continental RKE") == 0 ||
		          subghz_strcasecmp(out->protocol, "Continental-KR5V2X") == 0))
		{
			uint8_t raw[14];
			if (ff_parse_hex_bytes(ff_get_value(ctx), raw, 14) == 14)
			{
				uint64_t key = 0;
				for (uint8_t i = 0; i < 8u; i++)
					key = (key << 8) | raw[i];
				out->has_crc = out->key == key;
				out->key_2 = 0;
				for (uint8_t i = 8u; i < 14u; i++)
					out->key_2 = (out->key_2 << 8) | raw[i];
				out->has_key_2 = true;
				out->raw_len = 14;
			}
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data") == 0 &&
		         subghz_strcasecmp(out->protocol, "Mitsubishi V1") == 0)
		{
			(void)ff_get_value(ctx);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data") == 0 &&
		         subghz_strcasecmp(out->protocol, "Honda V9") == 0)
		{
			uint8_t raw[17];
			if (ff_parse_hex_bytes(ff_get_value(ctx), raw, 17) == 17)
			{
				uint64_t key = 0;
				uint64_t tail = 0;
				for (uint8_t i = 0; i < 8u; i++)
				{
					key = (key << 8) | raw[i];
					tail = (tail << 8) | raw[i + 8u];
				}
				const bool matches = out->key == key;
				out->key = key;
				out->key_2 = tail;
				out->has_key_2 = true;
				out->crc = raw[16];
				out->has_crc = matches;
			}
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data") == 0)
	{
		if (subghz_strcasecmp(out->protocol, "Nice FloR-S") == 0 && out->bit_count == 72u)
		{
			char *end;
			const uint32_t tail = strtoul(ff_get_value(ctx), &end, 0) & 0xFFFFFu;
			if (end != ff_get_value(ctx))
			{
				out->key = ((out->key & 0xFFFFFFFFFFFFFULL) << 12) | ((tail >> 8) & 0xFFFu);
				out->key_2 = tail & 0xFFu;
				out->has_key_2 = true;
			}
		}
		else if (subghz_parse_key_2(ff_get_value(ctx), &out->key_2, false))
			out->has_key_2 = true;
	}
	else if (subghz_strcasecmp(ff_get_key(ctx), "IC") == 0)
	{
		(void)subghz_parse_installer_code(ff_get_value(ctx), out);
	}
	else if (subghz_strcasecmp(ff_get_key(ctx), "Raw") == 0 &&
	         subghz_strcasecmp(out->protocol, "Datsun Lada") == 0)
	{
		uint8_t raw[11];
		if (ff_parse_hex_bytes(ff_get_value(ctx), raw, 11) == 11)
		{
			out->key = 0;
			for (uint8_t i = 0; i < 8u; i++)
				out->key = (out->key << 8) | raw[10u - i];
			out->key_2 = ((uint32_t)raw[2] << 16) | ((uint32_t)raw[1] << 8) | raw[0];
			out->has_key_2 = true;
			out->raw_len = 11;
		}
	}
	else if (subghz_strcasecmp(ff_get_key(ctx), "Raw") == 0)
		{
			const uint8_t expected = subghz_strcasecmp(out->protocol, "Fiat V2") == 0 ? 14u :
			                         subghz_strcasecmp(out->protocol, "Ford V3") == 0 ? 13u :
                                 subghz_strcasecmp(out->protocol, "Somfy-IOHC") == 0 &&
                                 out->bit_count >= 88u && out->bit_count <= 272u &&
                                 (out->bit_count & 7u) == 0u ? out->bit_count / 8u :
                                 subghz_strcasecmp(out->protocol, "Elero") == 0 &&
                                 out->bit_count >= 232u && out->bit_count <= 320u &&
                                 (out->bit_count & 7u) == 0u ? out->bit_count / 8u :
                                 subghz_strcasecmp(out->protocol, "HondaV2&V3") == 0 &&
                                 out->bit_count == 120u ? 15u :
                                 subghz_strcasecmp(out->protocol, "Lexus V0") == 0 &&
                                 out->bit_count == 224u ? 28u :
                                 subghz_strcasecmp(out->protocol, "Honda V5") == 0 &&
                                 out->bit_count == 168u ? 22u :
		                         (subghz_strcasecmp(out->protocol, "Continental RKE") == 0 ||
		                          subghz_strcasecmp(out->protocol, "Continental-KR5V2X") == 0) ? 14u :
		                         (subghz_strcasecmp(out->protocol, "Alps FWB1U545") == 0 ||
		                          subghz_strcasecmp(out->protocol, "Alps-FWB1U545") == 0) ? 10u : 0u;
			if (expected == 10u)
				out->raw_len = 0xFFu;
			if (expected != 0u)
				(void)subghz_parse_raw_frame(ff_get_value(ctx), out, expected);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Serial") == 0)
		{
			out->serial = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Btn") == 0)
		{
			out->button = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if ((subghz_strcasecmp(ff_get_key(ctx), "Cnt") == 0 ||
		         subghz_strcasecmp(ff_get_key(ctx), "Counter") == 0))
		{
			out->counter = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "HopHi") == 0 &&
		         subghz_strcasecmp(out->protocol, "Mitsubishi V1") == 0)
		{
			out->key_2 = (out->key_2 & 0xFFFFFFFFu) |
			             ((uint64_t)strtoul(ff_get_value(ctx), NULL, 10) << 32);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "HopLo") == 0 &&
		         subghz_strcasecmp(out->protocol, "Mitsubishi V1") == 0)
		{
			out->key_2 = (out->key_2 & 0xFFFFFFFF00000000ULL) |
			             strtoul(ff_get_value(ctx), NULL, 10);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Tail") == 0 &&
		         (subghz_strcasecmp(out->protocol, "Honda V7") == 0 ||
		          subghz_strcasecmp(out->protocol, "Honda V10") == 0 ||
		          subghz_strcasecmp(out->protocol, "Toyota") == 0 ||
		          subghz_strcasecmp(out->protocol, "Toyota (FoxFW)") == 0))
		{
			out->key_2 = strtoul(ff_get_value(ctx), NULL, 10) &
			    (subghz_strcasecmp(out->protocol, "Honda V7") == 0 ? 0xFFFFFFu : UINT32_MAX);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "CRC") == 0 &&
		         (subghz_strcasecmp(out->protocol, "Honda V7") == 0 ||
		          subghz_strcasecmp(out->protocol, "Honda V9") == 0))
		{
			out->crc = strtoul(ff_get_value(ctx), NULL, 10);
			out->has_crc = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Chk") == 0 &&
		         subghz_strcasecmp(out->protocol, "Audi V3") == 0)
		{
			out->crc = strtoul(ff_get_value(ctx), NULL, 10);
			out->has_crc = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "TailHi") == 0 &&
		         subghz_strcasecmp(out->protocol, "Honda V9") == 0)
		{
			out->key_2 = (out->key_2 & 0xFFFFFFFFu) |
			             ((uint64_t)strtoul(ff_get_value(ctx), NULL, 10) << 32);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "TailLo") == 0 &&
		         subghz_strcasecmp(out->protocol, "Honda V9") == 0)
		{
			out->key_2 = (out->key_2 & 0xFFFFFFFF00000000ULL) |
			             strtoul(ff_get_value(ctx), NULL, 10);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "DataHi") == 0)
		{
			uint8_t bytes[8];
			if (ff_parse_hex_bytes(ff_get_value(ctx), bytes, 8) == 8)
			{
				out->key_2 = 0;
				for (uint8_t i = 0; i < 8u; i++)
					out->key_2 = (out->key_2 << 8) | bytes[i];
				out->has_key_2 = true;
			}
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Preamble") == 0)
		{
			out->variant = (uint8_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Variant") == 0)
		{
			out->variant = (uint8_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Type") == 0)
		{
			subghz_parse_protocol_type(ff_get_value(ctx), out);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "TE") == 0)
		{
			out->te = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Repeat") == 0)
		{
			uint32_t repeat = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
			out->repeat = repeat <= 255u ? repeat : 0u;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Manufacture") == 0)
		{
			/* KeeLoq-family manufacturer-key name — carried
			 * through load → SignalSettings → save_key_with_manufacture
			 * so the saved file's Manufacture line is preserved across
			 * round-trip edits. */
			strncpy(out->manufacture, ff_get_value(ctx),
			        FLIPPER_SUBGHZ_MANUF_MAX_LEN - 1);
			out->manufacture[FLIPPER_SUBGHZ_MANUF_MAX_LEN - 1] = '\0';
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "CounterMode") == 0)
		{
			/* KeeLoq uses Increment/Static. Nice also accepts KAT's numeric
			 * counter transitions; Static remains exact-counter replay. */
			(void)subghz_parse_counter_mode(ff_get_value(ctx), out);
		}
	}

	return (out->frequency > 0 && out->protocol[0] != '\0');
}

/*============================================================================*/
/**
 * @brief  Parse an M1 native .sgh RAW (NOISE) file body.
 *
 * M1 native RAW files store unsigned pulse durations in "Data:" lines.
 * Values are converted to alternating signed format (mark/space) so the
 * offline decode engine (which expects Flipper-style alternating int16_t)
 * can process them.  The first sample is assumed to be a mark (positive).
 */
static bool m1sgh_parse_raw(flipper_file_t *ctx, flipper_subghz_signal_t *out)
{
	int32_t line_samples[SUBGHZ_LINE_SAMPLES_MAX];
	uint16_t line_count;
	uint16_t i;
	bool positive = true; /* first pulse assumed to be mark (high) */

	out->type = FLIPPER_SUBGHZ_TYPE_RAW;
	out->raw_count = 0;

	while (ff_read_line(ctx))
	{
		if (ff_is_separator(ctx))
			continue;

		if (!ff_parse_kv(ctx))
			continue;

		if (subghz_strcasecmp(ff_get_key(ctx), "Frequency") == 0)
		{
			out->frequency = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Modulation") == 0)
		{
			/* Store modulation in preset field for info screen display */
			strncpy(out->preset, ff_get_value(ctx), FLIPPER_SUBGHZ_PRESET_MAX_LEN - 1);
			out->preset[FLIPPER_SUBGHZ_PRESET_MAX_LEN - 1] = '\0';
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data") == 0)
		{
			/* Parse unsigned pulse durations; convert to alternating signed */
			line_count = ff_parse_int32_array(ff_get_value(ctx),
			                                  line_samples,
			                                  SUBGHZ_LINE_SAMPLES_MAX);

			for (i = 0; i < line_count && out->raw_count < FLIPPER_SUBGHZ_RAW_MAX_SAMPLES; i++)
			{
				int32_t val = line_samples[i];
				if (val < 0) val = -val;   /* ensure positive (M1 stores unsigned) */
				if (val > 32767) val = 32767;

				/* Alternate sign: positive = mark (high), negative = space (low) */
				out->raw_data[out->raw_count++] = positive ? (int16_t)val : -(int16_t)val;
				positive = !positive;
			}
		}
	}

	return (out->raw_count > 0);
}

/*============================================================================*/
/**
 * @brief  Parse an M1 native .sgh PACKET file body.
 *
 * M1 packet files use "Modulation:" (not Flipper's "Preset:"), "Bits:" (not
 * "Bit:"), and a "Payload:" field (0x-prefixed hex key) and "BT:" (bit time).
 * All fields are extracted so callers can use key and te from the result.
 */
static bool m1sgh_parse_packet(flipper_file_t *ctx, flipper_subghz_signal_t *out)
{
	out->type = FLIPPER_SUBGHZ_TYPE_PARSED;

	while (ff_read_line(ctx))
	{
		if (ff_is_separator(ctx))
			continue;

		if (!ff_parse_kv(ctx))
			continue;

		if (subghz_strcasecmp(ff_get_key(ctx), "Frequency") == 0)
		{
			out->frequency = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Modulation") == 0)
		{
			/* M1 uses "Modulation:" where Flipper uses "Preset:" */
			strncpy(out->preset, ff_get_value(ctx), FLIPPER_SUBGHZ_PRESET_MAX_LEN - 1);
			out->preset[FLIPPER_SUBGHZ_PRESET_MAX_LEN - 1] = '\0';
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Protocol") == 0)
		{
			strncpy(out->protocol, ff_get_value(ctx), FLIPPER_SUBGHZ_PROTO_MAX_LEN - 1);
			out->protocol[FLIPPER_SUBGHZ_PROTO_MAX_LEN - 1] = '\0';
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Bits") == 0)
		{
			/* M1 uses "Bits:" where Flipper uses "Bit:" */
			out->bit_count = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Payload") == 0)
		{
			/* 0x-prefixed big-endian hex key, e.g. "0x0000000052A12E00" */
			out->key = (uint64_t)strtoull(ff_get_value(ctx), NULL, 16);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "BT") == 0)
		{
			/* M1 uses "BT:" (bit time) where Flipper uses "TE:" */
			out->te = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Repeat") == 0)
		{
			uint32_t repeat = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
			out->repeat = repeat <= 255u ? repeat : 0u;
		}
		else if ((subghz_strcasecmp(ff_get_key(ctx), "Key_2") == 0 ||
		          subghz_strcasecmp(ff_get_key(ctx), "Key2") == 0) &&
		         out->bit_count == 82u &&
		         (subghz_strcasecmp(out->protocol, "Renault V1") == 0 ||
		          subghz_strcasecmp(out->protocol, "Renault V1 (ARF)") == 0))
		{
			out->key_2 = strtoul(ff_get_value(ctx), NULL, 10) & 0x3FFFFu;
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Key_2") == 0 ||
		         subghz_strcasecmp(ff_get_key(ctx), "Key2") == 0)
		{
			if (subghz_parse_key_2(ff_get_value(ctx), &out->key_2,
				                   subghz_allow_single_byte_key_2(out->protocol)))
				out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Ks") == 0 &&
	         subghz_strcasecmp(out->protocol, "Hitag2") == 0)
	{
		out->key_2 = strtoul(ff_get_value(ctx), NULL, 0);
		out->has_key_2 = true;
	}
	else if (subghz_strcasecmp(ff_get_key(ctx), "CRC") == 0 &&
	         subghz_strcasecmp(out->protocol, "Fiat Ducato V0") == 0)
		{
			out->key_2 = strtoul(ff_get_value(ctx), NULL, 10) & 0x7Fu;
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Hdr") == 0 &&
		         subghz_strcasecmp(out->protocol, "VAG Polo") == 0)
		{
			out->key_2 = strtoul(ff_get_value(ctx), NULL, 10) & 0xFFFFu;
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Extra") == 0 &&
		         subghz_strcasecmp(out->protocol, "MARELLI") == 0)
		{
			out->key_2 = strtoul(ff_get_value(ctx), NULL, 10);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data2") == 0 &&
		         (subghz_strcasecmp(out->protocol, "Renault V2") == 0 ||
		          subghz_strcasecmp(out->protocol, "Renault/xHorse V4") == 0))
		{
			char *end;
			const unsigned long tail = strtoul(ff_get_value(ctx), &end, 10);
			if (end != ff_get_value(ctx) && *end == '\0')
			{
				out->key_2 = tail &
			    (subghz_strcasecmp(out->protocol, "Renault/xHorse V4") == 0
			        ? 0xFFFFFFu : 0x3FFFFu);
				out->has_key_2 = true;
			}
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data") == 0 &&
		         (subghz_strcasecmp(out->protocol, "Continental RKE") == 0 ||
		          subghz_strcasecmp(out->protocol, "Continental-KR5V2X") == 0))
		{
			uint8_t raw[14];
			if (ff_parse_hex_bytes(ff_get_value(ctx), raw, 14) == 14)
			{
				uint64_t key = 0;
				for (uint8_t i = 0; i < 8u; i++)
					key = (key << 8) | raw[i];
				out->has_crc = out->key == key;
				out->key_2 = 0;
				for (uint8_t i = 8u; i < 14u; i++)
					out->key_2 = (out->key_2 << 8) | raw[i];
				out->has_key_2 = true;
				out->raw_len = 14;
			}
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data") == 0 &&
		         subghz_strcasecmp(out->protocol, "Mitsubishi V1") == 0)
		{
			(void)ff_get_value(ctx);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data") == 0 &&
		         subghz_strcasecmp(out->protocol, "Honda V9") == 0)
		{
			uint8_t raw[17];
			if (ff_parse_hex_bytes(ff_get_value(ctx), raw, 17) == 17)
			{
				uint64_t key = 0;
				uint64_t tail = 0;
				for (uint8_t i = 0; i < 8u; i++)
				{
					key = (key << 8) | raw[i];
					tail = (tail << 8) | raw[i + 8u];
				}
				const bool matches = out->key == key;
				out->key = key;
				out->key_2 = tail;
				out->has_key_2 = true;
				out->crc = raw[16];
				out->has_crc = matches;
			}
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Data") == 0)
	{
		if (subghz_strcasecmp(out->protocol, "Nice FloR-S") == 0 && out->bit_count == 72u)
		{
			char *end;
			const uint32_t tail = strtoul(ff_get_value(ctx), &end, 0) & 0xFFFFFu;
			if (end != ff_get_value(ctx))
			{
				out->key = ((out->key & 0xFFFFFFFFFFFFFULL) << 12) | ((tail >> 8) & 0xFFFu);
				out->key_2 = tail & 0xFFu;
				out->has_key_2 = true;
			}
		}
		else if (subghz_parse_key_2(ff_get_value(ctx), &out->key_2, false))
			out->has_key_2 = true;
	}
	else if (subghz_strcasecmp(ff_get_key(ctx), "CounterMode") == 0)
	{
		(void)subghz_parse_counter_mode(ff_get_value(ctx), out);
	}
	else if (subghz_strcasecmp(ff_get_key(ctx), "IC") == 0)
	{
		(void)subghz_parse_installer_code(ff_get_value(ctx), out);
	}
	else if (subghz_strcasecmp(ff_get_key(ctx), "Raw") == 0 &&
	         subghz_strcasecmp(out->protocol, "Datsun Lada") == 0)
	{
		uint8_t raw[11];
		if (ff_parse_hex_bytes(ff_get_value(ctx), raw, 11) == 11)
		{
			out->key = 0;
			for (uint8_t i = 0; i < 8u; i++)
				out->key = (out->key << 8) | raw[10u - i];
			out->key_2 = ((uint32_t)raw[2] << 16) | ((uint32_t)raw[1] << 8) | raw[0];
			out->has_key_2 = true;
			out->raw_len = 11;
		}
	}
	else if (subghz_strcasecmp(ff_get_key(ctx), "Raw") == 0)
		{
			const uint8_t expected = subghz_strcasecmp(out->protocol, "Fiat V2") == 0 ? 14u :
			                         subghz_strcasecmp(out->protocol, "Ford V3") == 0 ? 13u :
                                 subghz_strcasecmp(out->protocol, "Somfy-IOHC") == 0 &&
                                 out->bit_count >= 88u && out->bit_count <= 272u &&
                                 (out->bit_count & 7u) == 0u ? out->bit_count / 8u :
                                 subghz_strcasecmp(out->protocol, "Elero") == 0 &&
                                 out->bit_count >= 232u && out->bit_count <= 320u &&
                                 (out->bit_count & 7u) == 0u ? out->bit_count / 8u :
                                 subghz_strcasecmp(out->protocol, "HondaV2&V3") == 0 &&
                                 out->bit_count == 120u ? 15u :
                                 subghz_strcasecmp(out->protocol, "Lexus V0") == 0 &&
                                 out->bit_count == 224u ? 28u :
                                 subghz_strcasecmp(out->protocol, "Honda V5") == 0 &&
                                 out->bit_count == 168u ? 22u :
		                         (subghz_strcasecmp(out->protocol, "Continental RKE") == 0 ||
		                          subghz_strcasecmp(out->protocol, "Continental-KR5V2X") == 0) ? 14u :
		                         (subghz_strcasecmp(out->protocol, "Alps FWB1U545") == 0 ||
		                          subghz_strcasecmp(out->protocol, "Alps-FWB1U545") == 0) ? 10u : 0u;
			if (expected == 10u)
				out->raw_len = 0xFFu;
			if (expected != 0u)
				(void)subghz_parse_raw_frame(ff_get_value(ctx), out, expected);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Serial") == 0)
		{
			out->serial = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Btn") == 0)
		{
			out->button = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if ((subghz_strcasecmp(ff_get_key(ctx), "Cnt") == 0 ||
		         subghz_strcasecmp(ff_get_key(ctx), "Counter") == 0))
		{
			out->counter = (uint32_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "HopHi") == 0 &&
		         subghz_strcasecmp(out->protocol, "Mitsubishi V1") == 0)
		{
			out->key_2 = (out->key_2 & 0xFFFFFFFFu) |
			             ((uint64_t)strtoul(ff_get_value(ctx), NULL, 10) << 32);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "HopLo") == 0 &&
		         subghz_strcasecmp(out->protocol, "Mitsubishi V1") == 0)
		{
			out->key_2 = (out->key_2 & 0xFFFFFFFF00000000ULL) |
			             strtoul(ff_get_value(ctx), NULL, 10);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Tail") == 0 &&
		         (subghz_strcasecmp(out->protocol, "Honda V7") == 0 ||
		          subghz_strcasecmp(out->protocol, "Honda V10") == 0 ||
		          subghz_strcasecmp(out->protocol, "Toyota") == 0 ||
		          subghz_strcasecmp(out->protocol, "Toyota (FoxFW)") == 0))
		{
			out->key_2 = strtoul(ff_get_value(ctx), NULL, 10) &
			    (subghz_strcasecmp(out->protocol, "Honda V7") == 0 ? 0xFFFFFFu : UINT32_MAX);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "CRC") == 0 &&
		         (subghz_strcasecmp(out->protocol, "Honda V7") == 0 ||
		          subghz_strcasecmp(out->protocol, "Honda V9") == 0))
		{
			out->crc = strtoul(ff_get_value(ctx), NULL, 10);
			out->has_crc = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Chk") == 0 &&
		         subghz_strcasecmp(out->protocol, "Audi V3") == 0)
		{
			out->crc = strtoul(ff_get_value(ctx), NULL, 10);
			out->has_crc = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "TailHi") == 0 &&
		         subghz_strcasecmp(out->protocol, "Honda V9") == 0)
		{
			out->key_2 = (out->key_2 & 0xFFFFFFFFu) |
			             ((uint64_t)strtoul(ff_get_value(ctx), NULL, 10) << 32);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "TailLo") == 0 &&
		         subghz_strcasecmp(out->protocol, "Honda V9") == 0)
		{
			out->key_2 = (out->key_2 & 0xFFFFFFFF00000000ULL) |
			             strtoul(ff_get_value(ctx), NULL, 10);
			out->has_key_2 = true;
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "DataHi") == 0)
		{
			uint8_t bytes[8];
			if (ff_parse_hex_bytes(ff_get_value(ctx), bytes, 8) == 8)
			{
				out->key_2 = 0;
				for (uint8_t i = 0; i < 8u; i++)
					out->key_2 = (out->key_2 << 8) | bytes[i];
				out->has_key_2 = true;
			}
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Preamble") == 0)
		{
			out->variant = (uint8_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Variant") == 0)
		{
			out->variant = (uint8_t)strtoul(ff_get_value(ctx), NULL, 10);
		}
		else if (subghz_strcasecmp(ff_get_key(ctx), "Type") == 0)
		{
			subghz_parse_protocol_type(ff_get_value(ctx), out);
		}
	}

	return (out->frequency > 0);
}

/*============================================================================*/
/**
 * @brief  Load a .sub file (either RAW or Key format)
 * @param  path  file path on FatFs filesystem
 * @param  out   output signal structure
 * @return true on success
 */
bool flipper_subghz_load(const char *path, flipper_subghz_signal_t *out)
{
	flipper_file_t *ffp;
#define ff (*ffp)
	bool result = false;
	char filetype_val[48]; /* saved before version read overwrites ff.value */
	char version_val[16];  /* saved before next read may overwrite it */

	if (path == NULL || out == NULL)
		return false;

	memset(out, 0, sizeof(flipper_subghz_signal_t));

	/* Keep the 1 KiB+ file context off small CLI/caller stacks. */
	ffp = malloc(sizeof(*ffp));
	if (!ffp) return false;
	if (!ff_open(&ff, path))
	{
		free(ffp);
		return false;
	}

	/* Read and check Filetype line */
	if (!ff_read_line(&ff) || !ff_parse_kv(&ff))
	{
	ff_close(&ff);
		free(ffp);
		return false;
	}

	if (strcmp(ff_get_key(&ff), "Filetype") != 0)
	{
		ff_close(&ff);
		free(ffp);
		return false;
	}

	/* Save filetype value — the next read will overwrite ff.value */
	strncpy(filetype_val, ff_get_value(&ff), sizeof(filetype_val) - 1);
	filetype_val[sizeof(filetype_val) - 1] = '\0';

	/* Check Version line */
	if (!ff_read_line(&ff) || !ff_parse_kv(&ff))
	{
		ff_close(&ff);
		free(ffp);
		return false;
	}

	if (strcmp(ff_get_key(&ff), "Version") != 0)
	{
		ff_close(&ff);
		free(ffp);
		return false;
	}

	/* Save version value — ff.value may be overwritten on next read */
	strncpy(version_val, ff_get_value(&ff), sizeof(version_val) - 1);
	version_val[sizeof(version_val) - 1] = '\0';

	/* Determine file format from filetype + version strings.
	 * The cursor is now positioned after Version:, ready for body parsers.
	 * No close/reopen needed — filetype_val already carries the sub-type. */
	if (strcmp(version_val, "1") == 0 || strcmp(version_val, "2") == 0)
	{
		/* Flipper .sub format — RAW vs Key is encoded in filetype_val */
		if (strstr(filetype_val, "RAW") != NULL)
			result = subghz_parse_raw(&ff, out);
		else
			result = subghz_parse_key(&ff, out);
	}
	else if (flipper_subghz_is_m1_native_header(filetype_val, version_val))
	{
		/* M1 native .sgh format — sub-type (NOISE/PACKET) is in filetype_val */
		if (strstr(filetype_val, M1_SUBGHZ_NOISE_TYPE) != NULL)
			result = m1sgh_parse_raw(&ff, out);
		else if (strstr(filetype_val, M1_SUBGHZ_PACKET_TYPE) != NULL)
			result = m1sgh_parse_packet(&ff, out);
		/* else: unknown M1 format variant — result stays false */

		/* Mark as native so callers can bypass the conversion/temp-file path */
		if (result)
			out->is_m1_native = true;
	}

	if (result && strcmp(out->protocol, "Honda V7") == 0 &&
	    (!out->has_key_2 || !out->has_crc || out->crc != (out->key_2 >> 16)))
		result = false;
	if (result && strcmp(out->protocol, "Honda V9") == 0)
	{
		if (!out->has_key_2 || !out->has_crc ||
		    !subghz_honda_v9_validate_frame(out->key, out->key_2,
		                                    out->crc, out->bit_count))
			result = false;
		else
		{
			out->serial = (((out->key >> 48) & 0xFFu) << 12) |
			              (((out->key >> 40) & 0xFFu) << 4) |
			              (((out->key >> 32) & 0xFFu) >> 4);
			out->button = out->key_2 >> 56;
			out->counter = (out->key_2 >> 16) & 0xFFFFu;
		}
	}
	if (result &&
	    (strcmp(out->protocol, "Continental RKE") == 0 ||
	     strcmp(out->protocol, "Continental-KR5V2X") == 0))
	{
		out->serial = out->key >> 32;
		out->button = (out->key >> 20) & 0x0Fu;
		if (out->raw_len == 14u)
		{
			if (!out->has_crc || !subghz_continental_validate_frame(out->key,
			    out->key_2, &(SubGhzContinentalSignal){0}))
				result = false;
			else
			{
				out->bit_count = 112;
				out->counter = ((out->key & 0xFFu) << 8) | (out->key_2 >> 40);
			}
		}
	}
	if (result &&
	    (strcmp(out->protocol, "Alps FWB1U545") == 0 ||
	     strcmp(out->protocol, "Alps-FWB1U545") == 0))
	{
	    if (out->bit_count != 76u || (out->raw_len != 0u && out->raw_len != 10u))
		result = false;
	    else
	    {
		const uint64_t foxfw_key = out->key;
		uint16_t extra = (foxfw_key & 0xFFu) << 4;
		if (out->raw_len == 10u)
		{
		    if (!out->has_crc || (out->key_2 & 0x0Fu) != 0u)
			result = false;
		    extra = out->key_2 >> 4;
		}
		SubGhzAlpsFwb1u545Signal signal;
		if (result && !subghz_alps_fwb1u545_validate(
		    (0x55ULL << 56) | (foxfw_key >> 8), extra, &signal))
		    result = false;
		else if (result)
		{
		    strcpy(out->protocol, "Alps-FWB1U545");
		    out->key = signal.data;
		    out->key_2 = signal.extra;
		    out->has_key_2 = true;
		    out->serial = signal.serial;
		    out->button = signal.button;
		    out->counter = signal.counter;
		}
	    }
	}
	if (result &&
	    (strcmp(out->protocol, "AstroStart 2000") == 0 ||
	     strcmp(out->protocol, "Astrostart-2000") == 0))
	{
	    SubGhzAstrostartSignal signal;
	    if (out->bit_count != 52u ||
	        !subghz_astrostart_validate(out->key, &signal))
		result = false;
	    else
	    {
		strcpy(out->protocol, "Astrostart-2000");
		out->serial = signal.serial;
		out->button = signal.button;
	    }
	}
	if (result &&
	    (strcmp(out->protocol, "Compustar") == 0 ||
	     strcmp(out->protocol, "Compustar-1WG3R") == 0))
	{
	    SubGhzCompustarSignal signal;
	    if (out->bit_count != 36u ||
	        !subghz_compustar_validate_key(out->key, &signal))
		result = false;
	    else
	    {
		strcpy(out->protocol, "Compustar-1WG3R");
		out->bit_count = 35;
		out->key = signal.data;
		out->key_2 = signal.extra;
		out->has_key_2 = true;
		out->serial = signal.serial;
		out->button = signal.button;
	    }
	}
	if (result &&
	    (strcmp(out->protocol, "Audiovox PRO") == 0 ||
	     strcmp(out->protocol, "Audiovox-PROOE3B") == 0))
	{
	    SubGhzAudiovoxSignal signal;
	    if (out->bit_count != 25u || !subghz_audiovox_validate(out->key, &signal))
		result = false;
	    else
	    {
		strcpy(out->protocol, "Audiovox-PROOE3B");
		out->serial = signal.serial;
		out->button = signal.button;
	    }
	}
	if (result && strcmp(out->protocol, "Hitag2") == 0)
	{
	    SubGhzHitag2RkeSignal signal;
	    if (out->bit_count != 103u || !out->has_key_2 ||
	        !subghz_hitag2_rke_validate_fields(out->key, out->key_2, &signal))
		result = false;
	    else
	    {
		out->key_2 = signal.extra;
		out->serial = signal.serial;
		out->button = signal.button;
		out->counter = signal.counter;
	    }
	}
	if (result && strcmp(out->protocol, "Datsun Lada") == 0)
	{
		SubGhzDatsunLadaSignal signal;
		if (out->bit_count != 88u || out->raw_len != 11u ||
		    !subghz_datsun_lada_read_frame(out->key, out->key_2, &signal))
			result = false;
		else
		{
			out->serial = signal.serial;
			out->button = signal.button;
			out->counter = signal.counter;
		}
	}
	if (result && strcmp(out->protocol, "Renault/xHorse V4") == 0)
	{
		out->serial = out->key >> 32;
		out->button = (out->key >> 28) & 0x0Fu;
		out->counter = (((out->key >> 24) & 3u) << 6) | ((out->key >> 18) & 0x3Fu);
	}
	if (result && out->bit_count == 82u &&
	    (strcmp(out->protocol, "Renault V1") == 0 ||
	     strcmp(out->protocol, "Renault V1 (ARF)") == 0))
	{
		if (!out->has_key_2)
			result = false;
		else
		{
			strcpy(out->protocol, "Renault V1 (ARF)");
			out->serial = out->key >> 40;
			out->button = out->key >> 32;
			out->counter = (out->key >> 24) & 0xFFu;
			out->key_2 = (out->key_2 & 0x3FFFFu) | ((uint32_t)out->variant << 24);
		}
	}
	if (result &&
	    (strcmp(out->protocol, "Toyota") == 0 ||
	     strcmp(out->protocol, "Toyota (FoxFW)") == 0) &&
	    out->bit_count != 56u && out->bit_count <= 68u)
	{
		if (out->bit_count < 66u)
			result = false;
		else
		{
			strcpy(out->protocol, "Toyota (FoxFW)");
			out->serial = (out->key >> 4) & 0x0FFFFFFFu;
			out->button = out->key & 0x0Fu;
			out->counter = subghz_toyota_foxfw_variant_of_button(out->button);
		}
	}
	if (result && strcmp(out->protocol, "Suzuki TS002") == 0)
	{
		SubGhzSuzukiTs002Signal signal;
		if (out->bit_count != 72u || !out->has_key_2 ||
		    !subghz_suzuki_ts002_read_key(out->key, out->key_2, &signal))
			result = false;
		else
		{
			out->serial = signal.serial;
			out->button = signal.button;
			out->counter = signal.counter;
		}
	}
	if (result && strcmp(out->protocol, "BMW CAS3") == 0)
	{
		if (out->bit_count < 64u || out->bit_count > 128u ||
		    (out->bit_count > 64u && !out->has_key_2))
			result = false;
		else
		{
			out->serial = out->key >> 32;
			out->button = 0;
			out->counter = 0;
		}
	}
	if (result && strcmp(out->protocol, "Audi V3") == 0)
	{
		if (out->bit_count != 96u)
			result = false;
		else
		{
			const uint32_t full_counter = out->counter & 0xFFFFFFu;
			const uint8_t check = out->has_crc ? out->crc : 0;
			out->key_2 = ((uint64_t)full_counter << 8) | check;
			if (subghz_audi_v3_bcm2_key_file(out->key, full_counter, check))
				out->key_2 |= SUBGHZ_AUDI_V3_BCM2_FLAG;
			out->has_key_2 = true;
			out->serial = 0;
			out->button = out->key >> 56;
			out->counter = full_counter & 0xFFFFu;
		}
	}
	if (result && strcmp(out->protocol, "BMW/Mini V3") == 0)
	{
		if (out->bit_count != 64u)
			result = false;
		else
		{
			out->serial = (out->key >> 40) & 0xFFFFu;
			out->button = out->key >> 56;
			out->counter = out->key & 0xFFu;
		}
	}
	if (result && strcmp(out->protocol, "BMW V2") == 0)
	{
		if (out->bit_count != 56u)
			result = false;
		else
		{
			out->serial = (out->key >> 24) & 0xFFFFFFu;
			out->button = 0;
			out->counter = (out->key >> 8) & 0xFFFFu;
		}
	}
	if (result && strcmp(out->protocol, "Mazda V2") == 0)
	{
		out->serial = 0;
		out->button = out->key >> 56;
		out->counter = (out->key >> 19) & 0xFFu;
		out->key_2 = 0;
		out->has_key_2 = false;
	}
	if (result && strcmp(out->protocol, "Mitsubishi V1") == 0)
	{
		out->serial = out->key >> 32;
		out->button = (out->key >> 20) & 0x0Fu;
		out->counter = (out->key >> 10) & 0x3FFu;
	}
	if (result && strcmp(out->protocol, "Honda V10") == 0)
	{
		if (out->bit_count != 96u || !out->has_key_2 ||
		    !subghz_honda_v10_validate_key(out->key, out->key_2))
			result = false;
		else
		{
			out->serial = (((out->key >> 56) & 0xFFu) << 16) |
			              (((out->key >> 48) & 0xFFu) << 8) | ((out->key >> 40) & 0xFFu);
			out->button = ((out->key >> 32) & 0xFFu) >> 4;
			out->counter = 0xFFFFFFu ^ ((out->key >> 8) & 0xFFFFFFu);
		}
	}
	if (result && strcmp(out->protocol, "Honda V6") == 0)
	{
		uint64_t block;
		if (!subghz_honda_v6_unpack_key(out->key, out->key_2, out->bit_count,
		                                out->variant, &block))
			result = false;
		else
		{
			out->key = block;
			out->bit_count = 64;
		}
	}
	if (result && strcmp(out->protocol, "MARELLI") == 0)
	{
		out->serial = (uint32_t)(out->key >> 16);
		out->button = (out->key >> 12) & 0x0Fu;
		out->counter = (out->key >> 3) & 0x1Fu;
	}
	ff_close(&ff);
	free(ffp);
	return result;
#undef ff
}

bool flipper_subghz_load_key_file(const char *path, flipper_subghz_key_file_t *out)
{
	if (out == NULL)
		return false;
	memset(out, 0, sizeof(*out));

	/* The full parser owns 16 KiB of raw-sample storage only for this call. */
	flipper_subghz_signal_t *signal = malloc(sizeof(*signal));
	if (signal == NULL)
		return false;
	const bool result = flipper_subghz_load(path, signal) &&
	                    signal->type == FLIPPER_SUBGHZ_TYPE_PARSED;
	if (result)
	{
		out->type = signal->type;
		out->frequency = signal->frequency;
		strncpy(out->preset, signal->preset, sizeof(out->preset) - 1);
		strncpy(out->protocol, signal->protocol, sizeof(out->protocol) - 1);
		out->bit_count = signal->bit_count;
		out->key = signal->key;
		out->te = signal->te;
		out->repeat = signal->repeat;
		out->serial = signal->serial;
		out->button = signal->button;
		out->counter = signal->counter;
		strncpy(out->manufacture, signal->manufacture, sizeof(out->manufacture) - 1);
		out->counter_mode = signal->counter_mode;
		out->key_2 = signal->key_2;
		out->has_key_2 = signal->has_key_2;
		out->crc = signal->crc;
		out->has_crc = signal->has_crc;
		out->raw_len = signal->raw_len;
		memcpy(out->raw_tail, signal->raw_tail, sizeof(out->raw_tail));
		out->variant = signal->variant;
		out->protocol_type = signal->protocol_type;
		out->has_protocol_type = signal->has_protocol_type;
		out->installer_code = signal->installer_code;
		out->has_installer_code = signal->has_installer_code;
		out->nice_counter_replay = signal->nice_counter_replay;
		out->is_m1_native = signal->is_m1_native;
	}
	free(signal);
	return result;
}

/*============================================================================*/
/**
 * @brief  Test whether header strings indicate an M1 native .sgh file.
 *
 * This is a pure-logic helper extracted for testability.  Flipper .sub files
 * use integer version strings ("1", "2"); M1 native .sgh files use the
 * firmware version (e.g., "0.8", "0.9") and always contain "M1 SubGHz" in
 * the Filetype value.
 *
 * @param  filetype_val  Value string from the Filetype: line
 * @param  version_val   Value string from the Version: line
 * @return true if the header indicates M1 native .sgh format
 */
bool flipper_subghz_is_m1_native_header(const char *filetype_val,
                                         const char *version_val)
{
	if (filetype_val == NULL || version_val == NULL)
		return false;

	/* Flipper format uses integer version strings "1" or "2" */
	if (strcmp(version_val, "1") == 0 || strcmp(version_val, "2") == 0)
		return false;

	/* M1 native format always has "M1 SubGHz" in the filetype */
	return strstr(filetype_val, M1_SUBGHZ_FILETYPE_PREFIX) != NULL;
}

/*============================================================================*/
/**
 * @brief  Lightweight header probe — reads only the first few header lines.
 *
 * Opens the file, reads Filetype/Version (to detect M1-native vs Flipper),
 * then scans subsequent lines for Frequency and Preset/Modulation.  Closes
 * the file immediately after; no Data: lines are loaded.
 *
 * This is used by the playlist scene so that each entry can be classified
 * without the 16 KB overhead of a full flipper_subghz_signal_t.
 *
 * @param  path  file path on FatFs filesystem
 * @param  out   probe result (set to zero on failure)
 * @return true if the file was opened and a valid frequency was found
 */
bool flipper_subghz_probe(const char *path, flipper_subghz_probe_t *out)
{
	flipper_file_t *ffp;
#define ff (*ffp)
	char filetype_val[48];
	char version_val[16];
	bool done_freq = false;
	bool done_mod  = false;

	if (path == NULL || out == NULL)
		return false;

	memset(out, 0, sizeof(*out));
	out->modulation = MODULATION_OOK; /* safe default */

	/* Keep the 1 KiB+ file context off small CLI/caller stacks. */
	ffp = malloc(sizeof(*ffp));
	if (!ffp) return false;
	if (!ff_open(&ff, path))
	{
		free(ffp);
		return false;
	}

	/* Filetype line */
	if (!ff_read_line(&ff) || !ff_parse_kv(&ff) ||
	    strcmp(ff_get_key(&ff), "Filetype") != 0)
	{
		ff_close(&ff);
		free(ffp);
		return false;
	}
	strncpy(filetype_val, ff_get_value(&ff), sizeof(filetype_val) - 1);
	filetype_val[sizeof(filetype_val) - 1] = '\0';

	/* Version line */
	if (!ff_read_line(&ff) || !ff_parse_kv(&ff) ||
	    strcmp(ff_get_key(&ff), "Version") != 0)
	{
		ff_close(&ff);
		free(ffp);
		return false;
	}
	strncpy(version_val, ff_get_value(&ff), sizeof(version_val) - 1);
	version_val[sizeof(version_val) - 1] = '\0';

	out->is_m1_native = flipper_subghz_is_m1_native_header(filetype_val, version_val);
	/* NOISE: M1 "NOISE" or Flipper "RAW" */
	out->is_noise = (strstr(filetype_val, M1_SUBGHZ_NOISE_TYPE) != NULL ||
	                 strstr(filetype_val, "RAW") != NULL);

	/* Scan remaining header lines for Frequency and Preset/Modulation.
	 * Stop at the first Data/RAW_Data/Key line (body data). */
	while (ff_read_line(&ff) && !(done_freq && done_mod))
	{
		if (ff_is_separator(&ff))
			continue;

		if (!ff_parse_kv(&ff))
			continue;

		const char *key = ff_get_key(&ff);
		const char *val = ff_get_value(&ff);

		if (!done_freq && subghz_strcasecmp(key, "Frequency") == 0)
		{
			out->frequency = (uint32_t)strtoul(val, NULL, 10);
			done_freq = true;
		}
		else if (!done_mod && (subghz_strcasecmp(key, "Preset") == 0 ||
		                       subghz_strcasecmp(key, "Modulation") == 0))
		{
			out->modulation = flipper_subghz_preset_to_modulation(val);
			if (out->modulation == MODULATION_UNKNOWN)
				out->modulation = MODULATION_OOK;
			done_mod = true;
		}
		else if (subghz_strcasecmp(key, "Key") == 0 ||
		         subghz_strcasecmp(key, "Data") == 0 ||
		         subghz_strcasecmp(key, "RAW_Data") == 0)
		{
			break; /* entered body — stop scanning */
		}
	}

	ff_close(&ff);
	free(ffp);
	return (out->frequency > 0);
#undef ff
}


bool flipper_subghz_save(const char *path, const flipper_subghz_signal_t *sig)
{
	flipper_file_t ff;
	bool result = true;

	if (path == NULL || sig == NULL)
		return false;

	if (!ff_open_write(&ff, path))
		return false;

	/* Write header */
	if (sig->type == FLIPPER_SUBGHZ_TYPE_RAW)
	{
		result = ff_write_kv_str(&ff, "Filetype", FLIPPER_SUBGHZ_RAW_FILETYPE);
	}
	else
	{
		result = ff_write_kv_str(&ff, "Filetype", FLIPPER_SUBGHZ_KEY_FILETYPE);
	}

	if (result)
		result = ff_write_kv_uint32(&ff, "Version", 1);

	if (result)
		result = ff_write_kv_uint32(&ff, "Frequency", sig->frequency);

	if (result && sig->preset[0] != '\0')
		result = ff_write_kv_str(&ff, "Preset", sig->preset);

	if (result && sig->protocol[0] != '\0')
		result = ff_write_kv_str(&ff, "Protocol", sig->protocol);

	if (result && sig->type == FLIPPER_SUBGHZ_TYPE_RAW)
	{
		/* Write RAW_Data lines, splitting at reasonable line lengths */
		uint16_t i = 0;
		char buf[FF_VALUE_MAX_LEN];

		while (i < sig->raw_count && result)
		{
			int pos = 0;
			uint16_t line_start = i;

			while (i < sig->raw_count)
			{
				int written = snprintf(&buf[pos], sizeof(buf) - (size_t)pos,
				                       "%s%d",
				                       (i > line_start) ? " " : "",
				                       (int)sig->raw_data[i]);

				if (written < 0 || (pos + written) >= (int)(sizeof(buf) - 8))
					break;

				pos += written;
				i++;
			}
			buf[pos] = '\0';

			result = ff_write_kv_str(&ff, "RAW_Data", buf);
		}
	}
	else if (result && sig->type == FLIPPER_SUBGHZ_TYPE_PARSED)
	{
		char key_str[32];

		if (result)
			result = ff_write_kv_uint32(&ff, "Bit", sig->bit_count);

		/* Write Key as 8-byte big-endian hex */
		if (result)
		{
			snprintf(key_str, sizeof(key_str),
			         "%02X %02X %02X %02X %02X %02X %02X %02X",
			         (unsigned int)((sig->key >> 56) & 0xFF),
			         (unsigned int)((sig->key >> 48) & 0xFF),
			         (unsigned int)((sig->key >> 40) & 0xFF),
			         (unsigned int)((sig->key >> 32) & 0xFF),
			         (unsigned int)((sig->key >> 24) & 0xFF),
			         (unsigned int)((sig->key >> 16) & 0xFF),
			         (unsigned int)((sig->key >> 8) & 0xFF),
			         (unsigned int)(sig->key & 0xFF));
			result = ff_write_kv_str(&ff, "Key", key_str);
		}

		if (result && sig->raw_len > 0)
		{
			uint8_t raw[40] = {0};
			char raw_str[124];
			for (uint8_t i = 0; i < 8u; i++)
				raw[i] = (uint8_t)(sig->key >> (56u - i * 8u));
			if ((strcmp(sig->protocol, "Elero") == 0 ||
                 strcmp(sig->protocol, "Somfy-IOHC") == 0) &&
                sig->raw_len == sig->bit_count / 8u)
            {
                for (uint8_t i = 0; i < sig->raw_len; i++)
                    raw[i] = sig->raw_tail[i];
            }
            else if (strcmp(sig->protocol, "HondaV2&V3") == 0 && sig->raw_len == 15u)
            {
                for (uint8_t i = 0; i < 15u; i++)
                    raw[i] = sig->raw_tail[i];
            }
            else if (strcmp(sig->protocol, "Lexus V0") == 0 && sig->raw_len == 28u)
            {
                for (uint8_t i = 0; i < 28u; i++)
                    raw[i] = sig->raw_tail[i];
            }
            else if (strcmp(sig->protocol, "Honda V5") == 0 && sig->raw_len == 22u)
			{
				for (uint8_t i = 8u; i < 16u; i++)
					raw[i] = (uint8_t)(sig->key_2 >> ((15u - i) * 8u));
				for (uint8_t i = 0; i < 6u; i++)
					raw[16u + i] = sig->raw_tail[i];
			}
			else
			{
				for (uint8_t i = 8u; i < sig->raw_len; i++)
				raw[i] = (uint8_t)(sig->key_2 >> ((sig->raw_len - 1u - i) * 8u));
			}
			int pos = 0;
			for (uint8_t i = 0; i < sig->raw_len; i++)
				pos += snprintf(raw_str + pos, sizeof(raw_str) - (size_t)pos,
				                i + 1u == sig->raw_len ? "%02X" : "%02X ", raw[i]);
			result = ff_write_kv_str(&ff, "Raw", raw_str);
			if (result && strcmp(sig->protocol, "Ford V3") == 0)
				result = ff_write_kv_uint32(&ff, "Variant", sig->variant);
		}

		if (result && sig->te > 0)
			result = ff_write_kv_uint32(&ff, "TE", sig->te);
		if (result && sig->repeat > 0)
			result = ff_write_kv_uint32(&ff, "Repeat", sig->repeat);
	}

	ff_close(&ff);
	return result;
}

/*============================================================================*/
/**
 * @brief  Save an M1 native .sgh PACKET file for a parsed (key) signal.
 *
 * Writes a file that can be fully loaded by flipper_subghz_load() (which now
 * maps Payload→key and BT→te) and replayed via sub_ghz_replay_flipper_file().
 * The format uses M1-specific field names (Bits/Payload/BT) so that legacy
 * M1 tools can also read it.
 *
 * @param  path  file path on FatFs filesystem
 * @param  sig   signal structure to save (must be FLIPPER_SUBGHZ_TYPE_PARSED
 *               with bit_count > 0)
 * @return true on success
 */
bool flipper_subghz_save_m1native(const char *path, const flipper_subghz_signal_t *sig)
{
	flipper_file_t ff;
	bool result = true;
	char buf[32];

	if (path == NULL || sig == NULL)
		return false;

	/* PACKET saves are only valid for parsed/key signals with payload bits. */
	if (sig->type != FLIPPER_SUBGHZ_TYPE_PARSED || sig->bit_count == 0)
		return false;

	if (!ff_open_write(&ff, path))
		return false;

	/* Header */
	result = ff_write_kv_str(&ff, "Filetype", "M1 SubGHz PACKET");

	if (result)
		result = ff_write_kv_str(&ff, "Version", "0.9");

	if (result)
		result = ff_write_kv_uint32(&ff, "Frequency", sig->frequency);

	/* Derive modulation label from Flipper preset name */
	if (result)
	{
		const char *mod;
		if (stristr(sig->preset, "FSK"))
			mod = "FSK";
		else if (stristr(sig->preset, "ASK"))
			mod = "ASK";
		else
			mod = "OOK";   /* Default: OOK for most 433 MHz remotes */
		result = ff_write_kv_str(&ff, "Modulation", mod);
	}

	if (result && sig->protocol[0] != '\0')
		result = ff_write_kv_str(&ff, "Protocol", sig->protocol);

	if (result)
		result = ff_write_kv_uint32(&ff, "Bits", sig->bit_count);

	/* Key stored as 0x-prefixed hex (big-endian 8-byte) */
	if (result)
	{
		snprintf(buf, sizeof(buf), "0x%016llX",
		         (unsigned long long)sig->key);
		result = ff_write_kv_str(&ff, "Payload", buf);
	}

	if (result && sig->raw_len > 0)
	{
		uint8_t raw[40] = {0};
		char raw_str[124];
		for (uint8_t i = 0; i < 8u; i++)
		raw[i] = (uint8_t)(sig->key >> (56u - i * 8u));
		if ((strcmp(sig->protocol, "Elero") == 0 ||
                 strcmp(sig->protocol, "Somfy-IOHC") == 0) &&
                sig->raw_len == sig->bit_count / 8u)
            {
                for (uint8_t i = 0; i < sig->raw_len; i++)
                    raw[i] = sig->raw_tail[i];
            }
            else if (strcmp(sig->protocol, "HondaV2&V3") == 0 && sig->raw_len == 15u)
            {
                for (uint8_t i = 0; i < 15u; i++)
                    raw[i] = sig->raw_tail[i];
            }
            else if (strcmp(sig->protocol, "Lexus V0") == 0 && sig->raw_len == 28u)
            {
                for (uint8_t i = 0; i < 28u; i++)
                    raw[i] = sig->raw_tail[i];
            }
            else if (strcmp(sig->protocol, "Honda V5") == 0 && sig->raw_len == 22u)
			{
				for (uint8_t i = 8u; i < 16u; i++)
					raw[i] = (uint8_t)(sig->key_2 >> ((15u - i) * 8u));
				for (uint8_t i = 0; i < 6u; i++)
					raw[16u + i] = sig->raw_tail[i];
			}
			else
			{
				for (uint8_t i = 8u; i < sig->raw_len; i++)
		raw[i] = (uint8_t)(sig->key_2 >> ((sig->raw_len - 1u - i) * 8u));
			}
		int pos = 0;
		for (uint8_t i = 0; i < sig->raw_len; i++)
		pos += snprintf(raw_str + pos, sizeof(raw_str) - (size_t)pos,
		                i + 1u == sig->raw_len ? "%02X" : "%02X ", raw[i]);
		result = ff_write_kv_str(&ff, "Raw", raw_str);
		if (result && strcmp(sig->protocol, "Ford V3") == 0)
		result = ff_write_kv_uint32(&ff, "Variant", sig->variant);
	}

	if (result && sig->te > 0)
		result = ff_write_kv_uint32(&ff, "BT", sig->te);
	if (result && sig->repeat > 0)
		result = ff_write_kv_uint32(&ff, "Repeat", sig->repeat);

	ff_close(&ff);
	return result;
}

/*============================================================================*/
/**
 * @brief  Lightweight .sub KEY save — writes from individual fields.
 *
 * Equivalent to flipper_subghz_save() for a PARSED signal but avoids the
 * need for a flipper_subghz_signal_t at the call site (and its ~16 KB
 * raw_data[] array).  All four save-path callers deal only with decoded
 * key signals and never need the raw buffer, so this is the preferred helper.
 *
 * @param  path      FatFs path for the output file
 * @param  frequency Carrier frequency in Hz
 * @param  preset    Flipper preset name (e.g. "FuriHalSubGhzPresetOok650Async")
 * @param  protocol  Protocol name string
 * @param  bit_count Number of data bits
 * @param  key       Decoded key value
 * @param  te        Timing element (0 to omit)
 * @return true on success
 */
static bool flipper_subghz_save_key_fields(const char *path, uint32_t frequency,
                              const char *preset, const char *protocol,
                              uint32_t bit_count, uint64_t key, uint32_t te,
                              uint32_t repeat, uint64_t key_2,
                              uint8_t key_2_len)
{
	flipper_file_t ff;
	bool result = true;
	char key_str[32];

	if (path == NULL)
		return false;

	if (!ff_open_write(&ff, path))
		return false;

	result = ff_write_kv_str(&ff, "Filetype", FLIPPER_SUBGHZ_KEY_FILETYPE);

	if (result)
		result = ff_write_kv_uint32(&ff, "Version", 1);

	if (result)
		result = ff_write_kv_uint32(&ff, "Frequency", frequency);

	if (result && preset && preset[0] != '\0')
		result = ff_write_kv_str(&ff, "Preset", preset);

	if (result && protocol && protocol[0] != '\0')
		result = ff_write_kv_str(&ff, "Protocol", protocol);

	if (result)
		result = ff_write_kv_uint32(&ff, "Bit", bit_count);

	if (result)
	{
		snprintf(key_str, sizeof(key_str),
		         "%02X %02X %02X %02X %02X %02X %02X %02X",
		         (unsigned int)((key >> 56) & 0xFF),
		         (unsigned int)((key >> 48) & 0xFF),
		         (unsigned int)((key >> 40) & 0xFF),
		         (unsigned int)((key >> 32) & 0xFF),
		         (unsigned int)((key >> 24) & 0xFF),
		         (unsigned int)((key >> 16) & 0xFF),
		         (unsigned int)((key >>  8) & 0xFF),
		         (unsigned int)( key        & 0xFF));
		result = ff_write_kv_str(&ff, "Key", key_str);
	}
	if (result && key_2_len > 0)
	{
		subghz_format_key_2(key_str, sizeof(key_str), key_2, key_2_len);
		result = ff_write_kv_str(&ff, "Key_2", key_str);
	}

	if (result && te > 0)
		result = ff_write_kv_uint32(&ff, "TE", te);
	if (result && repeat > 0)
		result = ff_write_kv_uint32(&ff, "Repeat", repeat);

	ff_close(&ff);
	return result;
}

bool flipper_subghz_save_key(const char *path, uint32_t frequency,
                              const char *preset, const char *protocol,
                              uint32_t bit_count, uint64_t key, uint32_t te)
{
	return flipper_subghz_save_key_fields(path, frequency, preset, protocol,
	                                      bit_count, key, te, 0, 0, 0);
}

bool flipper_subghz_save_key_repeat(const char *path, uint32_t frequency,
                                    const char *preset, const char *protocol,
                                    uint32_t bit_count, uint64_t key,
                                    uint32_t te, uint32_t repeat)
{
	return flipper_subghz_save_key_fields(path, frequency, preset, protocol,
	                                      bit_count, key, te, repeat, 0, 0);
}

/*============================================================================*/
/**
 * @brief  Variant of flipper_subghz_save_key() that also writes the
 *         `Key_2:` field — the 16-bit second key word carried by PSA
 *         captures (required to seed the PSA TEA brute-force search).
 *
 * The Key_2 line is written immediately after Key, matching the field order
 * used by ProtoPirate captures.
 */
bool flipper_subghz_save_key_with_key2(const char *path,
                                        uint32_t    frequency,
                                        const char *preset,
                                        const char *protocol,
                                        uint32_t    bit_count,
                                        uint64_t    key,
                                        uint32_t    key_2,
                                        uint8_t     key_2_len,
                                        uint32_t    te)
{
	return flipper_subghz_save_key_fields(path, frequency, preset, protocol,
	                                      bit_count, key, te, 0,
	                                      key_2, key_2_len);
}

/*============================================================================*/
/**
 * @brief  Save a PSA capture patched with the fields recovered by the TEA
 *         brute-force search (subghz_psa_bruteforce.c).
 *
 * Writes a Flipper Key file carrying the original Key/Key_2 plus the
 * recovered Serial, Btn, Cnt, Type (0x36), CRC and Seed fields — the same
 * field set the ProtoPirate reference applies to a capture after a
 * successful search.
 */
bool flipper_subghz_save_psa_recovered(const char *path,
                                        uint32_t    frequency,
                                        const char *preset,
                                        uint32_t    bit_count,
                                        uint64_t    key,
                                        uint32_t    key_2,
                                        uint32_t    te,
                                        const subghz_psa_bf_result_t *result)
{
	flipper_file_t ff;
	bool ok = true;
	char key_str[32];

	if (path == NULL || result == NULL)
		return false;

	if (!ff_open_write(&ff, path))
		return false;

	ok = ff_write_kv_str(&ff, "Filetype", FLIPPER_SUBGHZ_KEY_FILETYPE);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Version", 1);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Frequency", frequency);

	if (ok && preset && preset[0] != '\0')
		ok = ff_write_kv_str(&ff, "Preset", preset);

	if (ok)
		ok = ff_write_kv_str(&ff, "Protocol", "PSA");

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Bit", bit_count);

	if (ok)
	{
		snprintf(key_str, sizeof(key_str),
		         "%02X %02X %02X %02X %02X %02X %02X %02X",
		         (unsigned int)((key >> 56) & 0xFF),
		         (unsigned int)((key >> 48) & 0xFF),
		         (unsigned int)((key >> 40) & 0xFF),
		         (unsigned int)((key >> 32) & 0xFF),
		         (unsigned int)((key >> 24) & 0xFF),
		         (unsigned int)((key >> 16) & 0xFF),
		         (unsigned int)((key >>  8) & 0xFF),
		         (unsigned int)( key        & 0xFF));
		ok = ff_write_kv_str(&ff, "Key", key_str);
	}

	if (ok)
	{
		snprintf(key_str, sizeof(key_str), "%02X %02X",
		         (unsigned int)((key_2 >> 8) & 0xFF),
		         (unsigned int)( key_2       & 0xFF));
		ok = ff_write_kv_str(&ff, "Key_2", key_str);
	}

	if (ok && te > 0)
		ok = ff_write_kv_uint32(&ff, "TE", te);

	/* Recovered fields (ProtoPirate write-back set). */
	if (ok)
		ok = ff_write_kv_uint32(&ff, "Serial", result->serial);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Btn", result->button);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Cnt", result->counter);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Type", result->type);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "CRC", result->crc);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Seed", result->seed);

	ff_close(&ff);
	return ok;
}

/*============================================================================*/
/**
 * @brief  Save a VAG capture with the ProtoPirate field set needed to
 *         re-encrypt frames for TX (Sub_Ghz/subghz_vag_encoder.c): Key (the
 *         logical Key1, whose top byte is the manufacturer tag), `Key2:`
 *         (note: not `Key_2:` � upstream VAG uses the no-underscore name),
 *         plus Serial/Btn/Cnt/Type.
 */
bool flipper_subghz_save_vag(const char *path,
                              uint32_t    frequency,
                              const char *preset,
                              uint32_t    bit_count,
                              uint64_t    key1,
                              uint16_t    key2,
                              uint32_t    te,
                              uint32_t    serial,
                              uint8_t     button,
                              uint32_t    counter,
                              uint8_t     type)
{
	flipper_file_t ff;
	bool result = true;
	char buf[56];

	if (path == NULL)
		return false;

	if (!ff_open_write(&ff, path))
		return false;

	result = ff_write_kv_str(&ff, "Filetype", FLIPPER_SUBGHZ_KEY_FILETYPE);

	if (result)
		result = ff_write_kv_uint32(&ff, "Version", 1);

	if (result)
		result = ff_write_kv_uint32(&ff, "Frequency", frequency);

	if (result && preset && preset[0] != '\0')
		result = ff_write_kv_str(&ff, "Preset", preset);

	if (result)
		result = ff_write_kv_str(&ff, "Protocol", "VAG");

	if (result)
		result = ff_write_kv_uint32(&ff, "Bit", bit_count);

	if (result)
	{
		snprintf(buf, sizeof(buf),
		         "%02X %02X %02X %02X %02X %02X %02X %02X",
		         (unsigned int)((key1 >> 56) & 0xFF),
		         (unsigned int)((key1 >> 48) & 0xFF),
		         (unsigned int)((key1 >> 40) & 0xFF),
		         (unsigned int)((key1 >> 32) & 0xFF),
		         (unsigned int)((key1 >> 24) & 0xFF),
		         (unsigned int)((key1 >> 16) & 0xFF),
		         (unsigned int)((key1 >>  8) & 0xFF),
		         (unsigned int)( key1        & 0xFF));
		result = ff_write_kv_str(&ff, "Key", buf);
	}

	if (result)
	{
		snprintf(buf, sizeof(buf), "%02X %02X",
		         (unsigned int)((key2 >> 8) & 0xFF),
		         (unsigned int)( key2       & 0xFF));
		result = ff_write_kv_str(&ff, "Key_2", buf);
	}

	if (result && te > 0)
		result = ff_write_kv_uint32(&ff, "TE", te);

	if (result)
		result = ff_write_kv_uint32(&ff, "Serial", serial);

	if (result)
		result = ff_write_kv_uint32(&ff, "Btn", button);

	if (result)
		result = ff_write_kv_uint32(&ff, "Cnt", counter);

	if (result)
		result = ff_write_kv_uint32(&ff, "Type", type);

	result = ff_close(&ff) && result;
	return result;
}

/*============================================================================*/
/**
 * @brief  Save a Kia V6 capture with the fields needed to re-encrypt frames
 *         for TX (subghz_kia_v6_encoder.c): Key (serial<<32|counter per the
 *         decoder layout) plus Btn and Fx.
 */
bool flipper_subghz_save_kia_v6(const char *path,
                                 uint32_t    frequency,
                                 const char *preset,
                                 uint32_t    bit_count,
                                 uint64_t    key,
                                 uint32_t    te,
                                 uint8_t     button,
                                 uint8_t     fx)
{
	flipper_file_t ff;
	bool result = true;
	char key_str[32];

	if (path == NULL)
		return false;

	if (!ff_open_write(&ff, path))
		return false;

	result = ff_write_kv_str(&ff, "Filetype", FLIPPER_SUBGHZ_KEY_FILETYPE);

	if (result)
		result = ff_write_kv_uint32(&ff, "Version", 1);

	if (result)
		result = ff_write_kv_uint32(&ff, "Frequency", frequency);

	if (result && preset && preset[0] != '\0')
		result = ff_write_kv_str(&ff, "Preset", preset);

	if (result)
		result = ff_write_kv_str(&ff, "Protocol", "Kia V6");

	if (result)
		result = ff_write_kv_uint32(&ff, "Bit", bit_count);

	if (result)
	{
		snprintf(key_str, sizeof(key_str),
		         "%02X %02X %02X %02X %02X %02X %02X %02X",
		         (unsigned int)((key >> 56) & 0xFF),
		         (unsigned int)((key >> 48) & 0xFF),
		         (unsigned int)((key >> 40) & 0xFF),
		         (unsigned int)((key >> 32) & 0xFF),
		         (unsigned int)((key >> 24) & 0xFF),
		         (unsigned int)((key >> 16) & 0xFF),
		         (unsigned int)((key >>  8) & 0xFF),
		         (unsigned int)( key        & 0xFF));
		result = ff_write_kv_str(&ff, "Key", key_str);
	}

	if (result && te > 0)
		result = ff_write_kv_uint32(&ff, "TE", te);

	if (result && (uint32_t)(key >> 32) != 0)
	{
		result = ff_write_kv_uint32(&ff, "Serial", (uint32_t)(key >> 32));
		if (result)
			result = ff_write_kv_uint32(&ff, "Btn", button);
		if (result)
			result = ff_write_kv_uint32(&ff, "Cnt", (uint32_t)key);
	}
	else if (result)
	{
		result = ff_write_kv_uint32(&ff, "Btn", button);
	}

	if (result)
		result = ff_write_kv_uint32(&ff, "Fx", fx);

	result = ff_close(&ff) && result;
	return result;
}

/*============================================================================*/
/**
 * @brief  Save a Renault V1 capture patched with the seed (IV) recovered by
 *         the Hitag2 brute-force search (subghz_renault_v1_bruteforce.c).
 *
 * Writes a Flipper Key file carrying the original Key/Key_2 plus Serial, Btn,
 * Cnt (full counter reconstructed from the seed), Hop, Seed (4 hex bytes) and
 * Recovered: 01 � the field set the ProtoPirate reference applies after a
 * successful search.  The plaintext fields are sliced back out of the
 * captured frame itself (the Renault V1 wire format is cipher-free except
 * for the hop word).
 */
bool flipper_subghz_save_renault_v1_recovered(const char *path,
                                               uint32_t    frequency,
                                               const char *preset,
                                               uint32_t    bit_count,
                                               uint64_t    key,
                                               uint32_t    key_2,
                                               uint32_t    te,
                                               uint32_t    seed)
{
	flipper_file_t ff;
	bool ok = true;
	char buf[32];

	if (path == NULL)
		return false;

	uint8_t frame[11];
	subghz_renault_v1_bf_frame_from_capture(frame, key, key_2 & 0xFFFFFFu);

	uint32_t serial = 0, hop = 0;
	uint16_t cnt10 = 0;
	uint8_t  btn = 0;
	subghz_renault_v1_bf_unpack_frame(frame, &serial, &btn, &cnt10, &hop);

	if (!ff_open_write(&ff, path))
		return false;

	ok = ff_write_kv_str(&ff, "Filetype", FLIPPER_SUBGHZ_KEY_FILETYPE);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Version", 1);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Frequency", frequency);

	if (ok && preset && preset[0] != '\0')
		ok = ff_write_kv_str(&ff, "Preset", preset);

	if (ok)
		ok = ff_write_kv_str(&ff, "Protocol", "Renault V1");

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Bit", bit_count);

	if (ok)
	{
		snprintf(buf, sizeof(buf),
		         "%02X %02X %02X %02X %02X %02X %02X %02X",
		         (unsigned int)((key >> 56) & 0xFF),
		         (unsigned int)((key >> 48) & 0xFF),
		         (unsigned int)((key >> 40) & 0xFF),
		         (unsigned int)((key >> 32) & 0xFF),
		         (unsigned int)((key >> 24) & 0xFF),
		         (unsigned int)((key >> 16) & 0xFF),
		         (unsigned int)((key >>  8) & 0xFF),
		         (unsigned int)( key        & 0xFF));
		ok = ff_write_kv_str(&ff, "Key", buf);
	}

	if (ok)
	{
		subghz_format_key_2(buf, sizeof(buf), key_2, 3u);
		ok = ff_write_kv_str(&ff, "Key_2", buf);
	}

	if (ok && te > 0)
		ok = ff_write_kv_uint32(&ff, "TE", te);

	/* Recovered write-back set (ProtoPirate field formats). */
	if (ok)
		ok = ff_write_kv_uint32(&ff, "Serial", serial);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Btn", btn);

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Cnt",
		                        subghz_renault_v1_bf_counter_from_seed(seed));

	if (ok)
		ok = ff_write_kv_uint32(&ff, "Hop", hop);

	if (ok)
	{
		snprintf(buf, sizeof(buf), "%02X %02X %02X %02X",
		         (unsigned int)((seed >> 24) & 0xFF),
		         (unsigned int)((seed >> 16) & 0xFF),
		         (unsigned int)((seed >>  8) & 0xFF),
		         (unsigned int)( seed        & 0xFF));
		ok = ff_write_kv_str(&ff, "Seed", buf);
	}

	if (ok)
		ok = ff_write_kv_str(&ff, "Recovered", "01");

	ff_close(&ff);
	return ok;
}

/*============================================================================*/
/**
 * @brief  Variant of flipper_subghz_save_key() that also writes the
 *         `Manufacture:` field so the saved key can be replayed via the
 *         KeeLoq counter-mode encoder.
 *
 * Used by the create-from-scratch KeeLoq-family flow.  When
 * @p manufacture is NULL or empty the function behaves identically to
 * flipper_subghz_save_key() (no Manufacture line written).
 */
bool flipper_subghz_save_key_with_manufacture(const char *path,
                                               uint32_t    frequency,
                                               const char *preset,
                                               const char *protocol,
                                               uint32_t    bit_count,
                                               uint64_t    key,
                                               uint32_t    te,
                                               const char *manufacture)
{
	/* Thin wrapper kept for backwards-compatibility with earlier
	 * callers — defaults CounterMode to INCREMENT so no new line is
	 * written to existing files unless they go through the
	 * SignalSettings save path. */
	return flipper_subghz_save_key_full(path, frequency, preset, protocol,
	                                    bit_count, key, te, manufacture,
	                                    FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT);
}

/*============================================================================*/
/**
 * @brief  Write a Flipper Key file with both optional
 *         `Manufacture:` and `CounterMode:` fields.
 *
 * The `CounterMode:` line is only emitted when @p counter_mode is non-default
 * (i.e. STATIC).  This keeps existing saved files byte-identical
 * across re-saves that did not touch the counter-mode toggle.
 */
bool flipper_subghz_save_key_full(const char *path,
                                   uint32_t    frequency,
                                   const char *preset,
                                   const char *protocol,
                                   uint32_t    bit_count,
                                   uint64_t    key,
                                   uint32_t    te,
                                   const char *manufacture,
                                   flipper_subghz_counter_mode_t counter_mode)
{
	flipper_file_t ff;
	bool result = true;
	char key_str[32];

	if (path == NULL)
		return false;

	if (!ff_open_write(&ff, path))
		return false;

	result = ff_write_kv_str(&ff, "Filetype", FLIPPER_SUBGHZ_KEY_FILETYPE);

	if (result)
		result = ff_write_kv_uint32(&ff, "Version", 1);

	if (result)
		result = ff_write_kv_uint32(&ff, "Frequency", frequency);

	if (result && preset && preset[0] != '\0')
		result = ff_write_kv_str(&ff, "Preset", preset);

	if (result && protocol && protocol[0] != '\0')
		result = ff_write_kv_str(&ff, "Protocol", protocol);

	if (result)
		result = ff_write_kv_uint32(&ff, "Bit", bit_count);

	if (result)
	{
		snprintf(key_str, sizeof(key_str),
		         "%02X %02X %02X %02X %02X %02X %02X %02X",
		         (unsigned int)((key >> 56) & 0xFF),
		         (unsigned int)((key >> 48) & 0xFF),
		         (unsigned int)((key >> 40) & 0xFF),
		         (unsigned int)((key >> 32) & 0xFF),
		         (unsigned int)((key >> 24) & 0xFF),
		         (unsigned int)((key >> 16) & 0xFF),
		         (unsigned int)((key >>  8) & 0xFF),
		         (unsigned int)( key        & 0xFF));
		result = ff_write_kv_str(&ff, "Key", key_str);
	}

	if (result && te > 0)
		result = ff_write_kv_uint32(&ff, "TE", te);

	if (result && manufacture && manufacture[0] != '\0')
		result = ff_write_kv_str(&ff, "Manufacture", manufacture);

	if (result && counter_mode == FLIPPER_SUBGHZ_COUNTER_MODE_STATIC)
		result = ff_write_kv_str(&ff, "CounterMode", "Static");

	ff_close(&ff);
	return result;
}

static uint16_t subghz_ford_v1_crc16(const flipper_subghz_key_capture_t *capture)
{
	uint8_t raw[15] = {0};
	uint16_t remainder = 0;

	for (uint8_t i = 0; i < 7; i++)
		raw[i] = (uint8_t)(capture->key >> (48u - i * 8u));
	for (uint8_t i = 0; i < 8; i++)
		raw[7u + i] = (uint8_t)(capture->key_2 >> (56u - i * 8u));

	for (uint8_t byte = 3; byte < 15; byte++)
	{
		remainder ^= (uint16_t)raw[byte] << 8;
		for (uint8_t bit = 0; bit < 8; bit++)
		{
			remainder = (remainder & 0x8000u)
			                ? (uint16_t)((remainder << 1) ^ 0x1021u)
			                : (uint16_t)(remainder << 1);
		}
	}
	return remainder;
}

static uint32_t subghz_ford_v2_tail31(uint64_t tail_raw)
{
	uint8_t raw[5];
	for (uint8_t i = 0; i < sizeof(raw); i++)
		raw[i] = (uint8_t)(tail_raw >> (32u - i * 8u));
	return (((uint32_t)(raw[1] & 0x7Fu)) << 24) |
	       ((uint32_t)raw[2] << 16) | ((uint32_t)raw[3] << 8) | raw[4];
}

/*============================================================================*/
/**
 * @brief  Lightweight M1 native .sgh PACKET save — writes from individual fields.
 *
 * Equivalent to flipper_subghz_save_m1native() but avoids the need for a
 * flipper_subghz_signal_t at the call site.
 *
 * @param  path      FatFs path for the output file
 * @param  frequency Carrier frequency in Hz
 * @param  preset    Flipper preset name (used to derive OOK/ASK/FSK label)
 * @param  protocol  Protocol name string
 * @param  bit_count Number of data bits
 * @param  key       Decoded key value
 * @param  te        Timing element (0 to omit)
 * @return true on success
 */
static bool subghz_write_nice_metadata(flipper_file_t *ff,
                                       const flipper_subghz_key_capture_t *capture)
{
	if (!capture || !capture->protocol ||
	    strcmp(capture->protocol, "Nice FloR-S") != 0)
		return true;
	if (capture->has_installer_code)
	{
		char ic[6];
		snprintf(ic, sizeof(ic), "%04X", capture->installer_code);
		if (!ff_write_kv_str(ff, "IC", ic))
			return false;
	}
if (capture->nice_counter_replay)
		return ff_write_kv_str(ff, "CounterMode", "Static");
	return capture->counter_mode == 0u ||
	       ff_write_kv_uint32(ff, "CounterMode", capture->counter_mode);
}

static bool subghz_save_m1native_key(const char *path, uint32_t frequency,
                                      const char *preset, const char *protocol,
                                      uint32_t bit_count, uint64_t key,
                                      uint64_t key_2, uint8_t key_2_len,
                                      uint32_t te,
                                      const flipper_subghz_key_capture_t *capture)
{
	flipper_file_t ff;
	bool result = true;
	char buf[56];
	const bool is_vag = capture != NULL && protocol != NULL &&
	                    strcmp(protocol, "VAG") == 0;
	const bool is_kia_v6 = capture != NULL && protocol != NULL &&
	                       strcmp(protocol, "Kia V6") == 0;
	const bool is_ford_v1 = capture != NULL && protocol != NULL &&
	                        strcmp(protocol, "Ford V1") == 0;
	const bool is_ford_v2 = capture != NULL && protocol != NULL &&
	                        strcmp(protocol, "Ford V2") == 0;
	const bool is_kia_v0 = capture != NULL && protocol != NULL &&
	                       strcmp(protocol, "Kia V0") == 0;
	const bool is_scher = capture != NULL && protocol != NULL &&
	                      strcmp(protocol, "Scher-Khan") == 0;
	const bool is_renault_v0 = capture != NULL && protocol != NULL &&
	                           strcmp(protocol, "Renault V0") == 0;

	if (path == NULL || bit_count == 0)
		return false;

	if (!ff_open_write(&ff, path))
		return false;

	result = ff_write_kv_str(&ff, "Filetype", "M1 SubGHz PACKET");

	if (result)
		result = ff_write_kv_str(&ff, "Version", "0.9");

	if (result)
		result = ff_write_kv_uint32(&ff, "Frequency", frequency);

	if (result)
	{
		const char *mod;
		if (preset && stristr(preset, "FSK"))
			mod = "FSK";
		else if (preset && stristr(preset, "ASK"))
			mod = "ASK";
		else
			mod = "OOK";
		result = ff_write_kv_str(&ff, "Modulation", mod);
	}

	if (result && protocol && protocol[0] != '\0')
		result = ff_write_kv_str(&ff, "Protocol", protocol);

	if (result)
		result = ff_write_kv_uint32(&ff, "Bits", bit_count);

	if (result)
	{
		const bool is_nice_one = protocol != NULL &&
	                             strcmp(protocol, "Nice FloR-S") == 0 && bit_count == 72u;
		const uint64_t disk_key = is_nice_one ? key >> 12 : key;
		snprintf(buf, sizeof(buf), "0x%016llX", (unsigned long long)disk_key);
		result = ff_write_kv_str(&ff, "Payload", buf);
	}

	if (result && capture != NULL && capture->urmet_raw_len > 0u)
	{
		result = subghz_write_urmet_capture(&ff, capture);
	}
	else if (result && capture != NULL && capture->raw_len > 0)
	{
		uint8_t raw[40] = {0};
		char raw_str[124];
		for (uint8_t i = 0; i < 8u; i++)
			raw[i] = (uint8_t)(capture->key >> (56u - i * 8u));
		if ((strcmp(capture->protocol, "Elero") == 0 ||
                 strcmp(capture->protocol, "Somfy-IOHC") == 0) &&
                capture->raw_len == capture->bit_count / 8u)
            {
                for (uint8_t i = 0; i < capture->raw_len; i++)
                    raw[i] = capture->raw_tail[i];
            }
            else if (strcmp(capture->protocol, "HondaV2&V3") == 0 && capture->raw_len == 15u)
            {
                for (uint8_t i = 0; i < 15u; i++)
                    raw[i] = capture->raw_tail[i];
            }
            else if (strcmp(capture->protocol, "Lexus V0") == 0 && capture->raw_len == 28u)
            {
                for (uint8_t i = 0; i < 28u; i++)
                    raw[i] = capture->raw_tail[i];
            }
            else if (strcmp(capture->protocol, "Honda V5") == 0 && capture->raw_len == 22u)
			{
				for (uint8_t i = 8u; i < 16u; i++)
					raw[i] = (uint8_t)(capture->key_2 >> ((15u - i) * 8u));
				for (uint8_t i = 0; i < 6u; i++)
					raw[16u + i] = capture->raw_tail[i];
			}
			else
			{
				for (uint8_t i = 8u; i < capture->raw_len; i++)
			raw[i] = (uint8_t)(capture->key_2 >> ((capture->raw_len - 1u - i) * 8u));
			}
		if (strcmp(capture->protocol, "Alps FWB1U545") == 0)
		{
		    raw[0] = 0x55;
		    for (uint8_t i = 1; i < 9u; i++)
			raw[i] = (uint8_t)(capture->key >> (64u - 8u * i));
		    raw[9] = (capture->key_2 & 0x0Fu) << 4;
		}
		if (strcmp(capture->protocol, "Datsun Lada") == 0)
		{
			for (uint8_t i = 0; i < capture->raw_len / 2u; i++)
			{
				const uint8_t swap = raw[i];
				raw[i] = raw[capture->raw_len - 1u - i];
				raw[capture->raw_len - 1u - i] = swap;
			}
		}
		int pos = 0;
		for (uint8_t i = 0; i < capture->raw_len; i++)
			pos += snprintf(raw_str + pos, sizeof(raw_str) - (size_t)pos,
			                i + 1u == capture->raw_len ? "%02X" : "%02X ", raw[i]);
		result = ff_write_kv_str(&ff, "Raw", raw_str);
		if (result && strcmp(capture->protocol, "Alps FWB1U545") == 0)
		{
		    char data_str[32];
		    int data_pos = 0;
		    for (uint8_t i = 0; i < 10u; i++)
			data_pos += snprintf(data_str + data_pos, sizeof(data_str) - (size_t)data_pos,
			                     i == 9u ? "%02X" : "%02X ", i == 9u ? 0u : raw[i]);
		    result = ff_write_kv_str(&ff, "Data", data_str);
		}
		if (result && strcmp(capture->protocol, "Ford V3") == 0)
			result = ff_write_kv_uint32(&ff, "Variant", capture->variant);
	}
	else if (result && is_vag)
	{
		subghz_format_key_2(buf, sizeof(buf), key_2, 2u);
		result = ff_write_kv_str(&ff, "Key_2", buf);
	}
	else if (result && is_ford_v1)
	{
		const uint16_t crc = subghz_ford_v1_crc16(capture);
		subghz_format_key_2(buf, sizeof(buf), key_2, 8u);
		result = ff_write_kv_str(&ff, "Key_2", buf);
		if (result)
		{
			subghz_format_key_2(buf, sizeof(buf), crc, 4u);
			result = ff_write_kv_str(&ff, "Key_3", buf);
		}
	}
	else if (result && is_ford_v2)
	{
		result = ff_write_kv_uint32(&ff, "Tail31",
		                            subghz_ford_v2_tail31(key_2));
		if (result)
		{
			subghz_format_key_2(buf, sizeof(buf), key_2, 5u);
			result = ff_write_kv_str(&ff, "TailRaw", buf);
		}
	}
	else if (result && capture != NULL &&
	         strcmp(capture->protocol, "Nice FloR-S") == 0 && capture->bit_count == 72u)
	{
		const uint32_t tail = ((capture->key & 0xFFFu) << 8) | (capture->key_2 & 0xFFu);
		result = ff_write_kv_uint32(&ff, "Data", tail);
	}
else if (result && capture != NULL && strcmp(capture->protocol, "Renault V1 (ARF)") == 0)
	{
		result = ff_write_kv_uint32(&ff, "Key2", capture->key_2 & 0x3FFFFu);
		if (result)
			result = ff_write_kv_uint32(&ff, "Preamble", (capture->key_2 >> 24) & 0xFFu);
	}
	else if (result && capture != NULL && (strcmp(capture->protocol, "Honda V10") == 0 ||
	          strcmp(capture->protocol, "Mitsubishi V1") == 0))
	{
		subghz_format_key_data(buf, sizeof(buf), capture->key, capture->key_2, 96u, false);
		result = ff_write_kv_str(&ff, "Data", buf);
	}
	else if (result && capture != NULL && strcmp(capture->protocol, "Honda V9") == 0)
	{
		subghz_format_honda_v9_data(buf, sizeof(buf), capture->key,
		                            capture->key_2, capture->bit_count);
		result = ff_write_kv_str(&ff, "Data", buf);
	}
	else if (result && capture != NULL &&
	         (strcmp(capture->protocol, "Honda V7") == 0 ||
	          strcmp(capture->protocol, "Renault/xHorse V4") == 0))
	{
		subghz_format_key_data(buf, sizeof(buf), capture->key, capture->key_2, 88u, false);
		result = ff_write_kv_str(&ff, "Data", buf);
		if (result && strcmp(capture->protocol, "Renault/xHorse V4") == 0)
			result = ff_write_kv_uint32(&ff, "Data2", capture->key_2 & 0xFFFFFFu);
	}
	else if (result && capture != NULL && strcmp(capture->protocol, "Honda V6") == 0)
	{
		subghz_format_key_2(buf, sizeof(buf), capture->key_2, 8u);
		result = ff_write_kv_str(&ff, "DataHi", buf);
		if (result)
			result = ff_write_kv_uint32(&ff, "Variant", 2);
	}
	else if (result && capture != NULL && strcmp(capture->protocol, "Fiat Ducato V0") == 0)
	{
		subghz_format_key_data(buf, sizeof(buf), capture->key,
		                       (capture->key_2 & 0x7Fu) << 1, 72u, false);
		result = ff_write_kv_str(&ff, "Data", buf);
	}
	else if (result && capture != NULL && strcmp(capture->protocol, "VAG Polo") == 0)
	{
		subghz_format_key_data(buf, sizeof(buf), capture->key, capture->key_2, 80u, true);
		result = ff_write_kv_str(&ff, "Data", buf);
	}
	else if (result && capture != NULL && strcmp(capture->protocol, "MARELLI") == 0)
	{
		result = ff_write_kv_uint32(&ff, "Extra", (uint32_t)capture->key_2);
		if (result)
			result = ff_write_kv_uint32(&ff, "Extra_bits",
			    capture->bit_count > 64u ? capture->bit_count - 64u : 0u);
	}
	else if (result && key_2_len > 0 && capture != NULL &&
	         (strcmp(capture->protocol, "Renault V2") == 0 ||
	          strcmp(capture->protocol, "Renault/xHorse V4") == 0))
	{
		result = ff_write_kv_uint32(&ff, "Data2", capture->key_2 &
	    (strcmp(capture->protocol, "Renault/xHorse V4") == 0 ? 0xFFFFFFu : 0x3FFFFu));
	}
	else if (result && key_2_len > 0 && strcmp(protocol, "BMW CAS3") == 0)
	{
		subghz_format_key_2(buf, sizeof(buf), key_2, 8u);
		result = ff_write_kv_str(&ff, "Data", buf);
	}
	else if (result && key_2_len > 0 && strcmp(protocol, "Audi V3") == 0)
	{
		subghz_format_key_data(buf, sizeof(buf), key,
		                       key_2 & 0xFFFFFFFFULL, 96u, false);
		result = ff_write_kv_str(&ff, "Data", buf);
	}
	else if (result && key_2_len > 0 && strcmp(protocol, "Toyota") == 0 &&
	         bit_count >= 66u && bit_count <= 68u)
	{
		result = ff_write_kv_uint32(&ff, "Tail", key_2);
	}
	else if (result && capture != NULL && strcmp(capture->protocol, "Hitag2") == 0)
	{
		result = subghz_write_hitag2_capture(&ff, capture);
	}
	else if (result && key_2_len > 0)
	{
		/* Upstream ProtoPirate spells the Renault V0 tail word "Key2". */
		subghz_format_key_2(buf, sizeof(buf), key_2, key_2_len);
		result = ff_write_kv_str(&ff, is_renault_v0 ? "Key2" : "Key_2", buf);
	}

	if (result && te > 0)
		result = ff_write_kv_uint32(&ff, "BT", te);

	if (result && capture && (is_vag || capture->serial != 0 ||
	                          strcmp(capture->protocol, "Hyundai/Kia RIO") == 0 ||
                          strcmp(capture->protocol, "SantaFe 13-16") == 0 ||
                          strcmp(capture->protocol, "MARELLI") == 0 ||
                          strcmp(capture->protocol, "VAG Polo") == 0 ||
                          strcmp(capture->protocol, "Fiat Ducato V0") == 0 ||
                          strcmp(capture->protocol, "Honda V6") == 0 ||
                          strcmp(capture->protocol, "Honda V7") == 0 ||
                          strcmp(capture->protocol, "Honda V9") == 0 ||
                          strcmp(capture->protocol, "Honda V10") == 0 ||
                          strcmp(capture->protocol, "Mitsubishi V1") == 0 ||
                          strcmp(capture->protocol, "Mazda V2") == 0 ||
                          strcmp(capture->protocol, "Audi V3") == 0 ||
                          strcmp(capture->protocol, "Renault V1 (ARF)") == 0 ||
                          strcmp(capture->protocol, "Renault/xHorse V4") == 0))
	{
		result = ff_write_kv_uint32(&ff, "Serial", capture->serial);
		if (result)
			result = ff_write_kv_uint32(&ff, "Btn", capture->button);
		if (result)
			result = ff_write_kv_uint32(&ff, "Cnt",
	    strcmp(capture->protocol, "Datsun Lada") == 0
	        ? subghz_datsun_lada_saved_counter(capture->key, capture->key_2)
	        : strcmp(capture->protocol, "Audi V3") == 0
	        ? (capture->key_2 >> 8) & 0xFFFFFFu
	        : capture->counter);
		if (result && strcmp(capture->protocol, "SantaFe 13-16") == 0)
			result = ff_write_kv_uint32(&ff, "Rolling", (uint32_t)(capture->key >> 32));
		if (result && strcmp(capture->protocol, "Honda V10") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Flags", (capture->key >> 32) & 0x0Fu);
			if (result)
				result = ff_write_kv_uint32(&ff, "Status", capture->key & 0xFFu);
			if (result)
				result = ff_write_kv_uint32(&ff, "Tail", (uint32_t)capture->key_2);
		}
		if (result && strcmp(capture->protocol, "Mitsubishi V1") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Fix", (capture->key >> 24) & 0xFFu);
			if (result)
				result = ff_write_kv_uint32(&ff, "HopHi", (capture->key_2 >> 32) & 0x3FFu);
			if (result)
				result = ff_write_kv_uint32(&ff, "HopLo", (uint32_t)capture->key_2);
		}
		if (result && strcmp(capture->protocol, "Renault V1 (ARF)") == 0)
			result = ff_write_kv_str(&ff, "Recovered", "00");
		if (result && strcmp(capture->protocol, "Mazda V2") == 0)
		{
			const uint8_t button = capture->button & 0x7Fu;
			const char *display = button == 4u || button == 6u ? "Mazda V2 - Lock" :
			    button == 8u || button == 10u ? "Mazda V2 - Unlock" :
			    button == 16u || button == 14u ? "Mazda V2 - Trunk" : "Mazda V2 - Unknown";
			result = ff_write_kv_uint32(&ff, "Hdr", (capture->key >> 48) & 0xFFu);
			if (result)
				result = ff_write_kv_str(&ff, "Disp", display);
		}
		if (result && strcmp(capture->protocol, "Honda V9") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Fingerprint", (uint32_t)capture->key);
			if (result)
				result = ff_write_kv_uint32(&ff, "CRC",
			    subghz_honda_v9_received_crc(capture->key, capture->key_2,
			                                 capture->bit_count));
			if (result)
				result = ff_write_kv_uint32(&ff, "TailHi", capture->key_2 >> 32);
			if (result)
				result = ff_write_kv_uint32(&ff, "TailLo", (uint32_t)capture->key_2);
		}
		if (result && strcmp(capture->protocol, "Honda V7") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Mode", (capture->key >> 4) & 0x0Fu);
			if (result)
				result = ff_write_kv_uint32(&ff, "CRC", capture->key_2 >> 16);
			if (result)
				result = ff_write_kv_uint32(&ff, "Tail", capture->key_2 & 0xFFFFFFu);
		}
		if (result && strcmp(capture->protocol, "Fiat Ducato V0") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Hop", (uint32_t)(capture->key >> 32));
			if (result)
				result = ff_write_kv_uint32(&ff, "CRC", capture->key_2 & 0x7Fu);
		}
		if (result && strcmp(capture->protocol, "VAG Polo") == 0)
		{
			result = ff_write_kv_uint32(&ff, "ButtonRaw", capture->key_2 >> 8);
			if (result)
				result = ff_write_kv_uint32(&ff, "Hdr", capture->key_2 & 0xFFFFu);
		}
		if (result && strcmp(capture->protocol, "BMW V2") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Hdr", (capture->key >> 48) & 0xFFu);
			if (result)
				result = ff_write_kv_uint32(&ff, "Trl", capture->key & 0xFFu);
		}
		if (result && strcmp(capture->protocol, "Audi V3") == 0)
			result = ff_write_kv_uint32(&ff, "Chk", capture->key_2 & 0xFFu);
		if (result && (strcmp(capture->protocol, "Porsche Cayenne") == 0 ||
		               strcmp(capture->protocol, "Porsche AG") == 0))
			result = ff_write_kv_uint32(&ff, "Counter", capture->counter);
	}
	if (result && is_vag)
		result = ff_write_kv_uint32(&ff, "Type", capture->type);
	if (result && (is_kia_v0 || is_scher) && capture->type != 0)
		result = ff_write_kv_uint32(&ff, "Type", capture->type);
	if (result && is_kia_v6 && capture->serial == 0)
		result = ff_write_kv_uint32(&ff, "Btn", capture->button);
	if (result && is_kia_v6)
		result = ff_write_kv_uint32(&ff, "Fx", capture->fx);

	if (result)
		result = subghz_write_nice_metadata(&ff, capture);

	result = ff_close(&ff) && result;
	return result;
}

bool flipper_subghz_save_m1native_key(const char *path, uint32_t frequency,
                                       const char *preset, const char *protocol,
                                       uint32_t bit_count, uint64_t key, uint32_t te)
{
	return subghz_save_m1native_key(path, frequency, preset, protocol,
	                                bit_count, key, 0, 0, te, NULL);
}

bool flipper_subghz_save_m1native_key_with_key2(
    const char *path, uint32_t frequency, const char *preset,
    const char *protocol, uint32_t bit_count, uint64_t key,
    uint32_t key_2, uint8_t key_2_len, uint32_t te)
{
	return subghz_save_m1native_key(path, frequency, preset, protocol,
	                                bit_count, key, key_2, key_2_len, te, NULL);
}

static bool subghz_save_flipper_key_capture(
    const char *path, const flipper_subghz_key_capture_t *capture)
{
	flipper_file_t ff;
	bool result = true;
	char key_str[56];
	const bool is_ford_v1 = strcmp(capture->protocol, "Ford V1") == 0;
	const bool is_ford_v2 = strcmp(capture->protocol, "Ford V2") == 0;
	const bool is_kia_v0 = strcmp(capture->protocol, "Kia V0") == 0;
	const bool is_scher = strcmp(capture->protocol, "Scher-Khan") == 0;
	const bool is_renault_v0 = strcmp(capture->protocol, "Renault V0") == 0;
	const bool is_cardin = strcmp(capture->protocol, "Cardin S508") == 0;
	const bool is_belkorn = strcmp(capture->protocol, "BelKorn") == 0;

	if (!ff_open_write(&ff, path))
		return false;

	result = ff_write_kv_str(&ff, "Filetype", FLIPPER_SUBGHZ_KEY_FILETYPE);
	if (result)
		result = ff_write_kv_uint32(&ff, "Version", 1);
	if (result)
		result = ff_write_kv_uint32(&ff, "Frequency", capture->frequency);
	if (result && capture->preset && capture->preset[0] != '\0')
		result = ff_write_kv_str(&ff, "Preset", capture->preset);
	if (result)
		result = ff_write_kv_str(&ff, "Protocol", strcmp(capture->protocol, "Renault V1 (ARF)") == 0
	    ? "Renault V1" : capture->protocol);
	if (result)
		result = ff_write_kv_uint32(&ff, "Bit", capture->bit_count);
	const bool is_nice_one = strcmp(capture->protocol, "Nice FloR-S") == 0 &&
	                          capture->bit_count == 72u;
	const uint64_t disk_key = is_cardin ? capture->key_2 :
	                          is_nice_one ? capture->key >> 12 : capture->key;
	if (result)
	{
		snprintf(key_str, sizeof(key_str),
		         "%02X %02X %02X %02X %02X %02X %02X %02X",
		         (unsigned int)((disk_key >> 56) & 0xFF),
		         (unsigned int)((disk_key >> 48) & 0xFF),
		         (unsigned int)((disk_key >> 40) & 0xFF),
		         (unsigned int)((disk_key >> 32) & 0xFF),
		         (unsigned int)((disk_key >> 24) & 0xFF),
		         (unsigned int)((disk_key >> 16) & 0xFF),
		         (unsigned int)((disk_key >>  8) & 0xFF),
		         (unsigned int)( disk_key           & 0xFF));
		result = ff_write_kv_str(&ff, "Key", key_str);
	}
	if (result && capture != NULL && capture->urmet_raw_len > 0u)
	{
		result = subghz_write_urmet_capture(&ff, capture);
	}
	else if (result && capture != NULL && capture->raw_len > 0)
	{
		uint8_t raw[40] = {0};
		char raw_str[124];
		for (uint8_t i = 0; i < 8u; i++)
			raw[i] = (uint8_t)(disk_key >> (56u - i * 8u));
		if ((strcmp(capture->protocol, "Elero") == 0 ||
                 strcmp(capture->protocol, "Somfy-IOHC") == 0) &&
                capture->raw_len == capture->bit_count / 8u)
            {
                for (uint8_t i = 0; i < capture->raw_len; i++)
                    raw[i] = capture->raw_tail[i];
            }
            else if (strcmp(capture->protocol, "HondaV2&V3") == 0 && capture->raw_len == 15u)
            {
                for (uint8_t i = 0; i < 15u; i++)
                    raw[i] = capture->raw_tail[i];
            }
            else if (strcmp(capture->protocol, "Lexus V0") == 0 && capture->raw_len == 28u)
            {
                for (uint8_t i = 0; i < 28u; i++)
                    raw[i] = capture->raw_tail[i];
            }
            else if (strcmp(capture->protocol, "Honda V5") == 0 && capture->raw_len == 22u)
			{
				for (uint8_t i = 8u; i < 16u; i++)
					raw[i] = (uint8_t)(capture->key_2 >> ((15u - i) * 8u));
				for (uint8_t i = 0; i < 6u; i++)
					raw[16u + i] = capture->raw_tail[i];
			}
			else
			{
				for (uint8_t i = 8u; i < capture->raw_len; i++)
			raw[i] = (uint8_t)(capture->key_2 >> ((capture->raw_len - 1u - i) * 8u));
			}
		if (strcmp(capture->protocol, "Alps FWB1U545") == 0)
		{
		    raw[0] = 0x55;
		    for (uint8_t i = 1; i < 9u; i++)
			raw[i] = (uint8_t)(capture->key >> (64u - 8u * i));
		    raw[9] = (capture->key_2 & 0x0Fu) << 4;
		}
		if (strcmp(capture->protocol, "Datsun Lada") == 0)
		{
			for (uint8_t i = 0; i < capture->raw_len / 2u; i++)
			{
				const uint8_t swap = raw[i];
				raw[i] = raw[capture->raw_len - 1u - i];
				raw[capture->raw_len - 1u - i] = swap;
			}
		}
		int pos = 0;
		for (uint8_t i = 0; i < capture->raw_len; i++)
			pos += snprintf(raw_str + pos, sizeof(raw_str) - (size_t)pos,
			                i + 1u == capture->raw_len ? "%02X" : "%02X ", raw[i]);
		result = ff_write_kv_str(&ff, "Raw", raw_str);
		if (result && strcmp(capture->protocol, "Alps FWB1U545") == 0)
		{
		    char data_str[32];
		    int data_pos = 0;
		    for (uint8_t i = 0; i < 10u; i++)
			data_pos += snprintf(data_str + data_pos, sizeof(data_str) - (size_t)data_pos,
			                     i == 9u ? "%02X" : "%02X ", i == 9u ? 0u : raw[i]);
		    result = ff_write_kv_str(&ff, "Data", data_str);
		}
		if (result && strcmp(capture->protocol, "Ford V3") == 0)
			result = ff_write_kv_uint32(&ff, "Variant", capture->variant);
	}
	else if (result && is_ford_v1)
	{
		const uint16_t crc = subghz_ford_v1_crc16(capture);
		subghz_format_key_2(key_str, sizeof(key_str), capture->key_2, 8u);
		result = ff_write_kv_str(&ff, "Key_2", key_str);
		if (result)
		{
			subghz_format_key_2(key_str, sizeof(key_str), crc, 4u);
			result = ff_write_kv_str(&ff, "Key_3", key_str);
		}
	}
	else if (result && is_ford_v2)
	{
		result = ff_write_kv_uint32(&ff, "Tail31",
		                            subghz_ford_v2_tail31(capture->key_2));
		if (result)
		{
			subghz_format_key_2(key_str, sizeof(key_str), capture->key_2, 5u);
			result = ff_write_kv_str(&ff, "TailRaw", key_str);
		}
	}
	else if (result && (is_cardin || is_belkorn))
	{
		subghz_format_key_2(key_str, sizeof(key_str),
		                    is_cardin ? capture->key : capture->key_2, 8u);
		result = ff_write_kv_str(&ff, "Data", key_str);
	}
	else if (result && capture != NULL &&
	         strcmp(capture->protocol, "Nice FloR-S") == 0 && capture->bit_count == 72u)
	{
		const uint32_t tail = ((capture->key & 0xFFFu) << 8) | (capture->key_2 & 0xFFu);
		result = ff_write_kv_uint32(&ff, "Data", tail);
	}
else if (result && strcmp(capture->protocol, "Renault V1 (ARF)") == 0)
	{
		result = ff_write_kv_uint32(&ff, "Key2", capture->key_2 & 0x3FFFFu);
		if (result)
			result = ff_write_kv_uint32(&ff, "Preamble", (capture->key_2 >> 24) & 0xFFu);
	}
	else if (result && (strcmp(capture->protocol, "Honda V10") == 0 ||
	          strcmp(capture->protocol, "Mitsubishi V1") == 0))
	{
		subghz_format_key_data(key_str, sizeof(key_str), capture->key, capture->key_2, 96u, false);
		result = ff_write_kv_str(&ff, "Data", key_str);
	}
	else if (result && strcmp(capture->protocol, "Honda V9") == 0)
	{
		subghz_format_honda_v9_data(key_str, sizeof(key_str), capture->key,
		                            capture->key_2, capture->bit_count);
		result = ff_write_kv_str(&ff, "Data", key_str);
	}
	else if (result && (strcmp(capture->protocol, "Honda V7") == 0 ||
	                   strcmp(capture->protocol, "Renault/xHorse V4") == 0))
	{
		subghz_format_key_data(key_str, sizeof(key_str), capture->key, capture->key_2, 88u, false);
		result = ff_write_kv_str(&ff, "Data", key_str);
		if (result && strcmp(capture->protocol, "Renault/xHorse V4") == 0)
			result = ff_write_kv_uint32(&ff, "Data2", capture->key_2 & 0xFFFFFFu);
	}
	else if (result && strcmp(capture->protocol, "Honda V6") == 0)
	{
		subghz_format_key_2(key_str, sizeof(key_str), capture->key_2, 8u);
		result = ff_write_kv_str(&ff, "DataHi", key_str);
		if (result)
			result = ff_write_kv_uint32(&ff, "Variant", 2);
	}
	else if (result && strcmp(capture->protocol, "Fiat Ducato V0") == 0)
	{
		subghz_format_key_data(key_str, sizeof(key_str), capture->key,
		                       (capture->key_2 & 0x7Fu) << 1, 72u, false);
		result = ff_write_kv_str(&ff, "Data", key_str);
	}
	else if (result && strcmp(capture->protocol, "VAG Polo") == 0)
	{
		subghz_format_key_data(key_str, sizeof(key_str), capture->key, capture->key_2, 80u, true);
		result = ff_write_kv_str(&ff, "Data", key_str);
	}
	else if (result && strcmp(capture->protocol, "MARELLI") == 0)
	{
		result = ff_write_kv_uint32(&ff, "Extra", (uint32_t)capture->key_2);
		if (result)
			result = ff_write_kv_uint32(&ff, "Extra_bits",
			    capture->bit_count > 64u ? capture->bit_count - 64u : 0u);
	}
	else if (result && capture->key_2_len > 0 &&
	         (strcmp(capture->protocol, "Renault V2") == 0 ||
	          strcmp(capture->protocol, "Renault/xHorse V4") == 0))
	{
		result = ff_write_kv_uint32(&ff, "Data2", capture->key_2 &
	    (strcmp(capture->protocol, "Renault/xHorse V4") == 0 ? 0xFFFFFFu : 0x3FFFFu));
	}
	else if (result && capture->key_2_len > 0 &&
	         strcmp(capture->protocol, "BMW CAS3") == 0)
	{
		subghz_format_key_2(key_str, sizeof(key_str), capture->key_2, 8u);
		result = ff_write_kv_str(&ff, "Data", key_str);
	}
	else if (result && capture->key_2_len > 0 &&
	         strcmp(capture->protocol, "Audi V3") == 0)
	{
		subghz_format_key_data(key_str, sizeof(key_str), capture->key,
		                       capture->key_2 & 0xFFFFFFFFULL, 96u, false);
		result = ff_write_kv_str(&ff, "Data", key_str);
	}
	else if (result && capture->key_2_len > 0 &&
	         strcmp(capture->protocol, "Toyota") == 0 &&
	         capture->bit_count >= 66u && capture->bit_count <= 68u)
	{
		result = ff_write_kv_uint32(&ff, "Tail", (uint32_t)capture->key_2);
	}
	else if (result && capture != NULL && strcmp(capture->protocol, "Hitag2") == 0)
	{
		result = subghz_write_hitag2_capture(&ff, capture);
	}
	else if (result && capture->key_2_len > 0)
	{
		/* Upstream ProtoPirate spells the Renault V0 tail word "Key2". */
		subghz_format_key_2(key_str, sizeof(key_str), capture->key_2,
		                    capture->key_2_len);
		result = ff_write_kv_str(&ff, is_renault_v0 ? "Key2" : "Key_2",
		                         key_str);
	}
	if (result && capture->te > 0)
		result = ff_write_kv_uint32(&ff, "TE", capture->te);
	if (result && (capture->serial != 0 ||
	                  strcmp(capture->protocol, "Hyundai/Kia RIO") == 0 ||
                          strcmp(capture->protocol, "SantaFe 13-16") == 0 ||
                          strcmp(capture->protocol, "MARELLI") == 0 ||
                          strcmp(capture->protocol, "VAG Polo") == 0 ||
                          strcmp(capture->protocol, "Fiat Ducato V0") == 0 ||
                          strcmp(capture->protocol, "Honda V6") == 0 ||
                          strcmp(capture->protocol, "Honda V7") == 0 ||
                          strcmp(capture->protocol, "Honda V9") == 0 ||
                          strcmp(capture->protocol, "Honda V10") == 0 ||
                          strcmp(capture->protocol, "Mitsubishi V1") == 0 ||
                          strcmp(capture->protocol, "Mazda V2") == 0 ||
                          strcmp(capture->protocol, "Audi V3") == 0 ||
                          strcmp(capture->protocol, "Renault V1 (ARF)") == 0 ||
                          strcmp(capture->protocol, "Renault/xHorse V4") == 0))
	{
		result = ff_write_kv_uint32(&ff, "Serial", capture->serial);
		if (result)
			result = ff_write_kv_uint32(&ff, "Btn", capture->button);
		if (result)
			result = ff_write_kv_uint32(&ff, "Cnt",
	    strcmp(capture->protocol, "Datsun Lada") == 0
	        ? subghz_datsun_lada_saved_counter(capture->key, capture->key_2)
	        : strcmp(capture->protocol, "Audi V3") == 0
	        ? (capture->key_2 >> 8) & 0xFFFFFFu
	        : capture->counter);
		if (result && strcmp(capture->protocol, "SantaFe 13-16") == 0)
			result = ff_write_kv_uint32(&ff, "Rolling", (uint32_t)(capture->key >> 32));
		if (result && strcmp(capture->protocol, "Honda V10") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Flags", (capture->key >> 32) & 0x0Fu);
			if (result)
				result = ff_write_kv_uint32(&ff, "Status", capture->key & 0xFFu);
			if (result)
				result = ff_write_kv_uint32(&ff, "Tail", (uint32_t)capture->key_2);
		}
		if (result && strcmp(capture->protocol, "Mitsubishi V1") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Fix", (capture->key >> 24) & 0xFFu);
			if (result)
				result = ff_write_kv_uint32(&ff, "HopHi", (capture->key_2 >> 32) & 0x3FFu);
			if (result)
				result = ff_write_kv_uint32(&ff, "HopLo", (uint32_t)capture->key_2);
		}
		if (result && strcmp(capture->protocol, "Renault V1 (ARF)") == 0)
			result = ff_write_kv_str(&ff, "Recovered", "00");
		if (result && strcmp(capture->protocol, "Mazda V2") == 0)
		{
			const uint8_t button = capture->button & 0x7Fu;
			const char *display = button == 4u || button == 6u ? "Mazda V2 - Lock" :
			    button == 8u || button == 10u ? "Mazda V2 - Unlock" :
			    button == 16u || button == 14u ? "Mazda V2 - Trunk" : "Mazda V2 - Unknown";
			result = ff_write_kv_uint32(&ff, "Hdr", (capture->key >> 48) & 0xFFu);
			if (result)
				result = ff_write_kv_str(&ff, "Disp", display);
		}
		if (result && strcmp(capture->protocol, "Honda V9") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Fingerprint", (uint32_t)capture->key);
			if (result)
				result = ff_write_kv_uint32(&ff, "CRC",
			    subghz_honda_v9_received_crc(capture->key, capture->key_2,
			                                 capture->bit_count));
			if (result)
				result = ff_write_kv_uint32(&ff, "TailHi", capture->key_2 >> 32);
			if (result)
				result = ff_write_kv_uint32(&ff, "TailLo", (uint32_t)capture->key_2);
		}
		if (result && strcmp(capture->protocol, "Honda V7") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Mode", (capture->key >> 4) & 0x0Fu);
			if (result)
				result = ff_write_kv_uint32(&ff, "CRC", capture->key_2 >> 16);
			if (result)
				result = ff_write_kv_uint32(&ff, "Tail", capture->key_2 & 0xFFFFFFu);
		}
		if (result && strcmp(capture->protocol, "Fiat Ducato V0") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Hop", (uint32_t)(capture->key >> 32));
			if (result)
				result = ff_write_kv_uint32(&ff, "CRC", capture->key_2 & 0x7Fu);
		}
		if (result && strcmp(capture->protocol, "VAG Polo") == 0)
		{
			result = ff_write_kv_uint32(&ff, "ButtonRaw", capture->key_2 >> 8);
			if (result)
				result = ff_write_kv_uint32(&ff, "Hdr", capture->key_2 & 0xFFFFu);
		}
		if (result && strcmp(capture->protocol, "BMW V2") == 0)
		{
			result = ff_write_kv_uint32(&ff, "Hdr", (capture->key >> 48) & 0xFFu);
			if (result)
				result = ff_write_kv_uint32(&ff, "Trl", capture->key & 0xFFu);
		}
		if (result && strcmp(capture->protocol, "Audi V3") == 0)
			result = ff_write_kv_uint32(&ff, "Chk", capture->key_2 & 0xFFu);
		if (result && (strcmp(capture->protocol, "Porsche Cayenne") == 0 ||
		               strcmp(capture->protocol, "Porsche AG") == 0))
			result = ff_write_kv_uint32(&ff, "Counter", capture->counter);
	}
	/* Kia V0 sub-type (1=Kia 2=Suzuki 3=Honda 4=Mitsubishi) rides the
	 * capture->type channel; persist it under the upstream "Type:" field. */
	if (result && (is_kia_v0 || is_scher) && capture->type != 0)
		result = ff_write_kv_uint32(&ff, "Type", capture->type);

	if (result)
		result = subghz_write_nice_metadata(&ff, capture);

	result = ff_close(&ff) && result;
	return result;
}

bool flipper_subghz_save_key_capture(
    const char *path, bool m1_native,
    const flipper_subghz_key_capture_t *capture)
{
	if (path == NULL || capture == NULL || capture->protocol == NULL)
		return false;
	if (strcmp(capture->protocol, "Honda V5") == 0 && capture->bit_count == 168u &&
	    (capture->raw_len != 22u || capture->raw_tail == NULL))
		return false;
	if (strcmp(capture->protocol, "Lexus V0") == 0 && capture->bit_count == 224u &&
	    (capture->raw_len != 28u || capture->raw_tail == NULL))
		return false;
	if (strcmp(capture->protocol, "HondaV2&V3") == 0 && capture->bit_count == 120u &&
	    (capture->raw_len != 15u || capture->raw_tail == NULL))
		return false;
	if (strcmp(capture->protocol, "Elero") == 0 &&
	    capture->bit_count >= 232u && capture->bit_count <= 320u &&
	    (capture->raw_len != capture->bit_count / 8u || capture->raw_tail == NULL))
		return false;
	if (strcmp(capture->protocol, "Somfy-IOHC") == 0 &&
	    capture->bit_count >= 88u && capture->bit_count <= 272u &&
	    (capture->raw_len != capture->bit_count / 8u || capture->raw_tail == NULL))
		return false;

	flipper_subghz_key_capture_t converted;
	if (strcmp(capture->protocol, "Toyota (FoxFW)") == 0 &&
	    capture->bit_count >= 66u && capture->bit_count <= 68u)
	{
		converted = *capture;
		converted.protocol = "Toyota";
		capture = &converted;
	}
	if (strcmp(capture->protocol, "Honda V6") == 0 && capture->bit_count == 64u)
	{
		converted = *capture;
		if (!subghz_honda_v6_pack_key(capture->key, &converted.key,
		                              &converted.key_2, &converted.bit_count))
			return false;
		converted.frequency = capture->frequency;
		converted.preset = capture->preset;
		converted.protocol = capture->protocol;
		converted.key_2_len = 8;
		converted.te = capture->te;
		converted.serial = (uint32_t)(converted.key >> 32);
		converted.button = 0;
		converted.counter = converted.bit_count / 2u;
		converted.variant = 2;
		capture = &converted;
	}
	if ((strcmp(capture->protocol, "Continental RKE") == 0 ||
	     strcmp(capture->protocol, "Continental-KR5V2X") == 0) &&
	    capture->bit_count == 112u)
	{
		converted = *capture;
		converted.protocol = "Continental RKE";
		converted.bit_count = 64;
		converted.raw_len = 14;
		capture = &converted;
	}
	if ((strcmp(capture->protocol, "Alps FWB1U545") == 0 ||
	     strcmp(capture->protocol, "Alps-FWB1U545") == 0) &&
	    capture->bit_count == 76u)
	{
	    SubGhzAlpsFwb1u545Signal signal;
	    if (!subghz_alps_fwb1u545_validate(capture->key, capture->key_2, &signal))
		return false;
	    converted = *capture;
	    converted.protocol = "Alps FWB1U545";
	    converted.key = (capture->key << 8) | (capture->key_2 >> 4);
	    converted.key_2 &= 0x0FFFu;
	    converted.key_2_len = 0;
	    converted.raw_len = 10;
	    capture = &converted;
	}
	if ((strcmp(capture->protocol, "AstroStart 2000") == 0 ||
	     strcmp(capture->protocol, "Astrostart-2000") == 0) &&
	    capture->bit_count == 52u)
	{
	    SubGhzAstrostartSignal signal;
	    if (!subghz_astrostart_validate(capture->key, &signal))
		return false;
	    converted = *capture;
	    converted.protocol = "AstroStart 2000";
	    capture = &converted;
	}
	if ((strcmp(capture->protocol, "Compustar") == 0 ||
	     strcmp(capture->protocol, "Compustar-1WG3R") == 0) &&
	    capture->bit_count == 35u)
	{
	    SubGhzCompustarSignal signal;
	    if (!subghz_compustar_validate(capture->key, &signal))
		return false;
	    converted = *capture;
	    converted.protocol = "Compustar";
	    converted.bit_count = 36;
	    converted.key = (capture->key << 1) | (capture->key_2 & 1u);
	    converted.key_2_len = 0;
	    capture = &converted;
	}
	if ((strcmp(capture->protocol, "Audiovox PRO") == 0 ||
	     strcmp(capture->protocol, "Audiovox-PROOE3B") == 0) &&
	    capture->bit_count == 25u)
	{
	    SubGhzAudiovoxSignal signal;
	    if (!subghz_audiovox_validate(capture->key, &signal))
		return false;
	    converted = *capture;
	    converted.protocol = "Audiovox PRO";
	    capture = &converted;
	}
	const bool is_vag = strcmp(capture->protocol, "VAG") == 0;
	const bool is_kia_v6 = strcmp(capture->protocol, "Kia V6") == 0;
	if (m1_native)
		return subghz_save_m1native_key(
		    path, capture->frequency, capture->preset, capture->protocol,
		    capture->bit_count, capture->key, capture->key_2,
		    capture->key_2_len, capture->te, capture);
	if (is_vag)
		return flipper_subghz_save_vag(
		    path, capture->frequency, capture->preset, capture->bit_count,
		    capture->key, (uint16_t)capture->key_2, capture->te,
		    capture->serial, (uint8_t)capture->button, capture->counter,
		    capture->type);
	if (is_kia_v6)
		return flipper_subghz_save_kia_v6(
		    path, capture->frequency, capture->preset, capture->bit_count,
		    capture->key, capture->te, (uint8_t)capture->button, capture->fx);
	return subghz_save_flipper_key_capture(path, capture);
}

/*============================================================================*/
/** @brief  Case-insensitive substring search (like POSIX strcasestr). */
static const char *stristr(const char *haystack, const char *needle)
{
	if (!needle[0]) return haystack;
	for (; *haystack; haystack++)
	{
		const char *h = haystack, *n = needle;
		while (*h && *n && (tolower((unsigned char)*h) == tolower((unsigned char)*n)))
		{
			h++;
			n++;
		}
		if (!*n) return haystack;
	}
	return NULL;
}

/*============================================================================*/
/**
 * @brief  Map Flipper preset name to M1 modulation type
 * @param  preset  Flipper preset string (e.g., "FuriHalSubGhzPresetOok650Async")
 * @return M1 modulation type (S_M1_SubGHz_Modulation enum value)
 */
uint8_t flipper_subghz_preset_to_modulation(const char *preset)
{
	if (preset == NULL)
		return (uint8_t)MODULATION_UNKNOWN;

	if (stristr(preset, "MSK"))
		return (uint8_t)MODULATION_MSK;
	if (stristr(preset, "GFSK"))
		return (uint8_t)MODULATION_GFSK;

	/* OOK presets — e.g. FuriHalSubGhzPresetOok650Async */
	if (stristr(preset, "OOK"))
		return (uint8_t)MODULATION_OOK;

	/* ASK presets */
	if (stristr(preset, "ASK"))
		return (uint8_t)MODULATION_ASK;

	/* FSK presets — matches 2FSK, GFSK, 4FSK, etc.
	 * e.g. FuriHalSubGhzPreset2FSKDev238Async */
	if (stristr(preset, "FSK"))
		return (uint8_t)MODULATION_FSK;

	return (uint8_t)MODULATION_UNKNOWN;
}

/*============================================================================*/
/**
 * @brief  Convert frequency in Hz to closest M1 SI4463 band enum
 * @param  freq_hz  frequency in Hz (e.g., 433920000)
 * @return M1 Sub-GHz band enum value (S_M1_SubGHz_Band)
 */
uint8_t flipper_subghz_freq_to_band(uint32_t freq_hz)
{
	/* Convert to MHz for comparison */
	uint32_t freq_mhz = freq_hz / 1000000;

	if (freq_mhz <= 305)
		return (uint8_t)SUB_GHZ_BAND_300;
	else if (freq_mhz <= 312)
		return (uint8_t)SUB_GHZ_BAND_310;
	else if (freq_mhz <= 320)
		return (uint8_t)SUB_GHZ_BAND_315;
	else if (freq_mhz <= 358)
		return (uint8_t)SUB_GHZ_BAND_345;
	else if (freq_mhz <= 381)
		return (uint8_t)SUB_GHZ_BAND_372;
	else if (freq_mhz <= 412)
		return (uint8_t)SUB_GHZ_BAND_390;
	else if (freq_mhz <= 433)
		return (uint8_t)SUB_GHZ_BAND_433;
	else if (freq_mhz <= 500)
		return (uint8_t)SUB_GHZ_BAND_433_92;
	else
		return (uint8_t)SUB_GHZ_BAND_915;
}
