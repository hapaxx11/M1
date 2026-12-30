/* See COPYING.txt for license details. */

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_sdcard.h"
#include "m1_sdcard_man.h"
#include "m1_file_browser.h"
#include "m1_file_util.h"
#include "m1_virtual_kb.h"
#include "m1_storage.h"
#include "m1_rng.h"
#include "nfc_file.h"
#include "nfc_storage.h"
#include "nfc_ctx.h"
#include "nfc_dump_format.h"
#include "nfc_classify.h"
#include "nfc_file_parse.h"
#include "mfc_layout.h"
#include "uiView.h"
#include "privateprofilestring.h"
#include "m1_nfc.h"
#include "logger.h"
#include "res_string.h"

/* Storage returns errors to callers without logging card paths or identifiers. */
#undef platformLog
#define platformLog(...) ((void)0)

#define DRIVE0_NFC     "0:/NFC"
#define NFC_FILE_EXTENSION_TMP		"nfc"
#define NFC_FILE_PREFIX			"nfc_"
#define NFC_FILE_EXTENSION		".nfc"

#define CONCAT_FILEPATH_FILENAME(fpath, fname) fpath fname

// External dump buffers (defined in m1_nfc.c)
extern uint8_t g_nfc_dump_buf[];
extern uint8_t g_nfc_valid_bits[];

static void nfc_write_line(FIL *file, const char *line)
{
	m1_fb_write_to_file(file, line, strlen(line));
}

static void nfc_write_text_field(FIL *file, char *line, size_t line_size,
                                 const char *key, const char *value)
{
	if (snprintf(line, line_size, "%s: %s\r\n", key, value) > 0)
		nfc_write_line(file, line);
}

typedef enum {
    NFC_EMV_SAVE_TEXT,
    NFC_EMV_SAVE_HEX,
    NFC_EMV_SAVE_CODE,
    NFC_EMV_SAVE_UINT,
} nfc_emv_save_kind_t;

typedef struct {
    const char *key;
    uint16_t offset;
    uint8_t size;
    nfc_emv_save_kind_t kind;
} nfc_emv_save_field_t;

#define NFC_EMV_SAVE_TEXT_FIELD(key, member, size) \
    {key, offsetof(nfc_emv_application_t, member), size, NFC_EMV_SAVE_TEXT}
#define NFC_EMV_SAVE_HEX_FIELD(key, member, size) \
    {key, offsetof(nfc_emv_application_t, member), size, NFC_EMV_SAVE_HEX}

static const nfc_emv_save_field_t nfc_emv_save_fields[] = {
    NFC_EMV_SAVE_TEXT_FIELD("Cardholder name", cardholder_name, NFC_EMV_CARDHOLDER_MAX),
    NFC_EMV_SAVE_TEXT_FIELD("Application name", application_name, NFC_EMV_TEXT_MAX),
    NFC_EMV_SAVE_TEXT_FIELD("Application label", application_label, NFC_EMV_TEXT_MAX),
    NFC_EMV_SAVE_HEX_FIELD("Application interchange profile", application_interchange_profile, 2),
    {"Country code", offsetof(nfc_emv_application_t, country_code), 2, NFC_EMV_SAVE_CODE},
    {"Currency code", offsetof(nfc_emv_application_t, currency_code), 2, NFC_EMV_SAVE_CODE},
    NFC_EMV_SAVE_HEX_FIELD("Expiration year", expiration_year, 1),
    NFC_EMV_SAVE_HEX_FIELD("Expiration month", expiration_month, 1),
    NFC_EMV_SAVE_HEX_FIELD("Expiration day", expiration_day, 1),
    NFC_EMV_SAVE_HEX_FIELD("Effective year", effective_year, 1),
    NFC_EMV_SAVE_HEX_FIELD("Effective month", effective_month, 1),
    NFC_EMV_SAVE_HEX_FIELD("Effective day", effective_day, 1),
    {"PIN try counter", offsetof(nfc_emv_application_t, pin_try_counter), 1, NFC_EMV_SAVE_UINT},
};

static void nfc_write_desfire_hex(FIL *file, char *line, size_t line_size,
                                  const char *key, const uint8_t *data,
                                  size_t length, size_t group)
{
	if (nfc_desfire_format_hex_line(line, line_size, key, data, length, group))
		nfc_write_line(file, line);
}

