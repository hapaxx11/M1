/* See COPYING.txt for license details. */

#include "subghz_replay_file.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "flipper_subghz.h"
#include "flipper_file.h"
#include "subghz_key_encoder.h"
#include "subghz_urmet.h"
#include "subghz_proto_pirate.h"
#include "subghz_hitag2_key_store.h"
#include "subghz_vag_encoder.h"
#include "subghz_raw_pairs_writer.h"
#include "subghz_raw_line_parser.h"
#include "subghz_keeloq_encoder.h"
#include "subghz_keeloq_mfkeys.h"
#include "subghz_button_override.h"
#include "subghz_modem_profile.h"

#define SUB_GHZ_DATAFILE_DATA_KEYWORD "Data:"

static const char *const subghz_modulation_text[SUBGHZ_MODULATION_LIST] = {
    "OOK", "ASK", "FSK",
};

static int subghz_ascii_strcasecmp(const char *a, const char *b)
{
    while (*a && *b) {
        const int ac = tolower((unsigned char)*a++);
        const int bc = tolower((unsigned char)*b++);
        if (ac != bc)
            return ac - bc;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

static const char *stristr(const char *haystack, const char *needle)
{
    if (!needle[0])
        return haystack;
    for (; *haystack; haystack++) {
        const char *h = haystack;
        const char *n = needle;
        while (*h && *n && tolower((unsigned char)*h) == tolower((unsigned char)*n)) {
            h++;
            n++;
        }
        if (!*n)
            return haystack;
    }
    return NULL;
}

uint32_t subghz_custom_freq_hz = 433920000UL;
uint8_t subghz_replay_mod;
uint8_t subghz_replay_band;
uint8_t subghz_replay_channel;
float subghz_replay_freq;
S_M1_SDM_DatFileInfo_t datfile_info;
S_M1_SubGHz_Scan_Config subghz_scan_config = {
    .band = SUB_GHZ_BAND_300,
    .modulation = MODULATION_OOK,
    .profile_idx = -1,
};

static int8_t s_button_override = -1;
static subghz_proto_pirate_counter_state_t s_proto_pirate_counter;

void sub_ghz_replay_set_button_override(int8_t button_index)
{
    if (button_index < 0 || button_index > 15)
        s_button_override = -1;
    else
        s_button_override = button_index;
}

static bool subghz_write_replay_data_line(void *context, const char *line)
{
    return f_puts(line, (FIL *)context) >= 0;
}

S_M1_SubGHz_Band subghz_freq_hz_to_band(uint32_t freq_hz)
{
    switch (freq_hz) {
        case 300000000: return SUB_GHZ_BAND_300;
        case 310000000: return SUB_GHZ_BAND_310;
        case 315000000: return SUB_GHZ_BAND_315;
        case 345000000: return SUB_GHZ_BAND_345;
        case 372000000: return SUB_GHZ_BAND_372;
        case 390000000: return SUB_GHZ_BAND_390;
        case 433000000: return SUB_GHZ_BAND_433;
        case 433920000: return SUB_GHZ_BAND_433_92;
        case 915000000: return SUB_GHZ_BAND_915;
        default:        return SUB_GHZ_BAND_CUSTOM;
    }
}

uint8_t subghz_replay_flipper_to_tmp_repeat(const char *sub_path, uint8_t repeat_override)
{
#define FLIPPER_SUB_LINE_MAX  4096
#define FLIPPER_SUB_OUT_MAX   256
/* One f_gets buffer (FLIPPER_SUB_LINE_MAX chars) holds at most ~LINE_MAX/2
 * space-separated samples ("1 " = 2 chars). Size the parse batch to cover a full
 * buffer so no timings are dropped mid-line. The previous fixed 64 silently
 * truncated every RAW_Data line to its first 64 samples — a 512-sample capture
 * transmitted only ~13% of its waveform, which is why replayed RAW signals often
 * did nothing. Heap-allocated: 8KB is too large for this task's stack. */
#define FLIPPER_SUB_MAX_SAMPLES  SUBGHZ_RAW_LINE_MAX_SAMPLES

	FIL f_sub, f_sgh;
	FRESULT fr;
	char *line_buf;
	char *out_buf;
	uint32_t *sample_buf;
	uint32_t frequency = 0;
	uint8_t modulation = MODULATION_OOK;
	int16_t profile_idx = -1;
	bool is_key = false;
	bool has_data = false;
	bool in_raw_continuation = false;
	float freq_mhz;
	bool advance_proto_pirate_counter = false;
	uint32_t proto_pirate_counter_mask = 0;

	/* Parser state for cross-buffer RAW_Data line handling.
	 * When a long RAW_Data line exceeds the buffer, f_gets can split a
	 * number at the boundary (e.g. "12345" → "123" + "45").  The parser
	 * saves any trailing digits and recombines them on the next read. */
	SubGhzRawLineState raw_line_state;
	subghz_raw_line_state_init(&raw_line_state);

	/* KEY file fields */
	char key_protocol[32] = {0};
	char key_manufacture[48] = {0};
	uint64_t key_value = 0;
	uint32_t key_bit_count = 0;
	uint32_t key_te = 0;
	bool key_te_present = false;
	/* Optional ProtoPirate field lines (Kia V6 / VAG TX): button id and
	 * Fx byte.  Zero when the file omits them. */
	uint32_t key_btn = 0;
	bool key_btn_present = false;
	uint32_t key_fx = 0;
	/* Optional ProtoPirate VAG TX fields: serial / rolling counter / frame
	 * type / AUT64 key index / original Key2 tail. */
	uint32_t key_serial = 0;
	bool key_serial_present = false;
	uint32_t key_cnt = 0;
	uint32_t key_rolling = 0;
	bool key_rolling_present = false;
	uint8_t key_variant = 0;
	bool key_cnt_present = false;
	uint32_t key_type = 0;
	uint32_t key_keyidx = 0xFFu;
	uint32_t key2_tail = 0;
	uint64_t key2_wide = 0;
	uint32_t key3_crc = 0;
	uint64_t tail_raw = 0;
	uint8_t raw_frame[40] = {0};
	uint8_t raw_frame_len = 0;
	SubGhzKeyExtension key_extension = {0};
	uint16_t urmet_raw_len = 0;
	uint16_t urmet_gap_count = 0;
	uint8_t hitag2_file_key[6] = {0};
	uint32_t hitag2_file_epoch = 0;
	uint32_t hitag2_file_uid = 0;
	uint32_t hitag2_file_counter = 0;
	bool hitag2_file_uid_present = false;
	bool hitag2_file_counter_present = false;
	bool hitag2_file_key_present = false;
	uint8_t audi_file_key[16] = {0};
	uint32_t audi_file_car_value = 0;
	uint32_t audi_file_key_id = 0;
	bool audi_file_key_present = false;
	bool audi_file_car_value_present = false;
	bool audi_file_key_id_present = false;
	/* Optional `CounterMode:` field on KeeLoq-family
	 * .sub files.  Defaults to INCREMENT for files that omit the
	 * field (matches the parse behaviour in flipper_subghz_load). */
	flipper_subghz_counter_mode_t key_counter_mode =
	    FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT;
	uint16_t key_installer_code = 0;
	bool key_installer_code_present = false;
	uint8_t key_nice_one_crc = 0;
	uint8_t key_nice_counter_mode = 0;
	bool key_nice_counter_replay = false;
	bool key2_present = false;

	/* Latch the button-override slot at entry and clear the static slot
	 * immediately so every return path leaves it disabled (set + prepare
	 * cycles are self-contained).  Negative = no override active. */
	const int8_t button_override = s_button_override;
	s_button_override = -1;

	flipper_subghz_key_file_t key_file;
	const bool key_file_loaded = flipper_subghz_load_key_file(sub_path, &key_file);
	if (key_file_loaded && repeat_override > 0)
		key_file.repeat = repeat_override;

	line_buf = malloc(FLIPPER_SUB_LINE_MAX);
	if (!line_buf) return 1;
	out_buf = malloc(FLIPPER_SUB_OUT_MAX);
	if (!out_buf) { free(line_buf); return 1; }
	sample_buf = malloc(FLIPPER_SUB_MAX_SAMPLES * sizeof(uint32_t));
	if (!sample_buf) { free(line_buf); free(out_buf); return 1; }

	/* ── 1. Open .sub source ── */
	fr = f_open(&f_sub, sub_path, FA_READ);
	if (fr != FR_OK)
	{
		free(sample_buf); free(line_buf); free(out_buf);
		return 1;
	}

	/* ── 2. Create temp .sgh file ── */
	f_mkdir(SUB_GHZ_FILEPATH);
	fr = f_open(&f_sgh, FLIPPER_SUB_TMP_SGH, FA_WRITE | FA_CREATE_ALWAYS);
	if (fr != FR_OK)
	{
		f_close(&f_sub);
		free(sample_buf); free(line_buf); free(out_buf);
		return 1;
	}

	/* ── 3. Parse .sub file — collect header + data ── */
	while (f_gets(line_buf, FLIPPER_SUB_LINE_MAX, &f_sub))
	{
		/* Check if this read reached a real line ending */
		size_t len = strlen(line_buf);
		bool line_complete = (len > 0 &&
		    (line_buf[len - 1] == '\n' || line_buf[len - 1] == '\r'));

		/* Strip trailing CR/LF */
		while (len > 0 && (line_buf[len - 1] == '\r' || line_buf[len - 1] == '\n'))
			line_buf[--len] = '\0';

		/* Continuation of a long RAW_Data line that was split by f_gets */
		if (in_raw_continuation)
		{
			uint32_t *samples = sample_buf;
			uint16_t nsamples = subghz_parse_raw_data_line(
				line_buf, line_complete, &raw_line_state, samples, FLIPPER_SUB_MAX_SAMPLES);

			if (nsamples > 0)
			{
				int pos = snprintf(out_buf, FLIPPER_SUB_OUT_MAX, "%s",
				                   SUB_GHZ_DATAFILE_DATA_KEYWORD);
				for (uint16_t si = 0; si < nsamples; si++)
				{
					pos += snprintf(&out_buf[pos],
					                (size_t)(FLIPPER_SUB_OUT_MAX - pos),
					                " %lu", (unsigned long)samples[si]);
					if (pos >= FLIPPER_SUB_OUT_MAX - 16)
					{
						strcat(out_buf, "\r\n");
						f_puts(out_buf, &f_sgh);
						pos = snprintf(out_buf, FLIPPER_SUB_OUT_MAX, "%s",
						               SUB_GHZ_DATAFILE_DATA_KEYWORD);
					}
				}
				if (pos > 6) /* more than just "Data:" */
				{
					strcat(out_buf, "\r\n");
					f_puts(out_buf, &f_sgh);
					has_data = true;
				}
			}
			in_raw_continuation = !line_complete;
			continue;
		}

		if (strncmp(line_buf, "Filetype:", 9) == 0)
		{
			if (strstr(line_buf, "Key") || strstr(line_buf, "PACKET"))
				is_key = true;
			f_puts("Filetype: M1 SubGHz NOISE\r\n", &f_sgh);
		}
		else if (strncmp(line_buf, "Version:", 8) == 0)
		{
			f_puts("Version: 0.8\r\n", &f_sgh);
		}
		else if (strncmp(line_buf, "Frequency:", 10) == 0)
		{
			frequency = (uint32_t)strtoul(line_buf + 10, NULL, 10);
			snprintf(out_buf, FLIPPER_SUB_OUT_MAX, "Frequency: %lu\r\n",
			         (unsigned long)frequency);
			f_puts(out_buf, &f_sgh);
		}
		else if (strncmp(line_buf, "Preset:", 7) == 0)
		{
			const char *preset_name = line_buf + 7;
			while (*preset_name == ' ' || *preset_name == '\t')
				preset_name++;
			profile_idx = subghz_modem_profile_find_flipper(preset_name);
			if (stristr(line_buf, "OOK"))
				modulation = MODULATION_OOK;
			else if (stristr(line_buf, "ASK"))
				modulation = MODULATION_ASK;
			else if (stristr(line_buf, "FSK"))
				modulation = MODULATION_FSK;
			snprintf(out_buf, FLIPPER_SUB_OUT_MAX, "Modulation: %s\r\n",
			         subghz_modulation_text[modulation]);
			f_puts(out_buf, &f_sgh);
		}
		else if (strncmp(line_buf, "Modulation:", 11) == 0)
		{
			/* M1 native .sgh format uses "Modulation:" instead of "Preset:" */
			if (stristr(line_buf, "OOK"))
				modulation = MODULATION_OOK;
			else if (stristr(line_buf, "ASK"))
				modulation = MODULATION_ASK;
			else if (stristr(line_buf, "FSK"))
				modulation = MODULATION_FSK;
			snprintf(out_buf, FLIPPER_SUB_OUT_MAX, "Modulation: %s\r\n",
			         subghz_modulation_text[modulation]);
			f_puts(out_buf, &f_sgh);
		}
		else if (strncmp(line_buf, "Protocol:", 9) == 0)
		{
			const char *p = line_buf + 9;
			while (*p == ' ') p++;
			strncpy(key_protocol, p, sizeof(key_protocol) - 1);
			key_protocol[sizeof(key_protocol) - 1] = '\0';
		}
		else if (strncmp(line_buf, "Bit:", 4) == 0)
		{
			key_bit_count = (uint32_t)strtoul(line_buf + 4, NULL, 10);
		}
		else if (strncmp(line_buf, "Bits:", 5) == 0)
		{
			/* M1 native .sgh PACKET format uses "Bits:" instead of "Bit:" */
			key_bit_count = (uint32_t)strtoul(line_buf + 5, NULL, 10);
		}
		else if (strncmp(line_buf, "Key:", 4) == 0)
		{
			/* Parse hex bytes big-endian: "00 00 00 00 00 52 A1 2E" */
			const char *p = line_buf + 4;
			key_value = 0;
			while (*p)
			{
				while (*p == ' ') p++;
				if (*p == '\0') break;
				char *endp;
				unsigned long bv = strtoul(p, &endp, 16);
				if (endp == p) break;
				key_value = (key_value << 8) | (bv & 0xFF);
				p = endp;
			}
		}
		else if (strncmp(line_buf, "Payload:", 8) == 0)
		{
			/* M1 native .sgh PACKET format: "Payload: 0x0000000052A12E" */
			const char *p = line_buf + 8;
			while (*p == ' ') p++;
			key_value = (uint64_t)strtoull(p, NULL, 16);
		}
		else if (strncmp(line_buf, "TE:", 3) == 0)
		{
			key_te = (uint32_t)strtoul(line_buf + 3, NULL, 10);
			key_te_present = true;
		}
		else if (strncmp(line_buf, "BT:", 3) == 0)
		{
			/* M1 native .sgh PACKET format uses "BT:" instead of "TE:" */
			key_te = (uint32_t)strtoul(line_buf + 3, NULL, 10);
			key_te_present = true;
		}
		else if (strncmp(line_buf, "Manufacture:", 12) == 0)
		{
			/* Flipper SubGhz Key File: manufacturer name used for KeeLoq MK lookup */
			const char *p = line_buf + 12;
			while (*p == ' ') p++;
			/* Guard: skip if no name follows the field prefix */
			if (*p == '\0') continue;
			strncpy(key_manufacture, p, sizeof(key_manufacture) - 1);
			key_manufacture[sizeof(key_manufacture) - 1] = '\0';
			{
				size_t len = strlen(key_manufacture);
				while (len > 0 && isspace((unsigned char)key_manufacture[len - 1]))
				{
					key_manufacture[--len] = '\0';
				}
			}
		}
		else if (strncmp(line_buf, "CounterMode:", 12) == 0)
		{
			/* KeeLoq uses Increment/Static. Nice also accepts KAT's numeric
			 * counter transitions; Static remains exact-counter replay. */
			const char *p = line_buf + 12;
			while (*p == ' ' || *p == '\t') p++;
			/* Strip trailing whitespace before comparison. */
			char tmp[16] = {0};
			size_t i = 0;
			while (*p != '\0' && *p != '\r' && *p != '\n' && i < sizeof(tmp) - 1)
			{
				tmp[i++] = *p++;
			}
			tmp[i] = '\0';
			while (i > 0 && isspace((unsigned char)tmp[i - 1]))
			{
				tmp[--i] = '\0';
			}
			const bool is_nice = subghz_ascii_strcasecmp(key_protocol, "Nice FloR-S") == 0;
			key_nice_counter_replay = false;
			if (strcmp(tmp, "Static") == 0)
			{
				key_counter_mode = FLIPPER_SUBGHZ_COUNTER_MODE_STATIC;
				key_nice_counter_replay = is_nice;
			}
			else if (is_nice)
			{
				char *end;
				const unsigned long mode = strtoul(tmp, &end, 10);
				key_nice_counter_mode = end != tmp && *end == '\0' && mode <= 0xFFu
				                            ? (uint8_t)mode : 0u;
				key_counter_mode = FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT;
			}
			else
			{
				key_counter_mode = FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT;
			}
		}
		else if (strncmp(line_buf, "Btn:", 4) == 0)
		{
			/* ProtoPirate button field (Kia V6 / VAG TX). */
			key_btn = (uint32_t)strtoul(line_buf + 4, NULL, 10);
			key_btn_present = true;
		}
		else if (strncmp(line_buf, "Fx:", 3) == 0)
		{
			/* ProtoPirate Fx field (Kia V6 TX). */
			key_fx = (uint32_t)strtoul(line_buf + 3, NULL, 10);
		}
		else if (strncmp(line_buf, "Serial:", 7) == 0)
		{
			/* ProtoPirate serial field (Kia V6 / VAG TX). */
			key_serial_present =
			    subghz_proto_pirate_parse_serial_line(line_buf, &key_serial);
		}
		else if (strncmp(line_buf, "Cnt:", 4) == 0)
		{
			/* ProtoPirate rolling-counter field (VAG TX). */
			key_cnt = (uint32_t)strtoul(line_buf + 4, NULL, 10);
			key_cnt_present = true;
		}
		else if (strncmp(line_buf, "Counter:", 8) == 0)
		{
			key_cnt = (uint32_t)strtoul(line_buf + 8, NULL, 10);
			key_cnt_present = true;
		}
		else if (strncmp(line_buf, "DataHi:", 7) == 0)
			{
				uint8_t data_hi[8] = {0};
				if (ff_parse_hex_bytes(line_buf + 7, data_hi, 8) == 8)
				{
					key2_wide = 0;
					for (uint8_t i = 0; i < 8u; i++)
						key2_wide = (key2_wide << 8) | data_hi[i];
					key2_present = true;
				}
			}
			else if (strncmp(line_buf, "Preamble:", 9) == 0)
			{
				key_variant = (uint8_t)strtoul(line_buf + 9, NULL, 10);
			}
			else if (strncmp(line_buf, "Variant:", 8) == 0)
			{
				key_variant = (uint8_t)strtoul(line_buf + 8, NULL, 10);
			}
			else if (strncmp(line_buf, "Rolling:", 8) == 0)
			{
				key_rolling = (uint32_t)strtoul(line_buf + 8, NULL, 10);
				key_rolling_present = true;
			}
			else if (strncmp(line_buf, "Type:", 5) == 0)
		{
			/* ProtoPirate frame-type field (VAG TX). */
			key_type = (uint32_t)strtoul(line_buf + 5, NULL, 10);
		}
		else if (strncmp(line_buf, "KeyIdx:", 7) == 0)
		{
			/* ProtoPirate AUT64 key index (VAG TX). */
			key_keyidx = (uint32_t)strtoul(line_buf + 7, NULL, 10);
		}
		else if ((strncmp(line_buf, "Key_2:", 6) == 0 ||
		          strncmp(line_buf, "Key2:", 5) == 0) && key_bit_count == 82u &&
		         (subghz_ascii_strcasecmp(key_protocol, "Renault V1") == 0 ||
		          subghz_ascii_strcasecmp(key_protocol, "Renault V1 (ARF)") == 0))
		{
			key2_wide = strtoul(line_buf + (line_buf[3] == '_' ? 6 : 5), NULL, 10) &
			            0x3FFFFu;
			key2_present = true;
		}
		else if (strncmp(line_buf, "Key_2:", 6) == 0 ||
		         strncmp(line_buf, "Key2:", 5) == 0)
		{
			/* VAG keeps the historical 16-bit tail; Ford V1 uses the full
			 * 64-bit second key.  Both share this field name upstream. */
			const char *key2_value =
			    line_buf[3] == '_' ? line_buf + 6 : line_buf + 5;
			key2_tail = subghz_vag_parse_key2(key2_value);
			uint8_t key2_bytes[8] = {0};
			const uint8_t key2_count =
			    ff_parse_hex_bytes(key2_value, key2_bytes, sizeof(key2_bytes));
			key2_wide = 0;
			for (uint8_t i = 0; i < key2_count; i++)
				key2_wide = (key2_wide << 8) | key2_bytes[i];
			key2_present = key2_count > 0u;
		}
		else if (strncmp(line_buf, "Data2:", 6) == 0 &&
		         (subghz_ascii_strcasecmp(key_protocol, "Renault V2") == 0 ||
		          subghz_ascii_strcasecmp(key_protocol, "Renault/xHorse V4") == 0))
			{
				key2_wide = strtoul(line_buf + 6, NULL, 10) &
				    (subghz_ascii_strcasecmp(key_protocol, "Renault/xHorse V4") == 0
				        ? 0xFFFFFFu : 0x3FFFFu);
				key2_present = true;
			}
		else if (strncmp(line_buf, "Extra:", 6) == 0 &&
			         subghz_ascii_strcasecmp(key_protocol, "MARELLI") == 0)
			{
				key2_wide = strtoul(line_buf + 6, NULL, 10);
				key2_present = true;
			}
			else if (strncmp(line_buf, "Key_3:", 6) == 0)
		{
			uint8_t key3_bytes[4] = {0};
			if (ff_parse_hex_bytes(line_buf + 6, key3_bytes,
			                       sizeof(key3_bytes)) == sizeof(key3_bytes))
				key3_crc = ((uint32_t)key3_bytes[2] << 8) | key3_bytes[3];
		}
		else if (strncmp(line_buf, "TailRaw:", 8) == 0)
		{
			uint8_t tail_bytes[5] = {0};
			if (ff_parse_hex_bytes(line_buf + 8, tail_bytes,
			                       sizeof(tail_bytes)) == sizeof(tail_bytes))
			{
				tail_raw = 0;
				for (uint8_t i = 0; i < sizeof(tail_bytes); i++)
					tail_raw = (tail_raw << 8) | tail_bytes[i];
			}
		}
		else if (strncmp(line_buf, "IC:", 3) == 0)
		{
			uint8_t installer_bytes[2] = {0};
			if (ff_parse_hex_bytes(line_buf + 3, installer_bytes, 2) == 2)
			{
				key_installer_code = ((uint16_t)installer_bytes[0] << 8) |
				                     installer_bytes[1];
				key_installer_code_present = true;
			}
		}
		else if (strncmp(line_buf, "Data:", 5) == 0)
		{
			if (subghz_ascii_strcasecmp(key_protocol, "Nice FloR-S") == 0 &&
			    key_bit_count == 72u)
			{
				const uint32_t tail = (uint32_t)strtoul(line_buf + 5, NULL, 0) &
				                      0xFFFFFu;
				key_nice_one_crc = tail & 0xFFu;
				key2_wide = key_nice_one_crc;
				key_value = ((key_value & 0xFFFFFFFFFFFFFULL) << 12) |
				            ((tail >> 8) & 0xFFFu);
			}
			else
			{
				uint8_t data_bytes[8] = {0};
				if (ff_parse_hex_bytes(line_buf + 5, data_bytes,
				                       sizeof(data_bytes)) == sizeof(data_bytes))
				{
					key2_wide = 0;
					for (uint8_t i = 0; i < sizeof(data_bytes); i++)
						key2_wide = (key2_wide << 8) | data_bytes[i];
				}
			}
		}
		else if (strncmp(line_buf, "Gaps:", 5) == 0)
		{
			if (subghz_ascii_strcasecmp(key_protocol, "Urmet") == 0)
				urmet_gap_count = ff_parse_hex_bytes(
				    line_buf + 5, (uint8_t *)sample_buf + 64, URMET_MAX_GAPS);
		}
		else if (strncmp(line_buf, "Raw:", 4) == 0)
		{
			if (subghz_ascii_strcasecmp(key_protocol, "Urmet") == 0)
				urmet_raw_len = ff_parse_hex_bytes(
				    line_buf + 4, (uint8_t *)sample_buf, URMET_MAX_BYTES);
			else
				raw_frame_len = ff_parse_hex_bytes(line_buf + 4, raw_frame,
				                                   sizeof(raw_frame));
			if (subghz_ascii_strcasecmp(key_protocol, "Datsun Lada") == 0 &&
			    raw_frame_len == 11u)
			{
				key_value = 0;
				for (uint8_t i = 0; i < 8u; i++)
					key_value = (key_value << 8) | raw_frame[10u - i];
				key2_wide = ((uint32_t)raw_frame[2] << 16) |
				            ((uint32_t)raw_frame[1] << 8) | raw_frame[0];
				key2_present = true;
			}
			else
			{
				key2_wide = 0;
				const uint8_t key2_end = subghz_ascii_strcasecmp(key_protocol, "Honda V5") == 0 &&
				                         raw_frame_len == 22u ? 16u : raw_frame_len;
				for (uint8_t i = 8u; i < key2_end; i++)
					key2_wide = (key2_wide << 8) | raw_frame[i];
			}
		}
		else if (strncmp(line_buf, "Hitag2 Key:", 11) == 0)
		{
			hitag2_file_key_present =
			    ff_parse_hex_bytes(line_buf + 11, hitag2_file_key,
			                       sizeof(hitag2_file_key)) == sizeof(hitag2_file_key);
		}
		else if (strncmp(line_buf, "Hitag2 Epoch:", 13) == 0)
		{
			hitag2_file_epoch = (uint32_t)strtoul(line_buf + 13, NULL, 0) &
			                    HITAG2_KEY_EPOCH_MASK;
		}
		else if (strncmp(line_buf, "Hitag2 UID:", 11) == 0)
		{
			hitag2_file_uid = (uint32_t)strtoul(line_buf + 11, NULL, 0);
			hitag2_file_uid_present = true;
		}
		else if (strncmp(line_buf, "Hitag2 Counter:", 15) == 0)
		{
			hitag2_file_counter = (uint32_t)strtoul(line_buf + 15, NULL, 0);
			hitag2_file_counter_present = true;
		}
		else if (strncmp(line_buf, "Audi Key:", 9) == 0)
		{
			audi_file_key_present = ff_parse_hex_bytes(line_buf + 9, audi_file_key,
			                                           sizeof(audi_file_key)) ==
			                        sizeof(audi_file_key);
		}
		else if (strncmp(line_buf, "Audi Car:", 9) == 0)
		{
			uint8_t bytes[4];
			audi_file_car_value_present = ff_parse_hex_bytes(line_buf + 9, bytes, 4) == 4;
			if (audi_file_car_value_present)
				for (uint8_t i = 0; i < 4u; i++)
					audi_file_car_value = (audi_file_car_value << 8) | bytes[i];
		}
		else if (strncmp(line_buf, "Audi Key ID:", 12) == 0)
		{
			uint8_t bytes[4];
			audi_file_key_id_present = ff_parse_hex_bytes(line_buf + 12, bytes, 4) == 4;
			if (audi_file_key_id_present)
				for (uint8_t i = 0; i < 4u; i++)
					audi_file_key_id = (audi_file_key_id << 8) | bytes[i];
		}
		else if (strncmp(line_buf, "RAW_Data:", 9) == 0)
		{
			/* Parse signed values, write absolute values as Data: lines.
			 * Flipper RAW_Data lines can be thousands of chars —
			 * f_gets may split them across multiple reads.
			 * Uses the extracted raw line parser for cross-buffer handling. */
			subghz_raw_line_state_init(&raw_line_state);

			uint32_t *samples = sample_buf;
			uint16_t nsamples = subghz_parse_raw_data_line(
				line_buf + 9, line_complete, &raw_line_state, samples, FLIPPER_SUB_MAX_SAMPLES);

			if (nsamples > 0)
			{
				int pos = snprintf(out_buf, FLIPPER_SUB_OUT_MAX, "%s",
				                   SUB_GHZ_DATAFILE_DATA_KEYWORD);
				for (uint16_t si = 0; si < nsamples; si++)
				{
					pos += snprintf(&out_buf[pos],
					                (size_t)(FLIPPER_SUB_OUT_MAX - pos),
					                " %lu", (unsigned long)samples[si]);
					if (pos >= FLIPPER_SUB_OUT_MAX - 16)
					{
						strcat(out_buf, "\r\n");
						f_puts(out_buf, &f_sgh);
						pos = snprintf(out_buf, FLIPPER_SUB_OUT_MAX, "%s",
						               SUB_GHZ_DATAFILE_DATA_KEYWORD);
					}
				}
				if (pos > 6) /* more than just "Data:" */
				{
					strcat(out_buf, "\r\n");
					f_puts(out_buf, &f_sgh);
					has_data = true;
				}
			}
			/* If f_gets truncated this line, mark for continuation */
			in_raw_continuation = !line_complete;
		}
		else if (strncmp(line_buf, "Data:", 5) == 0)
		{
			/* M1 native .sgh format — Data: lines already contain unsigned
			 * values.  Pass them through to the temp file as-is. */
			f_puts(line_buf, &f_sgh);
			f_puts("\r\n", &f_sgh);
			has_data = true;
		}
	}

	f_close(&f_sub);

	if (is_key)
	{
		if (!key_file_loaded)
		{
			f_close(&f_sgh);
			f_unlink(FLIPPER_SUB_TMP_SGH);
			free(sample_buf); free(line_buf); free(out_buf);
			return 1;
		}
		frequency = key_file.frequency;
		strncpy(key_protocol, key_file.protocol, sizeof(key_protocol) - 1);
		strncpy(key_manufacture, key_file.manufacture, sizeof(key_manufacture) - 1);
		key_value = key_file.key;
		key_bit_count = key_file.bit_count;
		key_te = key_file.te;
		key_serial = key_file.serial;
		key_btn = key_file.button;
		key_cnt = key_file.counter;
		key_variant = key_file.variant;
		if (key_file.has_protocol_type)
			key_type = key_file.protocol_type;
		key_counter_mode = key_file.counter_mode;
		key_installer_code = key_file.installer_code;
		key_installer_code_present = key_file.has_installer_code;
		key_nice_one_crc = (uint8_t)key_file.key_2;
		key_nice_counter_mode = (uint8_t)key_file.counter_mode;
		key_nice_counter_replay = key_file.nice_counter_replay;
		key2_wide = key_file.key_2;
		key2_tail = (uint32_t)key_file.key_2;
		key2_present = key_file.has_key_2;

		const bool continental_raw = key_file.raw_len == 14u &&
		    (subghz_ascii_strcasecmp(key_protocol, "Continental RKE") == 0 ||
		     subghz_ascii_strcasecmp(key_protocol, "Continental-KR5V2X") == 0);
		const bool complete_raw = key_file.raw_len > 0u &&
		    (continental_raw ||
		     subghz_ascii_strcasecmp(key_protocol, "Lexus V0") == 0 ||
		     subghz_ascii_strcasecmp(key_protocol, "HondaV2&V3") == 0 ||
		     subghz_ascii_strcasecmp(key_protocol, "Honda V5") == 0 ||
		     subghz_ascii_strcasecmp(key_protocol, "Elero") == 0 ||
		     subghz_ascii_strcasecmp(key_protocol, "Somfy-IOHC") == 0);
		if (complete_raw)
		{
			raw_frame_len = key_file.raw_len;
			if (continental_raw)
			{
				for (uint8_t i = 0; i < 8u; i++)
					raw_frame[i] = (uint8_t)(key_value >> (56u - i * 8u));
				for (uint8_t i = 8u; i < 14u; i++)
					raw_frame[i] = (uint8_t)(key2_wide >> ((13u - i) * 8u));
			}
			else if (subghz_ascii_strcasecmp(key_protocol, "Honda V5") == 0)
			{
				for (uint8_t i = 0; i < 8u; i++)
				{
					raw_frame[i] = (uint8_t)(key_value >> (56u - i * 8u));
					raw_frame[i + 8u] = (uint8_t)(key2_wide >> (56u - i * 8u));
				}
				memcpy(raw_frame + 16, key_file.raw_tail, 6u);
			}
			else
			{
				memcpy(raw_frame, key_file.raw_tail, raw_frame_len);
			}
		}
	}

	/* ── 3b. KEY file: encode protocol → raw timing ── */
	if (is_key && key_protocol[0] != '\0' && key_bit_count > 0)
	{
		/* Apply the per-prepare button override.  For
		 * supported protocols (KeeLoq family) this mutates the parsed
		 * key_value to encode the requested button; for unsupported
		 * protocols it is a no-op.  The KeeLoq counter-mode encoder
		 * picks up the new button via its own extract_fields(); the
		 * generic OOK PWM encoder transmits the mutated value verbatim. */
		if (button_override >= 0)
		{
			uint64_t mutated = key_value;
			(void)subghz_button_override_apply(key_protocol, key_value,
			                                   (uint8_t)button_override,
			                                   &mutated);
			key_value = mutated;
		}

		/* Use the extracted key encoder for timing resolution + encoding */
		SubGhzKeyParams key_params;
		memset(&key_params, 0, sizeof(key_params));
		strncpy(key_params.protocol, key_protocol, sizeof(key_params.protocol) - 1);
		key_params.key_value = key_value;
		key_params.bit_count = key_bit_count;
		key_params.te        = key_te;
		key_params.repeat    = key_file.repeat;
		key_params.te_present = key_te_present;
		key_params.serial    = key_serial;
		key_params.serial_present = key_serial_present;
		key_params.btn       = key_btn;
		key_params.btn_present = key_btn_present;
		key_params.cnt       = key_cnt;
		key_params.cnt_present = key_cnt_present;
		key_params.rolling = key_rolling;
		key_params.rolling_present = key_rolling_present;
		key_params.variant = key_variant;
		key_params.counter_mode = subghz_ascii_strcasecmp(key_protocol, "Nice FloR-S") == 0
		    ? (key_nice_counter_replay ? 0xFFu : key_nice_counter_mode)
		    : (uint8_t)key_counter_mode;
		key_params.installer_code = key_installer_code;
		key_params.installer_code_present = key_installer_code_present;
		key_params.nice_one_crc = key_nice_one_crc;
		key_params.key2 = key2_wide;
		key_params.key2_present = key2_present;
		key_params.extra[0]  = (uint8_t)(key_fx & 0xFFu);
		/* VAG: serial (BE), frame type, AUT64 key index, original Key2. */
		key_params.extra[8]  = (uint8_t)(key_serial >> 24);
		key_params.extra[9]  = (uint8_t)(key_serial >> 16);
		key_params.extra[10] = (uint8_t)(key_serial >> 8);
		key_params.extra[11] = (uint8_t)(key_serial);
		key_params.extra[12] = (uint8_t)(key_type & 0xFFu);
		key_params.extra[13] = (uint8_t)(key_keyidx & 0xFFu);
		key_params.extra[14] = (uint8_t)(key2_tail >> 8);
		key_params.extra[15] = (uint8_t)(key2_tail & 0xFFu);
		if (subghz_ascii_strcasecmp(key_protocol, "Scher-Khan") == 0)
			key_params.extra[15] = (uint8_t)key_type;
		if (subghz_ascii_strcasecmp(key_protocol, "JLR V2") == 0)
			key_params.extra[0] = (uint8_t)(key2_wide >> 40);
		if (subghz_ascii_strcasecmp(key_protocol, "BelKorn") == 0)
		{
			for (uint8_t i = 0; i < 8u; i++)
				key_params.extra[i] = (uint8_t)(key2_wide >> (56u - i * 8u));
		}
		if (raw_frame_len == 14u)
			memcpy(key_params.extra, raw_frame, 14u);
		if (subghz_ascii_strcasecmp(key_protocol, "Honda V5") == 0 &&
		    raw_frame_len == 22u)
		{
			memcpy(key_params.extra, raw_frame + 16, 6u);
			key_params.extra_present = true;
		}
		const bool lexus_v0_raw = subghz_ascii_strcasecmp(key_protocol, "Lexus V0") == 0 &&
		                          raw_frame_len == 28u;
		const bool honda_v3_raw = subghz_ascii_strcasecmp(key_protocol, "HondaV2&V3") == 0 &&
		                          key_bit_count == 120u && raw_frame_len == 15u;
		const bool elero_raw = subghz_ascii_strcasecmp(key_protocol, "Elero") == 0 &&
		                       key_bit_count >= 232u && key_bit_count <= 320u &&
		                       (key_bit_count & 7u) == 0u &&
		                       raw_frame_len == key_bit_count / 8u;
		const bool somfy_iohc_raw = subghz_ascii_strcasecmp(key_protocol, "Somfy-IOHC") == 0 &&
		                            key_bit_count >= 88u && key_bit_count <= 272u &&
		                            (key_bit_count & 7u) == 0u &&
		                            raw_frame_len == key_bit_count / 8u;
		key_extension.raw = urmet_raw_len > 0u ? (const uint8_t *)sample_buf :
		                    lexus_v0_raw || honda_v3_raw || elero_raw || somfy_iohc_raw
		                        ? raw_frame : NULL;
		key_extension.raw_len = urmet_raw_len > 0u ? urmet_raw_len :
		                        lexus_v0_raw || honda_v3_raw || elero_raw || somfy_iohc_raw
		                            ? raw_frame_len : 0u;
		key_extension.gaps = urmet_gap_count > 0u
		                         ? (const uint8_t *)sample_buf + 64 : NULL;
		key_extension.gap_count = urmet_gap_count;
		key_params.extension = &key_extension;

		if (subghz_ascii_strcasecmp(key_protocol, "Audi V3") == 0)
		{
			memcpy(key_params.audi_key, audi_file_key, sizeof(key_params.audi_key));
			key_params.audi_key_present = audi_file_key_present;
			key_params.audi_car_value = audi_file_car_value;
			key_params.audi_car_value_present = audi_file_car_value_present;
			key_params.audi_key_id = audi_file_key_id;
			key_params.audi_key_id_present = audi_file_key_id_present;
		}
		if (subghz_ascii_strcasecmp(key_protocol, "BMW/Mini V3") == 0)
		{
			memcpy(key_params.hitag2_key, hitag2_file_key,
			       sizeof(key_params.hitag2_key));
			key_params.hitag2_key_present = hitag2_file_key_present;
			key_params.hitag2_uid = hitag2_file_uid;
			key_params.hitag2_uid_present = hitag2_file_uid_present;
			key_params.hitag2_counter = hitag2_file_counter;
			key_params.hitag2_counter_present = hitag2_file_counter_present;
		}
		const SubGhzProtoPirateId pirate_id =
		    subghz_proto_pirate_find_by_name(key_params.protocol);
		const bool hitag2_rke =
		    subghz_ascii_strcasecmp(key_protocol, "Hitag2") == 0;
		if (pirate_id != SubGhzProtoPirate_Unknown || hitag2_rke)
		{
		if (pirate_id == SubGhzProtoPirate_FiatV1 ||
		    pirate_id == SubGhzProtoPirate_FiatV2 ||
		    pirate_id == SubGhzProtoPirate_RenaultV1 || hitag2_rke)
		{
			const SubGhzHitag2KeyOrder order =
			    subghz_hitag2_key_protocol_order(key_protocol);
			const uint32_t uid = key_serial_present
			                         ? key_serial : (uint32_t)(key_value >> 32);
			const uint32_t hop = hitag2_rke ? (uint32_t)key2_wide
			                                                : (uint32_t)key_value;
			const uint16_t counter = key_cnt_present
			                             ? (uint16_t)key_cnt
			                             : (uint16_t)((key_value >> (hitag2_rke ? 18 : 16)) &
			                                          0x03FFu);
			const uint8_t button = key_btn ? (uint8_t)key_btn
			                               : (uint8_t)((key_value >> (hitag2_rke ? 28 : 60)) &
			                                           0x0Fu);
			if (hitag2_file_key_present)
			{
				SubGhzHitag2KeyRecord record = {
				    .has_key = true, .epoch = hitag2_file_epoch};
				if (order == HITAG2_KEY_ORDER_FIAT_BCM)
					subghz_hitag2_key_rotate(hitag2_file_key, record.key);
				else
					memcpy(record.key, hitag2_file_key, 6);
				key_params.hitag2_key_present = subghz_hitag2_key_verify(
				    &record, order, uid, counter, button, hop,
				    order == HITAG2_KEY_ORDER_STANDARD ? 8u : 1u,
				    key_params.hitag2_key, &key_params.hitag2_epoch);
			}
			else
			{
				key_params.hitag2_key_present = subghz_hitag2_key_store_lookup(
				    key_protocol, uid, counter, button, hop,
				    key_params.hitag2_key, &key_params.hitag2_epoch);
			}
		}
		if (pirate_id == SubGhzProtoPirate_FordV1)
		{
			/* Natural upstream layout: Key = raw[0..6], Key_2 = raw[7..14],
			 * Key_3 = CRC16 in its low two bytes. */
			for (uint8_t i = 0; i < 8u; i++)
				key_params.extra[i] =
				    (uint8_t)(key2_wide >> (56u - i * 8u));
			key_params.extra[8] = (uint8_t)(key3_crc >> 8);
			key_params.extra[9] = (uint8_t)key3_crc;
		}
		else if (pirate_id == SubGhzProtoPirate_FordV2)
		{
			for (uint8_t i = 0; i < 5u; i++)
				key_params.extra[i] =
				    (uint8_t)(tail_raw >> (32u - i * 8u));
		}
		else if (pirate_id == SubGhzProtoPirate_KiaV0)
		{
			/* ProtoPirate stores the Kia V0 sub-type (1=Kia 2=Suzuki
			 * 3=Honda 4=Mitsubishi) in the "Type:" field. */
			if (key_type >= 1u && key_type <= 4u)
				key_params.extra[0] = (uint8_t)key_type;
		}
		else if (pirate_id == SubGhzProtoPirate_RenaultV0)
		{
			/* Upstream "Key2" 18-bit tail word → extra[0..2]; when present
			 * the encoder transmits the captured frame verbatim instead of
			 * rebuilding the parity (the upstream rebuild model does not
			 * fold the serial and fails the decoder's checksum gate for
			 * most serials). */
			key_params.extra[0] = (uint8_t)(key2_wide >> 16);
			key_params.extra[1] = (uint8_t)(key2_wide >> 8);
			key_params.extra[2] = (uint8_t)key2_wide;
		}
		else if (pirate_id == SubGhzProtoPirate_RenaultV1)
		{
			key_params.extra[0] = (uint8_t)(key2_wide >> 16);
			key_params.extra[1] = (uint8_t)(key2_wide >> 8);
			key_params.extra[2] = (uint8_t)key2_wide;
		}
		else if (pirate_id == SubGhzProtoPirate_FiatV1)
		{
			/* Packed Key_2 (m1_fiat_v1_pack_key2): 6-byte matched Hitag2
			 * key in bits 47..0, tail bits in bits 49..50. */
			for (uint8_t i = 0; i < 6u; i++)
				key_params.extra[i] =
				    (uint8_t)(key2_wide >> (40u - i * 8u));
			key_params.extra[6] = (uint8_t)((key2_wide >> 49) & 0x03u);
		}
		else if (pirate_id == SubGhzProtoPirate_ChryslerV0)
		{
			/* Upstream "Key_2" 16-bit second wire word → extra[9..10]
			 * (extra[0..8] stays the encoder's plaintext block); when
			 * present the encoder replays the captured 80-bit frame
			 * verbatim instead of rebuilding from plaintext blocks. */
			key_params.extra[9]  = (uint8_t)(key2_wide >> 8);
			key_params.extra[10] = (uint8_t)key2_wide;
		}
		if (pirate_id == SubGhzProtoPirate_KiaV6 ||
		    pirate_id == SubGhzProtoPirate_VAG ||
		    pirate_id == SubGhzProtoPirate_KiaV3 ||
		    pirate_id == SubGhzProtoPirate_KiaV4 ||
		    pirate_id == SubGhzProtoPirate_ScherKhan ||
		    pirate_id == SubGhzProtoPirate_FiatV2 ||
		    pirate_id == SubGhzProtoPirate_RenaultV1)
		{
			uint32_t initial_counter = key_cnt;
			if (pirate_id == SubGhzProtoPirate_KiaV6 &&
			    !key_cnt_present)
				initial_counter = (uint32_t)key_value;
			bool can_cache_counter = true;
			if ((pirate_id == SubGhzProtoPirate_KiaV3 ||
			     pirate_id == SubGhzProtoPirate_KiaV4) &&
			    !key_cnt_present)
				can_cache_counter =
				    subghz_proto_pirate_kia_v3_v4_resolve_counter(
				        &key_params, &initial_counter);
			if (can_cache_counter)
			{
				key_params.cnt = subghz_proto_pirate_counter_get(
				    &s_proto_pirate_counter, sub_path,
				    (uint8_t)pirate_id, initial_counter,
				    key_value ^ ((uint64_t)key_serial << 32) ^ key_cnt);
				key_params.cnt_present = true;
			}
		}
		}

		uint32_t npairs = 0;
		SubGhzRawPair *pairs = NULL;
		uint32_t pairs_per_rep;

		/* Protocol-specific encoders for non-standard waveforms (e.g. Magellan) */
		if (subghz_key_use_custom_encoder(&key_params))
		{
			const uint8_t custom_reps =
			    subghz_key_custom_default_repetitions(&key_params);
			uint32_t max_pairs =
			    subghz_key_custom_required_pairs(&key_params, custom_reps);
			if (max_pairs == 0)
			{
				f_close(&f_sgh);
				f_unlink(FLIPPER_SUB_TMP_SGH);
				free(sample_buf); free(line_buf); free(out_buf);
				return SUBGHZ_KEY_ERR_UNSUPPORTED;
			}
			pairs = (SubGhzRawPair *)malloc(max_pairs * sizeof(SubGhzRawPair));
			if (!pairs)
			{
				f_close(&f_sgh);
				f_unlink(FLIPPER_SUB_TMP_SGH);
				free(sample_buf); free(line_buf); free(out_buf);
				return 1;
			}
			npairs = subghz_key_encode_custom(&key_params, pairs, max_pairs,
			                                  custom_reps);
			pairs_per_rep = npairs > 0
			                    ? (npairs + custom_reps - 1u) / custom_reps
			                    : 0;

			proto_pirate_counter_mask =
			    subghz_proto_pirate_counter_advance_mask(pirate_id, npairs);
			advance_proto_pirate_counter =
			    proto_pirate_counter_mask != 0u;
		}
		else
		{
			/* Generic OOK PWM encoding */
			SubGhzKeyTiming key_timing;
			uint8_t resolve_ret = subghz_key_resolve_timing(&key_params, &key_timing);
			if (resolve_ret != SUBGHZ_KEY_OK)
			{
				/*
				 * KeeLoq counter-mode replay: when the timing resolver
				 * returns ERR_DYNAMIC (6) for a KeeLoq-family protocol AND
				 * a Manufacture name is present in the .sub file, attempt
				 * to look up the manufacturer master key and encode a
				 * counter-incremented hop word.
				 *
				 * The keystore is loaded lazily from:
				 *   0:/SUBGHZ/keeloq_mfcodes
				 * Export this file from a Flipper Zero using RocketGod's
				 * SubGHz Toolkit app.
				 */
				if (resolve_ret == SUBGHZ_KEY_ERR_DYNAMIC &&
				    keeloq_is_keeloq_protocol(key_params.protocol) &&
				    key_manufacture[0] != '\0')
				{
					/* Lazy-load the manufacturer key table */
					if (keeloq_mfkeys_count() == 0)
						keeloq_mfkeys_load();

					KeeLoqEncParams kl_params;
					kl_params.protocol    = key_params.protocol;
					kl_params.manufacture = key_manufacture;
					kl_params.key_value   = key_value;
					kl_params.bit_count   = key_bit_count;
					kl_params.te          = key_te;
					/* Wire the parsed CounterMode field from
					 * the .sub file.  STATIC bypasses the counter-increment
					 * step in the KeeLoq encoder so the captured hop word
					 * replays verbatim; INCREMENT (the default for files
					 * that omit the field) preserves the historical
					 * decrypt → counter+1 → re-encrypt behaviour. */
					kl_params.static_counter =
					    (key_counter_mode == FLIPPER_SUBGHZ_COUNTER_MODE_STATIC);

					SubGhzRawPair *kl_pairs  = NULL;
					uint32_t       kl_npairs = 0;

					KeeLoqEncResult kl_res = keeloq_encode_replay(
					    &kl_params, &kl_pairs, &kl_npairs,
						    key_params.repeat > 0u ? (uint8_t)key_params.repeat : 3u);

					if (kl_res == KEELOQ_ENC_OK && kl_pairs && kl_npairs > 0)
					{
						pairs          = kl_pairs;
						npairs         = kl_npairs;
						pairs_per_rep  = keeloq_pairs_per_rep(
						                     KEELOQ_PREAMBLE_PULSES, 64U);
					}
					else
					{
						uint8_t ret_code = SUBGHZ_KEY_ERR_DYNAMIC;

						/*
						 * Preserve the existing dynamic-error behavior for
						 * "no key found"/generic encode failures, but surface
						 * allocation failure distinctly so callers/UI do not
						 * misreport it as a dynamic-code issue.
						 */
						if (kl_res == KEELOQ_ENC_NOMEM)
							ret_code = 1;

						f_close(&f_sgh);
						f_unlink(FLIPPER_SUB_TMP_SGH);
						free(sample_buf); free(line_buf); free(out_buf);
						return ret_code;
					}
				}
				else
				{
					f_close(&f_sgh);
					f_unlink(FLIPPER_SUB_TMP_SGH);
					free(sample_buf); free(line_buf); free(out_buf);
					return resolve_ret; /* 6 = rolling/weather/TPMS, 7 = unsupported */
				}
			}
			else
			{
				/* Encode repetitions of the signal into raw timing pairs.
				 * For low-TE signals (TE < 250µs), scale up repetitions so
				 * that each DMA burst carries enough signal duration for
				 * reliable receiver detection.  Target: each burst ≈ 140ms
				 * (matches default TE=370 with 3 reps). */
				uint8_t reps = key_params.repeat > 0u
				                   ? (uint8_t)key_params.repeat
				                   : subghz_low_te_calc_reps(key_te);
				uint32_t clamped_bits = (key_bit_count > 64) ? 64 : key_bit_count;
				pairs_per_rep = clamped_bits + 1; /* data bits + sync gap */
				uint32_t max_pairs = pairs_per_rep * reps;
				pairs = (SubGhzRawPair *)malloc(max_pairs * sizeof(SubGhzRawPair));
				if (!pairs)
				{
					f_close(&f_sgh);
					f_unlink(FLIPPER_SUB_TMP_SGH);
					free(sample_buf); free(line_buf); free(out_buf);
					return 1;
				}

				npairs = subghz_key_encode(&key_params, &key_timing, pairs, max_pairs, reps);
			}
		}

		/* Write encoded pairs as Data: lines to the temp .sgh file.
		 * The caller controls how many times the file is replayed per TX session;
		 * combined with the scaled in-file reps, total TX duration scales with
		 * the caller's repeat count and the TE value. */
		if (npairs > 0)
		{
			if (!subghz_raw_pairs_write_data(
			        pairs, npairs, pairs_per_rep, out_buf, FLIPPER_SUB_OUT_MAX,
			        subghz_write_replay_data_line, &f_sgh))
			{
				free(pairs);
				f_close(&f_sgh);
				f_unlink(FLIPPER_SUB_TMP_SGH);
				free(sample_buf); free(line_buf); free(out_buf);
				return 1;
			}
			has_data = true;
		}
		free(pairs);
	}

	f_close(&f_sgh);

	free(sample_buf);
	free(line_buf);
	free(out_buf);

	if (!has_data || frequency == 0)
	{
		f_unlink(FLIPPER_SUB_TMP_SGH);
		return 2; /* no data or missing frequency */
	}

	/* ── 4. Use exact frequency via CUSTOM mode ── */
	if (profile_idx >= 0)
	{
		const SubGhzModemProfile *profile = subghz_modem_profile_get(profile_idx);
		if (profile != NULL)
			modulation = profile->mod;
	}

	freq_mhz = (float)frequency / 1000000.0f;
	subghz_replay_freq = freq_mhz;
	subghz_replay_mod  = modulation;

	if (frequency < SUBGHZ_MIN_FREQ_HZ || frequency > SUBGHZ_MAX_FREQ_HZ)
	{
		f_unlink(FLIPPER_SUB_TMP_SGH);
		return 3; /* unsupported frequency */
	}

	subghz_custom_freq_hz = frequency;
	subghz_replay_band    = subghz_freq_hz_to_band(frequency);
	subghz_replay_channel = 0;
	/* Propagate parsed modulation so sub_ghz_set_opmode uses it for CUSTOM band */
	subghz_scan_config.modulation = modulation;
	subghz_scan_config.profile_idx = profile_idx;

	/* Standard band configs (300–433.92 MHz) are OOK-only.  Force CUSTOM
	 * band for FSK so the modulation-aware CUSTOM handler loads the 915
	 * FSK radio config and retunes to the target frequency. */
	if (modulation == MODULATION_FSK && subghz_replay_band != SUB_GHZ_BAND_CUSTOM)
		subghz_replay_band = SUB_GHZ_BAND_CUSTOM;

	if (advance_proto_pirate_counter)
		subghz_proto_pirate_counter_advance(&s_proto_pirate_counter,
		                                    proto_pirate_counter_mask);

	/* ── 5. Set up datfile_info → temp .sgh ── */
	strncpy((char *)datfile_info.dat_filename, FLIPPER_SUB_TMP_SGH,
	        sizeof(datfile_info.dat_filename) - 1);
	datfile_info.dat_filename[sizeof(datfile_info.dat_filename) - 1] = '\0';

	/* Conversion done; globals set.  Caller is responsible for driving TX
	 * (sub_ghz_replay_start_async + continue_async) and for unlinking the
	 * temp .sgh after completion / abort. */
	return 0;

#undef FLIPPER_SUB_LINE_MAX
#undef FLIPPER_SUB_OUT_MAX
#undef FLIPPER_SUB_MAX_SAMPLES
} // subghz_replay_flipper_to_tmp_repeat

uint8_t subghz_replay_flipper_to_tmp(const char *sub_path)
{
	return subghz_replay_flipper_to_tmp_repeat(sub_path, 0);
}