static void nfc_write_word_group(FIL *file, char *line, size_t line_size,
                                 const char *key, const uint16_t *words, uint8_t count)
{
	if (count > NFC_FELICA_SERVICE_MAX) return;
	uint8_t data[NFC_FELICA_SERVICE_MAX * 2U];
	for (uint8_t i = 0; i < count; i++) {
		data[i * 2U] = words[i] >> 8;
		data[i * 2U + 1U] = words[i];
	}
	nfc_write_desfire_hex(file, line, line_size, key, data, count * 2U, 1);
}

static bool nfc_mfc_key_cache_save(PCNFC_RUN_CTX ctx)
{
	if (!ctx || ctx->file.source_kind != LIVE_CARD ||
	    ctx->head.family != M1NFC_FAM_CLASSIC || !ctx->dump.data ||
	    ctx->dump.unit_size != MFC_BLOCK_SIZE)
		return false;
	uint64_t masks[] = {ctx->mfc_key_a_mask, ctx->mfc_key_b_mask};
	if ((masks[0] | masks[1]) == 0) return true;

	char path[MFC_KEY_CACHE_PATH_MAX];
	if (!mfc_key_cache_path(ctx->head.uid, ctx->head.uid_len, path, sizeof(path)))
		return false;
	f_mkdir(DRIVE0_NFC);
	f_mkdir(DRIVE0_NFC "/.cache");
	FIL file;
	if (f_open(&file, path, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return false;

	uint16_t sectors = mfc_layout_from_sak(ctx->head.a.sak).total_sectors;
	char line[80];
	bool ok = f_puts("Filetype: Flipper NFC keys\r\nVersion: 1\r\n", &file) >= 0;
	if (ok) {
		snprintf(line, sizeof(line), "Mifare Classic type: %s\r\n", mfc_type_name(sectors));
		ok = f_puts(line, &file) >= 0;
	}
	for (uint8_t type = 0; type < 2U && ok; type++) {
		snprintf(line, sizeof(line), "Key %c map: %08lX%08lX\r\n", type ? 'B' : 'A',
		         (unsigned long)(masks[type] >> 32), (unsigned long)masks[type]);
		ok = f_puts(line, &file) >= 0;
	}
	for (uint16_t sector = 0; sector < sectors && ok; sector++) {
		uint16_t trailer = mfc_sector_first_block(sector) +
		                   mfc_sector_block_count(sector, sectors) - 1U;
		if (trailer >= ctx->dump.unit_count) break;
		for (uint8_t type = 0; type < 2U && ok; type++) {
			if ((masks[type] & (UINT64_C(1) << sector)) == 0) continue;
			char key_text[MFC_KEY_BYTES * 2U + 1U];
			mfc_format_key_line(ctx->dump.data + trailer * MFC_BLOCK_SIZE + (type ? 10U : 0U),
			                    key_text);
			snprintf(line, sizeof(line), "Key %c sector %u: %s\r\n",
			         type ? 'B' : 'A', (unsigned)sector, key_text);
			ok = f_puts(line, &file) >= 0;
		}
	}
	if (f_close(&file) != FR_OK) ok = false;
	if (!ok) f_unlink(path);
	return ok;
}

/*============================================================================*/
/**
 * @brief Load NFC profile from file
 * 
 * Validates file extension and loads NFC card data from file.
 * Uses nfc_storage_load_file() internally to parse the file.
 * 
 * @param f File info structure from storage_browse()
 * @param ext File extension to validate (e.g., "nfc")
 * @return true on success, false on failure
 */
/*============================================================================*/
bool nfc_profile_load(const S_M1_file_info *f, const char* ext)
{
	char file_path[128];
	bool binary = IsValidFileSpec(f, "bin");
	nfc_storage_result_t nfc_ret;

	if (!binary && !IsValidFileSpec(f, ext))
		return false;
	fu_path_combine(file_path, sizeof(file_path), f->dir_name, f->file_name);
	if (binary)
		nfc_ret = nfc_storage_load_bin(file_path, g_nfc_dump_buf, sizeof(g_nfc_dump_buf),
		                               g_nfc_valid_bits, sizeof(g_nfc_valid_bits));
	else
		nfc_ret = nfc_storage_load_file(file_path, g_nfc_dump_buf, sizeof(g_nfc_dump_buf),
		                                g_nfc_valid_bits, sizeof(g_nfc_valid_bits));
	if (nfc_ret != NFC_STORAGE_OK) {
		platformLog("NFC load failed: %d\r\n", nfc_ret);
		return false;
	}
	nfc_run_ctx_t* c = nfc_ctx_get();
	if (c) {
		strncpy(c->file.path, file_path, sizeof(c->file.path) - 1);
		c->file.path[sizeof(c->file.path) - 1] = '\0';
	}
	return true;
}

bool nfc_profile_load_path(const char *path)
{
	char directory[NFC_PATH_MAX];
	S_M1_file_info file;

	if (path == NULL || strlen(path) >= NFC_PATH_MAX)
		return false;
	fu_get_directory_path(path, directory, sizeof(directory));
	file.dir_name = directory;
	file.file_name = (char *)fu_get_filename(path);
	file.file_is_selected = true;
	file.status = 0;
	return nfc_profile_load(&file, "nfc");
}

/*============================================================================*/
/**
 * @brief Save NFC profile to file
 * 
 * Saves NFC card context data to file in M1 NFC device format.
 * 
 * @param fp Full file path to save to
 * @param ctx NFC context containing card data
 * @return true on success, false on failure
 */
/*============================================================================*/
static bool nfc_profile_save_mode(const char *fp, PCNFC_RUN_CTX ctx, BYTE open_mode)
{
	FIL nfc_file;
	char line[224];
	uint8_t ret;

	if (!fp || !ctx) {
		return false;
	}

	ret = f_open(&nfc_file, fp, open_mode | FA_WRITE);
	if (ret != FR_OK) {
		platformLog("nfc_profile_save: Error creating file '%s'\r\n", fp);
		return false;
	}

	// Write header
	strcpy(line, "Filetype: M1 NFC device\r\n");
	nfc_write_line(&nfc_file, line);
	strcpy(line, "Version: 4\r\n");
	nfc_write_line(&nfc_file, line);

	// Device type
	const char* devtype = "NFC";
	switch (ctx->head.tech) {
	case NFC_TX_A: {
		nfc_mfc_plus_info_t plus;
		if (nfc_mfc_plus_identify_card(ctx->head.a.sak, ctx->head.a.atqa[0],
		                               ctx->head.a.ats, ctx->head.a.ats_len,
		                               ctx->desfire.version,
		                               ctx->desfire.version_valid ? NFC_DESFIRE_VERSION_SIZE : 0U,
		                               &plus))
			devtype = "Mifare Plus";
		else if (ctx->head.family == M1NFC_FAM_DESFIRE) devtype = "Mifare DESFire";
		else if (ctx->head.family == M1NFC_FAM_NTAG4XX) devtype = "NTAG4xx";
		else if (ctx->head.family == M1NFC_FAM_EMV) devtype = "EMV";
		else if (ctx->head.a.ats_len > 0) devtype = "ISO14443-4A";
		else if (ctx->head.family == M1NFC_FAM_CLASSIC) devtype = "Classic";
		else if (ctx->head.family == M1NFC_FAM_ULTRALIGHT)
				devtype = ctx->t2t.ultralight_c ? "Mifare Ultralight C" : "Ultralight/NTAG";
		else devtype = "ISO14443A";
		break;
	}
	case NFC_TX_B:
		if (ctx->head.family == M1NFC_FAM_ST25TB) devtype = "ST25TB";
		else if (ctx->head.b.is_iso_dep) devtype = "ISO14443-4B";
		else devtype = "ISO14443-3B";
		break;
	case NFC_TX_F:  devtype = "Felica";      break;
	case NFC_TX_V:
		if (ctx->head.family == M1NFC_FAM_ICLASS) devtype = "PicoPass";
		else devtype = "ISO15693";
		break;
	default:        devtype = "NFC";         break;
	}
	snprintf(line, sizeof(line), "Device type: %s\r\n", devtype);
	nfc_write_line(&nfc_file, line);
	if (ctx->head.tech == NFC_TX_V && ctx->head.family == M1NFC_FAM_15693 &&
	    ctx->dump.unit_size > 0) {
		snprintf(line, sizeof(line), "Block Count: %lu\r\nBlock Size: %u\r\n",
		         (unsigned long)ctx->dump.unit_count, ctx->dump.unit_size);
		nfc_write_line(&nfc_file, line);
		uint16_t count = ctx->nfcv_security_count;
		if (count > ctx->dump.unit_count || count > sizeof(ctx->nfcv_security))
			count = 0;
		for (uint16_t offset = 0; offset < count; offset += 16U) {
			uint16_t chunk = count - offset;
			if (chunk > 16U) chunk = 16U;
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "Security Status",
			                      &ctx->nfcv_security[offset], chunk, 1);
		}
	}
	if (ctx->head.family == M1NFC_FAM_15693) {
		if (ctx->nfcv_system_flags & 0x01U)
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "DSFID", &ctx->nfcv_dsfid, 1, 1);
		if (ctx->nfcv_system_flags & 0x02U)
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "AFI", &ctx->nfcv_afi, 1, 1);
		if (ctx->nfcv_system_flags & 0x08U)
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "IC Reference", &ctx->nfcv_ic_ref, 1, 1);
	}
	if (ctx->head.family == M1NFC_FAM_15693 && ctx->slix_signature_valid)
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "Signature",
		                      ctx->slix_signature, sizeof(ctx->slix_signature), 1);
	if (ctx->head.family == M1NFC_FAM_15693 &&
	    nfc_slix_type_name(ctx->head.uid, ctx->head.uid_len)) {
		snprintf(line, sizeof(line), "Capabilities: %s\r\n",
		         ctx->slix_accept_all_passwords ? "AcceptAllPasswords" : "Default");
		nfc_write_line(&nfc_file, line);
		static const char *const password_keys[NFC_SLIX_PASSWORD_COUNT] = {
			"Password Read", "Password Write", "Password Privacy", "Password Destroy", "Password EAS",
		};
		for (uint8_t type = 0; type < NFC_SLIX_PASSWORD_COUNT; type++) {
			if ((ctx->slix_password_valid & (1U << type)) == 0) continue;
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), password_keys[type],
			                      ctx->slix_passwords[type], sizeof(ctx->slix_passwords[type]), 1);
		}
		if (nfc_slix_privacy_supported(ctx->head.uid, ctx->head.uid_len)) {
			snprintf(line, sizeof(line), "Privacy Mode: %s\r\n",
			         ctx->slix_privacy ? "true" : "false");
			nfc_write_line(&nfc_file, line);
		}
	}
	if (ctx->head.family == M1NFC_FAM_15693 && ctx->slix_nxp_info_valid) {
		snprintf(line, sizeof(line),
		         "Protection Pointer: %02X\r\nProtection Condition: %02X\r\n"
		         "Lock EAS: %s\r\nLock PPL: %s\r\n",
		         ctx->slix_nxp_info.pointer, ctx->slix_nxp_info.condition,
		         (ctx->slix_nxp_info.lock_bits & NFC_SLIX_LOCK_EAS) ? "true" : "false",
		         (ctx->slix_nxp_info.lock_bits & NFC_SLIX_LOCK_PPL) ? "true" : "false");
		nfc_write_line(&nfc_file, line);
	}

	uint8_t saved_uid[10];
	memcpy(saved_uid, ctx->head.uid, ctx->head.uid_len);
	if (ctx->head.family == M1NFC_FAM_ST25TB ||
	    (ctx->head.family == M1NFC_FAM_15693 && ctx->head.uid_len == 8 &&
	     ctx->head.uid[7] == 0xE0U))
		nfc_uid_reverse(saved_uid, ctx->head.uid_len);
	nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "UID",
	                      saved_uid, ctx->head.uid_len, 1);
	if (ctx->head.family == M1NFC_FAM_ULTRALIGHT) {
		uint8_t version[8];
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "Signature",
		                      ctx->t2t.signature, sizeof(ctx->t2t.signature), 1);
		if (nfc_ctx_get_t2t_version(version) == sizeof(version))
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "Mifare version",
			                      version, sizeof(version), 1);
		char key[16];
		for (uint8_t i = 0; i < 3U; i++) {
			snprintf(line, sizeof(line), "Counter %u: %lu\r\n", i,
			         (unsigned long)ctx->t2t.counters[i]);
			nfc_write_line(&nfc_file, line);
			snprintf(key, sizeof(key), "Tearing %u", i);
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), key,
			                      &ctx->t2t.tearing[i], 1, 1);
		}
		snprintf(line, sizeof(line), "Failed authentication attempts: %lu\r\n",
		         (unsigned long)ctx->t2t.auth_attempts);
		nfc_write_line(&nfc_file, line);
	}
	if (ctx->head.tech == NFC_TX_B && ctx->head.family != M1NFC_FAM_ST25TB &&
	    ctx->head.b.has_metadata) {
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "Application data",
		                      ctx->head.b.application_data,
		                      sizeof(ctx->head.b.application_data), 1);
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "Protocol info",
		                      ctx->head.b.protocol_info, sizeof(ctx->head.b.protocol_info), 1);
	}

	// ATQA and SAK (for Tech A)
	if (ctx->head.tech == NFC_TX_A) {
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "ATQA", ctx->head.a.atqa, 2, 1);
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "SAK", &ctx->head.a.sak, 1, 1);
	}

	if (ctx->head.a.ats_len > 0)
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "ATS",
		                      ctx->head.a.ats, ctx->head.a.ats_len, 1);

	nfc_mfc_plus_info_t plus_info = {0};
	if (nfc_mfc_plus_identify_card(ctx->head.a.sak, ctx->head.a.atqa[0],
	                               ctx->head.a.ats, ctx->head.a.ats_len,
	                               ctx->desfire.version,
	                               ctx->desfire.version_valid ? NFC_DESFIRE_VERSION_SIZE : 0U,
	                               &plus_info)) {
		snprintf(line, sizeof(line), "Card Type: Mifare Plus %s\r\n",
		         nfc_mfc_plus_type_name(plus_info.type));
		nfc_write_line(&nfc_file, line);
		snprintf(line, sizeof(line), "Security Level: SL%u\r\nMemory Size: %uK\r\n",
		         plus_info.security_level, plus_info.size);
		nfc_write_line(&nfc_file, line);
	}

	if (ctx->head.family == M1NFC_FAM_EMV) {
		const nfc_emv_application_t *app = &ctx->emv;
		snprintf(line, sizeof(line), "PAN length: %u\r\n", app->pan_len);
		nfc_write_line(&nfc_file, line);
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "PAN", app->pan, app->pan_len, 1);
		snprintf(line, sizeof(line), "AID length: %u\r\n", app->aid_len);
		nfc_write_line(&nfc_file, line);
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "AID", app->aid, app->aid_len, 1);
		for (uint8_t i = 0; i < sizeof(nfc_emv_save_fields) / sizeof(nfc_emv_save_fields[0]); i++) {
			const nfc_emv_save_field_t *field = &nfc_emv_save_fields[i];
			const uint8_t *value = (const uint8_t *)app + field->offset;
			if (field->kind == NFC_EMV_SAVE_TEXT) {
				nfc_write_text_field(&nfc_file, line, sizeof(line), field->key, (const char *)value);
			} else if (field->kind == NFC_EMV_SAVE_UINT) {
				snprintf(line, sizeof(line), "%s: %u\r\n", field->key, *value);
				nfc_write_line(&nfc_file, line);
			} else {
				uint8_t code[2];
				if (field->kind == NFC_EMV_SAVE_CODE) {
					uint16_t number = *(const uint16_t *)value;
					code[0] = number >> 8;
					code[1] = number;
					value = code;
				}
				nfc_write_desfire_hex(&nfc_file, line, sizeof(line), field->key,
				                      value, field->size, 1);
			}
		}
	}

	if (ctx->head.family == M1NFC_FAM_ST25TB) {
		const nfc_st25tb_features_t *features = nfc_st25tb_features(ctx->st25tb.type);
		if (features) {
			snprintf(line, sizeof(line), "ST25TB Type: %s\r\n", features->type_name);
			nfc_write_line(&nfc_file, line);
		}
		if (ctx->st25tb.system_otp_valid)
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "System OTP Block",
			                      ctx->st25tb.system_otp, sizeof(ctx->st25tb.system_otp), 1);
	}

	if (ctx->head.tech == NFC_TX_F && ctx->felica.pmm_valid) {
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "PMM", ctx->felica.pmm, 8, 1);
		uint8_t system_count = ctx->felica.system_count;
		if (system_count > NFC_FELICA_SYSTEM_MAX) system_count = NFC_FELICA_SYSTEM_MAX;
		nfc_write_word_group(&nfc_file, line, sizeof(line), "System codes",
		                     ctx->felica.system_codes, system_count);
		nfc_write_word_group(&nfc_file, line, sizeof(line), "Service codes",
		                     ctx->felica.service_codes, ctx->felica.service_count);
		uint16_t areas[NFC_FELICA_AREA_MAX * 2U];
		uint8_t area_count = ctx->felica.area_count;
		if (area_count > NFC_FELICA_AREA_MAX) area_count = NFC_FELICA_AREA_MAX;
		for (uint8_t i = 0; i < area_count; i++) {
			areas[i * 2U] = ctx->felica.areas[i].code;
			areas[i * 2U + 1U] = ctx->felica.areas[i].end;
		}
		nfc_write_word_group(&nfc_file, line, sizeof(line), "Area codes", areas,
		                     area_count * 2U);
	}

	if ((ctx->head.family == M1NFC_FAM_NTAG4XX || plus_info.type == NFC_MFC_PLUS_TYPE_EV1 ||
	     plus_info.type == NFC_MFC_PLUS_TYPE_EV2) && ctx->desfire.version_valid)
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "PICC Version",
		                      ctx->desfire.version,
			                      ctx->head.family == M1NFC_FAM_NTAG4XX ?
			                          sizeof(ctx->desfire.version) : NFC_DESFIRE_VERSION_SIZE, 1);

	if (ctx->head.family == M1NFC_FAM_T4T && ctx->t2t.valid) {
		snprintf(line, sizeof(line), "NDEF Data Size: %u\r\n", ctx->t2t.ndef_len);
		nfc_write_line(&nfc_file, line);
		for (uint16_t offset = 0; offset < ctx->t2t.ndef_len; offset += 16U) {
			uint16_t chunk = ctx->t2t.ndef_len - offset;
			if (chunk > 16U) chunk = 16U;
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "NDEF Data",
			                      &ctx->t2t.ndef[offset], chunk, 1);
		}
	}

	if (ctx->head.family == M1NFC_FAM_DESFIRE) {
		char key_name[40];
		if (ctx->desfire.version_valid)
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "DESFire version",
			                      ctx->desfire.version, NFC_DESFIRE_VERSION_SIZE, 1);
		uint8_t app_count = ctx->desfire.app_count;
		if (app_count > NFC_DESFIRE_APP_LIMIT) app_count = NFC_DESFIRE_APP_LIMIT;
		nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "DESFire applications",
		                      (const uint8_t *)ctx->desfire.app_ids,
		                      app_count * NFC_DESFIRE_APP_ID_SIZE, NFC_DESFIRE_APP_ID_SIZE);
		if (ctx->desfire.free_valid) {
			snprintf(line, sizeof(line), "DESFire free bytes: %lu\r\n",
			         (unsigned long)ctx->desfire.free_bytes);
			nfc_write_line(&nfc_file, line);
		}
		if (ctx->desfire.key_valid) {
			uint8_t settings[] = {ctx->desfire.key_flags,
				(uint8_t)((ctx->desfire.key_type << 4) | (ctx->desfire.max_keys & 0x0FU))};
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), "DESFire key settings",
			                      settings, sizeof(settings), 1);
		}
		for (uint8_t key = 0; key < ctx->desfire.key_version_count &&
		     key < NFC_DESFIRE_KEY_MAX; key++) {
			snprintf(key_name, sizeof(key_name), "DESFire key %02X version", key);
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), key_name,
			                      &ctx->desfire.key_versions[key], 1, 1);
		}
		for (uint8_t app = 0; app < app_count; app++) {
			if (ctx->desfire.app_key_valid & (1U << app)) {
				uint8_t settings[] = {ctx->desfire.app_key_flags[app],
					(uint8_t)((ctx->desfire.app_key_types[app] << 4) |
					          (ctx->desfire.app_max_keys[app] & 0x0FU))};
				snprintf(key_name, sizeof(key_name), "App %02X key settings", app);
				nfc_write_desfire_hex(&nfc_file, line, sizeof(line), key_name,
				                      settings, sizeof(settings), 1);
			}
			for (uint8_t key = 0; key < ctx->desfire.app_key_version_counts[app] &&
			     key < NFC_DESFIRE_KEY_MAX; key++) {
				snprintf(key_name, sizeof(key_name), "App %02X key %02X version", app, key);
				nfc_write_desfire_hex(&nfc_file, line, sizeof(line), key_name,
				                      &ctx->desfire.app_key_versions[app][key], 1, 1);
			}
			uint8_t file_count = ctx->desfire.file_counts[app];
			if (file_count > NFC_DESFIRE_FILE_MAX) file_count = NFC_DESFIRE_FILE_MAX;
			snprintf(key_name, sizeof(key_name), "App %02X files", app);
			nfc_write_desfire_hex(&nfc_file, line, sizeof(line), key_name,
			                      ctx->desfire.file_ids[app], file_count, 1);
			for (uint8_t file = 0; file < file_count; file++) {
				uint8_t settings_len = ctx->desfire.file_settings_len[app][file];
				if (settings_len == 0 || settings_len > NFC_DESFIRE_FILE_SETTINGS_MAX) continue;
				snprintf(key_name, sizeof(key_name), "App %02X file %02X settings",
				         app, ctx->desfire.file_ids[app][file]);
				nfc_write_desfire_hex(&nfc_file, line, sizeof(line), key_name,
				                      ctx->desfire.file_settings[app][file], settings_len, 1);
				uint16_t data_len = ctx->desfire.file_data_lengths[app][file];
				uint16_t data_offset = ctx->desfire.file_data_offsets[app][file];
				if (data_len > 0 && data_len <= NFC_DESFIRE_FILE_DATA_MAX &&
				    (uint32_t)data_offset + data_len <= NFC_DUMP_BUF_SIZE) {
					snprintf(key_name, sizeof(key_name), "App %02X file %02X data",
					         app, ctx->desfire.file_ids[app][file]);
					snprintf(line, sizeof(line), "%s size: %u\r\n", key_name, data_len);
					nfc_write_line(&nfc_file, line);
					for (uint16_t offset = 0; offset < data_len; offset += NFC_DESFIRE_READ_CHUNK) {
						uint16_t chunk = data_len - offset;
						if (chunk > NFC_DESFIRE_READ_CHUNK) chunk = NFC_DESFIRE_READ_CHUNK;
						nfc_write_desfire_hex(&nfc_file, line, sizeof(line), key_name,
						                      &g_nfc_dump_buf[data_offset + offset], chunk, 1);
					}
				}
			}
		}
	}

	// Save Ultralight (NTAG) page dumps if available
	if ((ctx->head.tech == NFC_TX_A) && (ctx->head.family == M1NFC_FAM_ULTRALIGHT) &&
		ctx->dump.has_dump && ctx->dump.data != NULL &&
		ctx->dump.unit_size == 4 && ctx->dump.unit_count > 0)
	{
		uint32_t page_cnt  = ctx->dump.unit_count;
		uint32_t page_base = ctx->dump.origin;
		const uint8_t *dump = ctx->dump.data;
		const uint8_t *valid = ctx->dump.valid_bits;

		snprintf(line, sizeof(line), "Pages: %lu\r\n", (unsigned long)page_cnt);
		nfc_write_line(&nfc_file, line);

		for (uint32_t i = 0; i < page_cnt; i++)
		{
			uint8_t is_valid = 1;
			if (valid != NULL)
			{
				uint32_t byte_idx = (i >> 3);        // i / 8
				uint8_t  mask     = (1u << (i & 0x07)); // i % 8
				if ((valid[byte_idx] & mask) == 0)
				{
					is_valid = 0;
				}
			}

			if (!is_valid)
			{
				continue;
			}

			const uint8_t *page = &dump[i * ctx->dump.unit_size];
			uint32_t page_no = page_base + i;

			snprintf(line, sizeof(line),
					"Page %03lu: %02X %02X %02X %02X\r\n",
					(unsigned long)page_no,
					page[0], page[1], page[2], page[3]);
			nfc_write_line(&nfc_file, line);
		}
	}

	// Save MIFARE Classic block dumps if available
	if ((ctx->head.tech == NFC_TX_A) && (ctx->head.family == M1NFC_FAM_CLASSIC) &&
		ctx->dump.has_dump && ctx->dump.data != NULL &&
		ctx->dump.unit_size == 16 && ctx->dump.unit_count > 0)
	{
		uint32_t block_cnt = ctx->dump.unit_count;

		const char *mfc_type = mfc_type_name(mfc_layout_from_sak(ctx->head.a.sak).total_sectors);
		snprintf(line, sizeof(line), "Mifare Classic type: %s\r\n", mfc_type);
		nfc_write_line(&nfc_file, line);
		strcpy(line, "Data format version: 2\r\n");
		nfc_write_line(&nfc_file, line);

		for (uint32_t i = 0; i < block_cnt; i++)
		{
			if (nfc_dump_format_block(&ctx->dump, i, line, sizeof(line)))
				nfc_write_line(&nfc_file, line);
		}
	}

	bool block_dump = ctx->dump.has_dump && ctx->dump.data &&
		((ctx->head.tech == NFC_TX_V &&
		  (ctx->head.family == M1NFC_FAM_15693 || ctx->head.family == M1NFC_FAM_ICLASS)) ||
		 (ctx->head.tech == NFC_TX_B && ctx->head.family == M1NFC_FAM_ST25TB) ||
		 (ctx->head.tech == NFC_TX_F && ctx->head.family == M1NFC_FAM_FELICA));
	if (block_dump && ctx->dump.unit_size > 0 && ctx->dump.unit_size <= 32)
	{
		for (uint32_t i = 0; i < ctx->dump.unit_count; i++) {
			if (nfc_dump_format_block(&ctx->dump, i, line, sizeof(line)))
				nfc_write_line(&nfc_file, line);
		}
	}

	m1_fb_close_file(&nfc_file);
	(void)nfc_mfc_key_cache_save(ctx);
	return true;
}

bool nfc_profile_save(const char *fp, PCNFC_RUN_CTX ctx)
{
	return nfc_profile_save_mode(fp, ctx, FA_CREATE_ALWAYS);
}

bool nfc_profile_save_new(const char *fp, PCNFC_RUN_CTX ctx)
{
	return nfc_profile_save_mode(fp, ctx, FA_CREATE_NEW);
}

/*============================================================================*/
/**
 * @brief Get filename from user and create full file path
 *
 * Prompts user for filename using virtual keyboard, validates
 * SD card space, creates directory if needed, and checks for
 * duplicate filenames.
 * 
 * @param filepath Output buffer for full file path (can be NULL)
 * @return 0 on success
 * @return 1 Limited space available on SD card
 * @return 2 Error creating directory on SD card
 * @return 3 User escaped (cancelled)
 */
/*============================================================================*/
uint8_t nfc_save_file_keyboard(char *filepath)
{
	uint8_t fname[50], dname[50];
	uint8_t ret, error;

	do {
		error = 0;
		m1_sdcard_get_info();
		if ( m1_sdcard_get_free_capacity() < 4 ) // 4096 bytes
		{
			error = 1;
			break;
		}

		if(fs_directory_ensure(DRIVE0_NFC) != FR_OK)
		{
			error = 2;
			break;
		}

		while(1)
		{
			sprintf((char*)dname, NFC_FILE_PREFIX"%05u", (unsigned)(m1_rng_get() % 0xFFFFF));
			ret = m1_vkb_get_filename((char*)res_string(IDS_ENTER_FILENAME), (char*)dname, (char*)fname);
			if (!ret )
			{
				error = 3; // user escapes
				break;
			}
			strcpy((char*)dname, CONCAT_FILEPATH_FILENAME(DRIVE0_NFC, "/"));
			strcat((char*)dname, (char*)fname);
			strcat((char*)dname, NFC_FILE_EXTENSION);

			if(fs_file_exists((char*)dname) == 1)
			{
				m1_message_box(&m1_u8g2, res_string(IDS_DUPLICATE_FILE),NULL," ", res_string(IDS_BACK));
			}
			else
				break;
		}

		if ( error==3 ) // user escaped?
			break;

	} while (0);

	if(error == 0)
	{
		if(filepath)
			strcpy(filepath, (char*)dname);
	}

	return error;
}

