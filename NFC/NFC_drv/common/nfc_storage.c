/* See COPYING.txt for license details. */


#include <string.h>
#include <stddef.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include "nfc_storage.h"
#include "nfc_file_parse.h"
#include "nfc_classify.h"
#include "nfc_ntag.h"
#include "m1_sdcard.h"
#include "nfc_fileio.h"
#include "nfc_ctx.h"
#include "m1_nfc.h"     /* M1NFC_FAM_*, M1NFC_TECH_* */
#include "privateprofilestring.h"  /* INI style parsing for header */
#include "logger.h"     /* platformLog */
#include "m1_amiibo.h"  /* amiibo master-key re-signing */

/* Storage returns errors to callers without logging card paths or identifiers. */
#undef platformLog
#define platformLog(...) ((void)0)

#define NFC_STORAGE_MIN_DUMP_UNITS  1

/* nfc_family_info_t is now defined in nfc_file_parse.h */


/*============================================================================*/
/**
 * @brief Mark unit as valid in valid_bits bitmap
 * @param valid_bits Pointer to valid bits bitmap
 * @param valid_bytes Size of valid_bits buffer in bytes
 * @param idx Unit index to mark as valid
 */
/*============================================================================*/
static void mark_unit_valid(uint8_t* valid_bits, uint32_t valid_bytes, uint32_t idx)
{
    if (!valid_bits) return;
    uint32_t byte_idx = idx >> 3;
    uint8_t  bit_mask = (uint8_t)(1u << (idx & 7));
    if (byte_idx >= valid_bytes) return;
    valid_bits[byte_idx] |= bit_mask;
}


/*============================================================================*/
/**
 * @brief Parse device type string and fill family info structure
 * @param s Device type string (e.g., "Classic", "Ultralight/NTAG")
 * @param out Pointer to output structure to fill
 * @return 0 on success, -1 on failure
 */
/*============================================================================*/
static int parse_device_type(const char* s, nfc_family_info_t* out)
{
    /* Delegate to extracted pure-logic parser (nfc_file_parse.c).
     * Platform-specific #ifdef gating for T4T/Felica/15693/iClass is preserved
     * here as overrides when those families are defined. */
    int rc = nfc_parse_device_type(s, out);

#ifdef M1NFC_FAM_T4T
    if (rc != 0 && s && strncmp(s, "ISO14443-4A", 11) == 0) {
        out->tech      = M1NFC_TECH_A;
        out->family    = M1NFC_FAM_T4T;
        out->unit_size = 4;
        return 0;
    }
#endif

#ifdef M1NFC_FAM_FELICA
    if (rc == 0 && s && strncmp(s, "Felica", 6) == 0) {
        /* Override family to M1NFC_FAM_FELICA if defined */
        out->family = M1NFC_FAM_FELICA;
    }
#endif

    return rc;
}

static bool nfc_desfire_load_key_metadata(nfc_desfire_info_t *info,
                                           const char *file_path, uint8_t app)
{
    if (!info || (app != 0xFFU && app >= NFC_DESFIRE_APP_LIMIT)) return false;
    bool picc = app == 0xFFU;
    uint8_t *flags = picc ? &info->key_flags : &info->app_key_flags[app];
    uint8_t *max_keys = picc ? &info->max_keys : &info->app_max_keys[app];
    uint8_t *key_type = picc ? &info->key_type : &info->app_key_types[app];
    uint8_t *versions = picc ? info->key_versions : info->app_key_versions[app];
    uint8_t *version_count = picc ? &info->key_version_count :
                             &info->app_key_version_counts[app];
    *version_count = 0;

    char key_name[40];
    if (picc) snprintf(key_name, sizeof(key_name), "DESFire key settings");
    else snprintf(key_name, sizeof(key_name), "App %02X key settings", app);
    uint8_t settings[2];
    ParsedValue data = {
        .type = VALUE_TYPE_HEX_ARRAY,
        .buf = settings,
        .max_len = sizeof(settings),
    };
    if (!GetPrivateProfileHex(&data, key_name, file_path) ||
        !nfc_desfire_key_settings_parse(settings, data.v.hex.out_len,
                                        flags, max_keys, key_type))
        return false;
    if (picc) info->key_valid = true;
    else info->app_key_valid |= (uint8_t)(1U << app);

    for (uint8_t key = 0; key < *max_keys && key < NFC_DESFIRE_KEY_MAX; key++) {
        if (picc) snprintf(key_name, sizeof(key_name), "DESFire key %02X version", key);
        else snprintf(key_name, sizeof(key_name), "App %02X key %02X version", app, key);
        uint8_t version;
        data.buf = &version;
        data.max_len = 1;
        if (!GetPrivateProfileHex(&data, key_name, file_path) ||
            !nfc_desfire_key_version_parse(&version, data.v.hex.out_len, &versions[key]))
            break;
        (*version_count)++;
    }
    return true;
}

static void nfc_nfcv_load_security(nfc_run_ctx_t *c, const char *file_path)
{
    c->nfcv_security_count = 0;
    ParsedValue data = {.type = VALUE_TYPE_UINT32};
    if (!GetPrivateProfileUint(&data, "Block Count", file_path) ||
        data.v.u32 == 0 || data.v.u32 > sizeof(c->nfcv_security))
        return;
    uint16_t expected = (uint16_t)data.v.u32;
    if (nfcfio_open_read(&c->parser.io, file_path) != 1) return;
    uint16_t loaded = 0;
    bool valid = true;
    while (nfcfio_getline(&c->parser.io, c->parser.line, sizeof(c->parser.line)) >= 0) {
        if (strncmp(c->parser.line, "Security Status:", 16) != 0) continue;
        uint16_t remaining = expected - loaded;
        uint16_t chunk = remaining > 16U ? 16U : remaining;
        size_t parsed = 0;
        if (chunk == 0 || nfc_parse_hex_bytes(c->parser.line + 16,
                &c->nfcv_security[loaded], chunk, &parsed) != 0 || parsed != chunk) {
            valid = false;
            break;
        }
        loaded += chunk;
    }
    nfcfio_close(&c->parser.io);
    if (valid && loaded == expected) c->nfcv_security_count = expected;
}

static bool nfc_t4t_load_ndef(nfc_run_ctx_t *c, const char *file_path)
{
    ParsedValue data = {.type = VALUE_TYPE_UINT32};
    if (!GetPrivateProfileUint(&data, "NDEF Data Size", file_path)) return false;
    if (data.v.u32 > NFC_T2T_NDEF_MAX_LEN) return false;
    uint16_t expected = (uint16_t)data.v.u32;
    if (expected == 0) {
        nfc_ctx_set_t2t_ndef(g_nfc_dump_buf, 0);
        return true;
    }
    if (nfcfio_open_read(&c->parser.io, file_path) != 1) return false;

    uint16_t offset = 0;
    bool valid = true;
    while (nfcfio_getline(&c->parser.io, c->parser.line, sizeof(c->parser.line)) >= 0) {
        if (strncmp(c->parser.line, "NDEF Data:", 10) != 0) continue;
        uint16_t remaining = expected - offset;
        uint16_t chunk = remaining > 16U ? 16U : remaining;
        size_t parsed = 0;
        if (chunk == 0 || nfc_parse_hex_bytes(c->parser.line + 10,
                &g_nfc_dump_buf[offset], chunk, &parsed) != 0 || parsed != chunk) {
            valid = false;
            break;
        }
        offset += chunk;
    }
    nfcfio_close(&c->parser.io);
    valid = valid && offset == expected;
    if (valid) nfc_ctx_set_t2t_ndef(g_nfc_dump_buf, expected);
    return valid;
}

static uint16_t nfc_desfire_load_file_data(nfc_run_ctx_t *c, const char *file_path,
        const char *key, const nfc_desfire_file_settings_info_t *settings,
        uint16_t offset, uint16_t capacity)
{
    if (!c || !settings || offset >= NFC_DUMP_BUF_SIZE) return 0;
    if (capacity > NFC_DESFIRE_FILE_DATA_MAX) capacity = NFC_DESFIRE_FILE_DATA_MAX;
    if (capacity > NFC_DUMP_BUF_SIZE - offset) capacity = NFC_DUMP_BUF_SIZE - offset;

    char size_key[48];
    snprintf(size_key, sizeof(size_key), "%s size", key);
    ParsedValue data = {.type = VALUE_TYPE_UINT32};
    if (!GetPrivateProfileUint(&data, size_key, file_path)) {
        data.type = VALUE_TYPE_HEX_ARRAY;
        data.buf = &g_nfc_dump_buf[offset];
        data.max_len = capacity;
        return GetPrivateProfileHex(&data, key, file_path) &&
               nfc_desfire_file_data_size_valid(settings, data.v.hex.out_len, capacity) ?
               data.v.hex.out_len : 0;
    }
    if (!nfc_desfire_file_data_size_valid(settings, data.v.u32, capacity)) return 0;
    uint16_t expected = (uint16_t)data.v.u32;
    if (nfcfio_open_read(&c->parser.io, file_path) != 1) return 0;

    uint16_t loaded = 0;
    bool valid = true;
    size_t key_len = strlen(key);
    while (nfcfio_getline(&c->parser.io, c->parser.line, sizeof(c->parser.line)) >= 0) {
        if (strncmp(c->parser.line, key, key_len) != 0 || c->parser.line[key_len] != ':')
            continue;
        uint16_t remaining = expected - loaded;
        uint16_t chunk = remaining > NFC_DESFIRE_READ_CHUNK ? NFC_DESFIRE_READ_CHUNK : remaining;
        size_t parsed = 0;
        if (chunk == 0 || nfc_parse_hex_bytes(c->parser.line + key_len + 1U,
                &g_nfc_dump_buf[offset + loaded], chunk, &parsed) != 0 || parsed != chunk) {
            valid = false;
            break;
        }
        loaded += chunk;
    }
    nfcfio_close(&c->parser.io);
    return valid && loaded == expected ? expected : 0;
}

typedef enum {
    NFC_EMV_LOAD_TEXT,
    NFC_EMV_LOAD_HEX,
    NFC_EMV_LOAD_CODE,
    NFC_EMV_LOAD_UINT,
} nfc_emv_load_kind_t;

typedef struct {
    const char *key;
    uint32_t field;
    uint16_t offset;
    uint8_t size;
    nfc_emv_load_kind_t kind;
} nfc_emv_load_field_t;

#define NFC_EMV_LOAD_TEXT_FIELD(key, member, size, field) \
    {key, field, offsetof(nfc_emv_application_t, member), size, NFC_EMV_LOAD_TEXT}
#define NFC_EMV_LOAD_HEX_FIELD(key, member, size, field) \
    {key, field, offsetof(nfc_emv_application_t, member), size, NFC_EMV_LOAD_HEX}

static const nfc_emv_load_field_t nfc_emv_load_fields[] = {
    NFC_EMV_LOAD_TEXT_FIELD("Cardholder name", cardholder_name,
                            NFC_EMV_CARDHOLDER_MAX, NFC_EMV_FIELD_CARDHOLDER),
    NFC_EMV_LOAD_TEXT_FIELD("Application name", application_name,
                            NFC_EMV_TEXT_MAX, NFC_EMV_FIELD_NAME),
    NFC_EMV_LOAD_TEXT_FIELD("Application label", application_label,
                            NFC_EMV_TEXT_MAX, NFC_EMV_FIELD_LABEL),
    NFC_EMV_LOAD_HEX_FIELD("Application interchange profile", application_interchange_profile,
                           2, NFC_EMV_FIELD_AIP),
    {"Country code", NFC_EMV_FIELD_COUNTRY, offsetof(nfc_emv_application_t, country_code),
     2, NFC_EMV_LOAD_CODE},
    {"Currency code", NFC_EMV_FIELD_CURRENCY, offsetof(nfc_emv_application_t, currency_code),
     2, NFC_EMV_LOAD_CODE},
    NFC_EMV_LOAD_HEX_FIELD("Expiration year", expiration_year, 1, NFC_EMV_FIELD_EXPIRATION),
    NFC_EMV_LOAD_HEX_FIELD("Expiration month", expiration_month, 1, NFC_EMV_FIELD_EXPIRATION),
    NFC_EMV_LOAD_HEX_FIELD("Expiration day", expiration_day, 1, NFC_EMV_FIELD_EXPIRATION),
    NFC_EMV_LOAD_HEX_FIELD("Effective year", effective_year, 1, NFC_EMV_FIELD_EFFECTIVE),
    NFC_EMV_LOAD_HEX_FIELD("Effective month", effective_month, 1, NFC_EMV_FIELD_EFFECTIVE),
    NFC_EMV_LOAD_HEX_FIELD("Effective day", effective_day, 1, NFC_EMV_FIELD_EFFECTIVE),
    {"PIN try counter", NFC_EMV_FIELD_PIN_COUNTER,
     offsetof(nfc_emv_application_t, pin_try_counter), 1, NFC_EMV_LOAD_UINT},
};

static bool nfc_emv_read_variable(nfc_emv_application_t *app, const char *length_key,
                                  const char *data_key, uint8_t *dest, uint8_t *length,
                                  uint8_t capacity, uint32_t field, const char *file_path)
{
    ParsedValue data = {.type = VALUE_TYPE_UINT32};
    if (!GetPrivateProfileUint(&data, length_key, file_path)) return true;
    if (data.v.u32 > capacity) return false;
    *length = (uint8_t)data.v.u32;
    if (*length == 0) return true;
    data.type = VALUE_TYPE_HEX_ARRAY;
    data.buf = dest;
    data.max_len = *length;
    if (!GetPrivateProfileHex(&data, data_key, file_path) || data.v.hex.out_len != *length)
        return false;
    app->present |= field;
    return true;
}

static bool nfc_emv_load(nfc_run_ctx_t *c, const char *file_path)
{
    nfc_emv_application_t *app = &c->emv;
    app->pin_try_counter = 0xFFU;
    if (!nfc_emv_read_variable(app, "PAN length", "PAN", app->pan, &app->pan_len,
                               NFC_EMV_PAN_MAX, NFC_EMV_FIELD_PAN, file_path) ||
        !nfc_emv_read_variable(app, "AID length", "AID", app->aid, &app->aid_len,
                               NFC_EMV_AID_MAX, NFC_EMV_FIELD_AID, file_path))
        return false;

    for (uint8_t i = 0; i < sizeof(nfc_emv_load_fields) / sizeof(nfc_emv_load_fields[0]); i++) {
        const nfc_emv_load_field_t *field = &nfc_emv_load_fields[i];
        void *dest = (uint8_t *)app + field->offset;
        ParsedValue data;
        if (field->kind == NFC_EMV_LOAD_TEXT) {
            data.type = VALUE_TYPE_STRING;
            data.buf = dest;
            data.max_len = field->size + 1U;
            if (!GetPrivateProfileString(&data, field->key, file_path)) continue;
        } else if (field->kind == NFC_EMV_LOAD_UINT) {
            data.type = VALUE_TYPE_UINT32;
            if (!GetPrivateProfileUint(&data, field->key, file_path)) continue;
            if (data.v.u32 > 0xFFU) return false;
            *(uint8_t *)dest = (uint8_t)data.v.u32;
        } else {
            uint8_t code[2];
            data.type = VALUE_TYPE_HEX_ARRAY;
            data.buf = field->kind == NFC_EMV_LOAD_CODE ? code : dest;
            data.max_len = field->size;
            if (!GetPrivateProfileHex(&data, field->key, file_path)) continue;
            if (data.v.hex.out_len != field->size) return false;
            if (field->kind == NFC_EMV_LOAD_CODE)
                *(uint16_t *)dest = (uint16_t)((uint16_t)code[0] << 8) | code[1];
        }
        app->present |= field->field;
    }
    return true;
}

/*============================================================================*/
/**
 * @brief Parse header section using INI style parsing (hybrid approach)
 * 
 * Uses privateprofilestring.c for header fields (Filetype, Version, Device type, UID, ATQA, SAK, ATS)
 * This provides consistency with RFID parsing and better maintainability.
 * 
 * @param c Pointer to NFC context
 * @param faminfo Pointer to output family info structure
 * @param file_path Full path to the NFC file
 * @return NFC_STORAGE_OK on success, error code on failure
 */
/*============================================================================*/
static nfc_storage_result_t nfc_storage_parse_header_ini(
        nfc_run_ctx_t* c,
        nfc_family_info_t* faminfo,
        const char* file_path)
{
    char buf[200];
    ParsedValue data;
    bool saw_filetype = false;
    bool saw_devtype  = false;
    bool plus_device  = false;

    memset(faminfo, 0, sizeof(*faminfo));

    /* 1) Validate Filetype: accept both M1 and Flipper formats */
    data.buf = buf;
    data.max_len = sizeof(buf);
    data.type = VALUE_TYPE_STRING;
    if (!GetPrivateProfileString(&data, "Filetype", file_path)) {
        platformLog("Filetype not found\r\n");
        return NFC_STORAGE_ERR_FORMAT;
    }
    if (strcmp(data.buf, "M1 NFC device") != 0 &&
        strcmp(data.buf, "Flipper NFC device") != 0) {
        platformLog("Unsupported Filetype: %s\r\n", (char*)data.buf);
        return NFC_STORAGE_ERR_FORMAT;
    }
    /* Validate Version — accept any numeric version (2, 3, 4, ...) */
    data.buf = buf;
    data.max_len = sizeof(buf);
    data.type = VALUE_TYPE_STRING;
    if (!GetPrivateProfileString(&data, "Version", file_path)) {
        platformLog("Version not found\r\n");
        return NFC_STORAGE_ERR_FORMAT;
    }
    saw_filetype = true;

    /* 2) Parse Device type */
    data.buf = buf;
    data.max_len = sizeof(buf);
    data.type = VALUE_TYPE_STRING;
    if (!GetPrivateProfileString(&data, "Device type", file_path)) {
        platformLog("Device type not found\r\n");
        return NFC_STORAGE_ERR_FORMAT;
    }
    if (parse_device_type(data.buf, faminfo) != 0) {
        platformLog("Unsupported Device type: %s\r\n", (char*)data.buf);
        return NFC_STORAGE_ERR_UNSUP;
    }
    plus_device = faminfo->family == M1NFC_FAM_T4T &&
                  strncmp(data.buf, "Mifare Plus", 11) == 0;
    if (plus_device && GetPrivateProfileString(&data, "Security Level", file_path) &&
        (strcmp(data.buf, "SL1") == 0 || strcmp(data.buf, "SL2") == 0)) {
        faminfo->family = M1NFC_FAM_CLASSIC;
        faminfo->unit_size = 16;
    }
    c->head.tech   = faminfo->tech;
    c->head.family = faminfo->family;
    c->t2t.ultralight_c = strcmp(data.buf, "Mifare Ultralight C") == 0;
    saw_devtype    = true;

    if (faminfo->family == M1NFC_FAM_15693 &&
        (GetPrivateProfileString(&data, "Block Size", file_path) ||
         GetPrivateProfileString(&data, "Block size", file_path)) &&
        nfc_parse_block_size(data.buf, &faminfo->unit_size) != 0) {
        return NFC_STORAGE_ERR_FORMAT;
    }

    /* 3) Parse UID */
    // Use temporary buffer like RFID does, then copy to c->head.uid
    uint8_t tmp_uid[10];
    memset(tmp_uid, 0, sizeof(tmp_uid));
    data.buf = tmp_uid;
    data.max_len = sizeof(tmp_uid);
    data.type = VALUE_TYPE_HEX_ARRAY;
    
    // Debug: Check what we're trying to parse
    platformLog("[NFC Storage] Parsing UID from file: %s\r\n", file_path);
    
    if (!GetPrivateProfileHex(&data, "UID", file_path)) {
        platformLog("UID not found\r\n");
        return NFC_STORAGE_ERR_FORMAT;
    }
    
    // Debug: Check parsed result
    //platformLog("[NFC Storage] UID parse result: out_len=%d\r\n", data.v.hex.out_len);
    //platformLog("[NFC Storage] UID tmp buffer: %s\r\n", hex2Str(tmp_uid, data.v.hex.out_len));
    
    c->head.uid_len = (uint8_t)data.v.hex.out_len;
    if (c->head.uid_len == 0 || c->head.uid_len > 10) {
        platformLog("Invalid UID length: %d\r\n", c->head.uid_len);
        return NFC_STORAGE_ERR_FORMAT;
    }
    // Copy parsed UID to context (like RFID does)
    memcpy(c->head.uid, tmp_uid, c->head.uid_len);
    if (faminfo->family == M1NFC_FAM_15693 && c->head.uid_len == 8 &&
        c->head.uid[0] == 0xE0U)
        nfc_uid_reverse(c->head.uid, c->head.uid_len);

    /* 4) Parse ATQA (optional, Tech A only) */
    if (faminfo->tech == M1NFC_TECH_A) {
        data.buf = c->head.a.atqa;
        data.max_len = 2;
        data.type = VALUE_TYPE_HEX_ARRAY;
        if (GetPrivateProfileHex(&data, "ATQA", file_path) && data.v.hex.out_len == 2) {
            c->head.a.has_atqa = true;
        }
    }

    /* 5) Parse SAK (optional, Tech A only) */
    if (faminfo->tech == M1NFC_TECH_A) {
        uint8_t tmp_sak[1];
        data.buf = tmp_sak;
        data.max_len = 1;
        data.type = VALUE_TYPE_HEX_ARRAY;
        if (GetPrivateProfileHex(&data, "SAK", file_path) && data.v.hex.out_len == 1) {
            c->head.a.sak = tmp_sak[0];
            c->head.a.has_sak = true;
        }
    }

    /* 6) Parse ATS (optional, ISO14443-4A only) */
    if (faminfo->tech == M1NFC_TECH_A) {
        data.buf = c->head.a.ats;
        data.max_len = sizeof(c->head.a.ats);
        data.type = VALUE_TYPE_HEX_ARRAY;
        if (GetPrivateProfileHex(&data, "ATS", file_path) && data.v.hex.out_len > 0) {
            c->head.a.ats_len = (uint8_t)data.v.hex.out_len;
        }
    }

    if (faminfo->tech == M1NFC_TECH_B && faminfo->family != M1NFC_FAM_ST25TB) {
        char application_data[24];
        data.type = VALUE_TYPE_STRING;
        data.buf = application_data;
        data.max_len = sizeof(application_data);
        bool has_application = GetPrivateProfileString(&data, "Application data", file_path);
        data.buf = buf;
        data.max_len = sizeof(buf);
        bool has_protocol = GetPrivateProfileString(&data, "Protocol info", file_path);
        if (has_application || has_protocol) {
            if (!nfc_nfcb_parse_metadata(has_application ? application_data : NULL,
                                         has_protocol ? buf : NULL,
                                         c->head.b.application_data, c->head.b.protocol_info))
                return NFC_STORAGE_ERR_FORMAT;
            c->head.b.has_metadata = true;
        }
        c->head.b.is_iso_dep = faminfo->family == M1NFC_FAM_T4T;
        if (c->head.b.is_iso_dep && !c->head.b.has_metadata)
            return NFC_STORAGE_ERR_FORMAT;
    }

    if (faminfo->family == M1NFC_FAM_EMV && !nfc_emv_load(c, file_path))
        return NFC_STORAGE_ERR_FORMAT;

    /* 7) Parse "Mifare version" (Flipper v2/v3 format: GET_VERSION bytes) */
    if (faminfo->family == M1NFC_FAM_ULTRALIGHT) {
        uint8_t ver_buf[8];
        data.buf = ver_buf;
        data.max_len = sizeof(ver_buf);
        data.type = VALUE_TYPE_HEX_ARRAY;
        if (GetPrivateProfileHex(&data, "Mifare version", file_path) && data.v.hex.out_len == 8) {
            nfc_ctx_set_t2t_version(ver_buf, 8);
        }
        data.buf = c->t2t.signature;
        data.max_len = sizeof(c->t2t.signature);
        if (GetPrivateProfileHex(&data, "Signature", file_path) &&
            data.v.hex.out_len != sizeof(c->t2t.signature))
            return NFC_STORAGE_ERR_FORMAT;
        char key[16];
        for (uint8_t i = 0; i < 3U; i++) {
            snprintf(key, sizeof(key), "Counter %u", i);
            data.type = VALUE_TYPE_UINT32;
            if (GetPrivateProfileUint(&data, key, file_path))
                c->t2t.counters[i] = data.v.u32;
            snprintf(key, sizeof(key), "Tearing %u", i);
            data.type = VALUE_TYPE_HEX_ARRAY;
            data.buf = &c->t2t.tearing[i];
            data.max_len = 1;
            if (GetPrivateProfileHex(&data, key, file_path) && data.v.hex.out_len != 1)
                return NFC_STORAGE_ERR_FORMAT;
        }
        data.type = VALUE_TYPE_UINT32;
        if (GetPrivateProfileUint(&data, "Failed authentication attempts", file_path))
            c->t2t.auth_attempts = data.v.u32;
    }

    if (faminfo->tech == M1NFC_TECH_F) {
        data.buf = c->felica.pmm;
        data.max_len = sizeof(c->felica.pmm);
        data.type = VALUE_TYPE_HEX_ARRAY;
        c->felica.pmm_valid = GetPrivateProfileHex(&data, "PMM", file_path) &&
                              data.v.hex.out_len == sizeof(c->felica.pmm);

        uint8_t systems[NFC_FELICA_SYSTEM_MAX * 2U];
        data.buf = systems;
        data.max_len = sizeof(systems);
        data.type = VALUE_TYPE_HEX_ARRAY;
        bool have_systems = GetPrivateProfileHex(&data, "System codes", file_path);
        int system_bytes = (int)data.v.hex.out_len;
        if (have_systems && system_bytes >= 2 && system_bytes % 2 == 0) {
            c->felica.system_count = (uint8_t)(data.v.hex.out_len / 2U);
            for (uint8_t i = 0; i < c->felica.system_count; i++)
                c->felica.system_codes[i] = ((uint16_t)systems[i * 2U] << 8) |
                                            systems[i * 2U + 1U];
        }

        uint8_t values[NFC_FELICA_SERVICE_MAX * 2U];
        data.buf = values;
        data.max_len = sizeof(values);
        data.type = VALUE_TYPE_HEX_ARRAY;
        if (GetPrivateProfileHex(&data, "Service codes", file_path) &&
            data.v.hex.out_len >= 2 && data.v.hex.out_len % 2 == 0) {
            c->felica.service_count = (uint8_t)(data.v.hex.out_len / 2);
            for (uint8_t i = 0; i < c->felica.service_count; i++)
                c->felica.service_codes[i] = ((uint16_t)values[i * 2U] << 8) |
                                             values[i * 2U + 1U];
        }

        uint8_t area_values[NFC_FELICA_AREA_MAX * 4U];
        data.buf = area_values;
        data.max_len = sizeof(area_values);
        data.type = VALUE_TYPE_HEX_ARRAY;
        if (GetPrivateProfileHex(&data, "Area codes", file_path) &&
            data.v.hex.out_len >= 4 && data.v.hex.out_len % 4 == 0) {
            c->felica.area_count = (uint8_t)(data.v.hex.out_len / 4);
            for (uint8_t i = 0; i < c->felica.area_count; i++) {
                c->felica.areas[i].code = ((uint16_t)area_values[i * 4U] << 8) |
                                          area_values[i * 4U + 1U];
                c->felica.areas[i].end = ((uint16_t)area_values[i * 4U + 2U] << 8) |
                                         area_values[i * 4U + 3U];
            }
        }
    }

    if (faminfo->family == M1NFC_FAM_15693) {
        c->nfcv_system_flags = 0;
        data.type = VALUE_TYPE_HEX_ARRAY;
        data.max_len = 1;
        data.buf = &c->nfcv_dsfid;
        if (GetPrivateProfileHex(&data, "DSFID", file_path) && data.v.hex.out_len == 1)
            c->nfcv_system_flags |= 0x01U;
        data.buf = &c->nfcv_afi;
        if (GetPrivateProfileHex(&data, "AFI", file_path) && data.v.hex.out_len == 1)
            c->nfcv_system_flags |= 0x02U;
        data.buf = &c->nfcv_ic_ref;
        if (GetPrivateProfileHex(&data, "IC Reference", file_path) && data.v.hex.out_len == 1)
            c->nfcv_system_flags |= 0x08U;
        c->slix_password_valid = nfc_slix_password_features(c->head.uid, c->head.uid_len);
        nfc_slix_passwords_init(c->slix_passwords);
        c->slix_privacy = false;
        c->slix_accept_all_passwords = false;
        c->slix_nxp_info_valid = false;
        c->slix_signature_valid = false;
        memset(&c->slix_nxp_info, 0, sizeof(c->slix_nxp_info));
        if (nfc_slix2_present(c->head.uid, c->head.uid_len)) {
            data.buf = c->slix_signature;
            data.max_len = sizeof(c->slix_signature);
            data.type = VALUE_TYPE_HEX_ARRAY;
            c->slix_signature_valid = GetPrivateProfileHex(&data, "Signature", file_path) &&
                                      data.v.hex.out_len == sizeof(c->slix_signature);
            data.buf = &c->slix_nxp_info.pointer;
            data.max_len = 1;
            bool have_pointer = GetPrivateProfileHex(&data, "Protection Pointer", file_path) &&
                                data.v.hex.out_len == 1;
            data.buf = &c->slix_nxp_info.condition;
            bool have_condition = GetPrivateProfileHex(&data, "Protection Condition", file_path) &&
                                  data.v.hex.out_len == 1;
            c->slix_nxp_info_valid = have_pointer && have_condition;
            data.buf = buf;
            data.max_len = sizeof(buf);
            data.type = VALUE_TYPE_STRING;
            bool locked;
            if (GetPrivateProfileString(&data, "Lock EAS", file_path) &&
                nfc_slix_bool_parse(data.buf, &locked)) {
                if (locked) c->slix_nxp_info.lock_bits |= NFC_SLIX_LOCK_EAS;
            }
            if (GetPrivateProfileString(&data, "Lock PPL", file_path) &&
                nfc_slix_bool_parse(data.buf, &locked)) {
                if (locked) c->slix_nxp_info.lock_bits |= NFC_SLIX_LOCK_PPL;
            }
        }
        static const char *const password_keys[NFC_SLIX_PASSWORD_COUNT] = {
            "Password Read", "Password Write", "Password Privacy", "Password Destroy", "Password EAS",
        };
        for (uint8_t type = 0; type < NFC_SLIX_PASSWORD_COUNT; type++) {
            uint8_t mask = 1U << type;
            if ((c->slix_password_valid & mask) == 0) continue;
            data.buf = c->slix_passwords[type];
            data.max_len = sizeof(c->slix_passwords[type]);
            data.type = VALUE_TYPE_HEX_ARRAY;
            if (GetPrivateProfileHex(&data, password_keys[type], file_path) &&
                data.v.hex.out_len != sizeof(c->slix_passwords[type]))
                c->slix_password_valid &= (uint8_t)~mask;
        }
        data.buf = buf;
        data.max_len = sizeof(buf);
        data.type = VALUE_TYPE_STRING;
        if (GetPrivateProfileString(&data, "Capabilities", file_path))
            c->slix_accept_all_passwords = strcmp(data.buf, "AcceptAllPasswords") == 0;
        if (GetPrivateProfileString(&data, "Privacy Mode", file_path))
            nfc_slix_bool_parse(data.buf, &c->slix_privacy);
    }

    if (faminfo->family == M1NFC_FAM_ST25TB) {
        c->st25tb.type = NFC_ST25TB_TYPE_UNKNOWN;
        c->st25tb.system_otp_valid = false;
        data.buf = buf;
        data.max_len = sizeof(buf);
        data.type = VALUE_TYPE_STRING;
        if (GetPrivateProfileString(&data, "ST25TB Type", file_path)) {
            for (uint8_t type = 0; type < NFC_ST25TB_TYPE_NUM; type++) {
                const nfc_st25tb_features_t *features = nfc_st25tb_features(type);
                if (strcmp(data.buf, features->type_name) == 0) {
                    c->st25tb.type = type;
                    nfc_uid_reverse(c->head.uid, c->head.uid_len);
                    break;
                }
            }
        }
        data.buf = c->st25tb.system_otp;
        data.max_len = sizeof(c->st25tb.system_otp);
        data.type = VALUE_TYPE_HEX_ARRAY;
        c->st25tb.system_otp_valid = GetPrivateProfileHex(&data, "System OTP Block", file_path) &&
                                     data.v.hex.out_len == sizeof(c->st25tb.system_otp);
    }

    if (faminfo->family == M1NFC_FAM_NTAG4XX) {
        c->desfire.version[NFC_DESFIRE_VERSION_SIZE] = 0;
        data.buf = c->desfire.version;
        data.max_len = sizeof(c->desfire.version);
        data.type = VALUE_TYPE_HEX_ARRAY;
        c->desfire.version_valid = GetPrivateProfileHex(&data, "PICC Version", file_path) &&
                                   ntag4xx_version_valid(c->desfire.version, data.v.hex.out_len);
    }

    if (faminfo->family == M1NFC_FAM_T4T) nfc_t4t_load_ndef(c, file_path);

    if (plus_device) {
        data.buf = c->desfire.version;
        data.max_len = sizeof(c->desfire.version);
        data.type = VALUE_TYPE_HEX_ARRAY;
        nfc_mfc_plus_info_t plus;
        c->desfire.version_valid = GetPrivateProfileHex(&data, "PICC Version", file_path) &&
            nfc_mfc_plus_ev_identify(c->desfire.version, data.v.hex.out_len,
                                     c->head.a.sak, &plus);
    }

    if (faminfo->family == M1NFC_FAM_DESFIRE) {
        data.buf = c->desfire.version;
        data.max_len = sizeof(c->desfire.version);
        data.type = VALUE_TYPE_HEX_ARRAY;
        c->desfire.version_valid = GetPrivateProfileHex(&data, "DESFire version", file_path) &&
                                   data.v.hex.out_len == NFC_DESFIRE_VERSION_SIZE;

        uint8_t applications[NFC_DESFIRE_APP_LIMIT * 3U];
        data.buf = applications;
        data.max_len = sizeof(applications);
        data.type = VALUE_TYPE_HEX_ARRAY;
        bool have_applications = GetPrivateProfileHex(&data, "DESFire applications", file_path);
        int application_bytes = (int)data.v.hex.out_len;
        if (have_applications && application_bytes >= 0 && application_bytes % 3 == 0) {
            c->desfire.app_count = (uint8_t)(data.v.hex.out_len / 3);
            for (uint8_t i = 0; i < c->desfire.app_count; i++)
                memcpy(c->desfire.app_ids[i], &applications[i * 3U], 3U);
        }

        data.buf = buf;
        data.max_len = sizeof(buf);
        data.type = VALUE_TYPE_STRING;
        if (GetPrivateProfileString(&data, "DESFire free bytes", file_path)) {
            char *end;
            unsigned long free_bytes = strtoul(data.buf, &end, 10);
            if (((char *)data.buf)[0] != '\0' && *end == '\0' && free_bytes <= UINT32_MAX) {
                c->desfire.free_bytes = (uint32_t)free_bytes;
                c->desfire.free_valid = true;
            }
        }
        nfc_desfire_load_key_metadata(&c->desfire, file_path, 0xFFU);

        for (uint8_t app = 0; app < c->desfire.app_count &&
             app < NFC_DESFIRE_APP_LIMIT; app++) {
            char key[40];
            nfc_desfire_load_key_metadata(&c->desfire, file_path, app);

            snprintf(key, sizeof(key), "App %02X files", app);
            uint8_t file_ids[NFC_DESFIRE_FILE_MAX];
            data.buf = file_ids;
            data.max_len = sizeof(file_ids);
            data.type = VALUE_TYPE_HEX_ARRAY;
            if (!GetPrivateProfileHex(&data, key, file_path)) continue;
            size_t file_count = 0;
            if (!nfc_desfire_file_ids_parse(file_ids, data.v.hex.out_len,
                                            c->desfire.file_ids[app], &file_count))
                continue;
            c->desfire.file_counts[app] = (uint8_t)file_count;

            for (uint8_t file = 0; file < c->desfire.file_counts[app]; file++) {
                snprintf(key, sizeof(key), "App %02X file %02X settings",
                         app, c->desfire.file_ids[app][file]);
                uint8_t settings_data[NFC_DESFIRE_FILE_SETTINGS_MAX];
                data.buf = settings_data;
                data.max_len = sizeof(settings_data);
                data.type = VALUE_TYPE_HEX_ARRAY;
                if (!GetPrivateProfileHex(&data, key, file_path)) continue;
                nfc_desfire_file_settings_info_t settings;
                if (nfc_desfire_file_settings_parse(settings_data, data.v.hex.out_len, &settings)) {
                    memcpy(c->desfire.file_settings[app][file], settings_data,
                           data.v.hex.out_len);
                    c->desfire.file_settings_len[app][file] = (uint8_t)data.v.hex.out_len;
                    if (c->desfire.data_bytes < NFC_DUMP_BUF_SIZE) {
                        snprintf(key, sizeof(key), "App %02X file %02X data",
                                 app, c->desfire.file_ids[app][file]);
                        uint16_t offset = c->desfire.data_bytes;
                        uint16_t data_len = nfc_desfire_load_file_data(c, file_path, key,
                            &settings, offset, NFC_DUMP_BUF_SIZE - offset);
                        if (data_len > 0) {
                            c->desfire.file_data_offsets[app][file] = offset;
                            c->desfire.file_data_lengths[app][file] = data_len;
                            c->desfire.data_bytes += data_len;
                        }
                    }
                }
            }
        }
    }

    if (!saw_filetype || !saw_devtype) {
        return NFC_STORAGE_ERR_FORMAT;
    }

    return NFC_STORAGE_OK;
}

/*============================================================================*/
/* nfcfio → nfc_line_reader_t adapter for nfc_parse_body()                    */
/*============================================================================*/
typedef struct {
    nfc_parser_t *ps;
} nfcfio_reader_ctx_t;

static int nfcfio_reader_getline(void *ctx, char *buf, size_t bufsz)
{
    nfcfio_reader_ctx_t *rc = (nfcfio_reader_ctx_t *)ctx;
    return nfcfio_getline(&rc->ps->io, buf, bufsz);
}

static const nfc_line_reader_t s_nfcfio_reader = { .getline = nfcfio_reader_getline };

/*============================================================================*/
/**
 * @brief Parse body section: "Page N:" for Type2, "Block N:" for Classic
 * @param c Pointer to NFC context
 * @param faminfo Pointer to family info structure
 * @param dump_buf Dump buffer to store parsed data
 * @param dump_buf_bytes Size of dump buffer
 * @param valid_bits Valid bits bitmap (optional)
 * @param valid_bits_bytes Size of valid_bits buffer
 * @return NFC_STORAGE_OK on success, error code on failure
 * @note Delegates to nfc_parse_body() from nfc_file_parse.c via nfcfio adapter
 */
/*============================================================================*/
static nfc_storage_result_t nfc_storage_parse_body(
        nfc_run_ctx_t*     c,
        const nfc_family_info_t* faminfo,
        uint8_t*           dump_buf,
        uint32_t           dump_buf_bytes,
        uint8_t*           valid_bits,
        uint32_t           valid_bits_bytes)
{
    if (!dump_buf || dump_buf_bytes == 0)
        return NFC_STORAGE_ERR_NO_BUFFER;

    if (faminfo->family == M1NFC_FAM_DESFIRE) {
        uint32_t length = c->desfire.data_bytes;
        nfc_ctx_set_dump(1, length, 0, dump_buf, NULL,
                         length > 0 ? length - 1U : 0U, length > 0);
        c->dump.valid_bits_bytes = 0;
        return NFC_STORAGE_OK;
    }

    uint16_t unit_size = faminfo->unit_size;
    if (unit_size == 0) unit_size = 4;
    uint32_t unit_count = dump_buf_bytes / unit_size;
    if (unit_count < NFC_STORAGE_MIN_DUMP_UNITS)
        return NFC_STORAGE_ERR_NO_BUFFER;

    nfcfio_reader_ctx_t rctx = { .ps = &c->parser };
    nfc_parse_body_meta_t meta;

    nfc_parse_result_t rc = nfc_parse_body_with_validity(&s_nfcfio_reader, &rctx,
                                            unit_size,
                                            dump_buf, dump_buf_bytes,
                                            valid_bits, valid_bits_bytes,
                                            g_nfc_byte_valid_bits,
                                            sizeof(g_nfc_byte_valid_bits),
                                            &meta);
    if (rc != NFC_PARSE_OK) {
        if (rc == NFC_PARSE_ERR_FORMAT) {
            platformLog("Body Parsing Fail\r\n");
            return NFC_STORAGE_ERR_FORMAT;
        }
        if (rc == NFC_PARSE_ERR_IO)
            return NFC_STORAGE_ERR_IO;
        return NFC_STORAGE_ERR_NO_BUFFER;
    }

    /* Parsing complete → set nfc_ctx.dump metadata */
    nfc_ctx_set_dump(meta.unit_size,
                     meta.units_seen ? meta.max_seen_unit + 1 : 0,
                     0,
                     dump_buf,
                     valid_bits,
                     meta.max_seen_unit,
                     meta.units_seen > 0);
    c->dump.valid_bits_bytes = valid_bits_bytes;
    nfc_ctx_set_byte_valid_bits(g_nfc_byte_valid_bits);

    return NFC_STORAGE_OK;
}


/*============================================================================*/
/**
 * @brief Load and parse .nfc text file to fill nfc_ctx
 * 
 * Parses .nfc file format:
 * - Header: Filetype, Version, Device type, UID, ATQA, SAK, ATS, etc.
 * - Body: "Page N:" / "Block N:" lines → stored in dump buffer
 * 
 * @param path Full path on SD card (e.g., "/NFC/card1.nfc")
 * @param dump_buf Workspace pointer to store dump data
 * @param dump_buf_bytes Total size of dump_buf (in bytes)
 * @param valid_bits Unit validity bitmap (optional, NULL allowed)
 * @param valid_bits_bytes Size of valid_bits buffer (bytes, 1 byte per 8 units)
 * @return NFC_STORAGE_OK on success, error code on failure
 */
/*============================================================================*/
nfc_storage_result_t nfc_storage_load_file(
        const char* path,
        uint8_t*    dump_buf,
        uint32_t    dump_buf_bytes,
        uint8_t*    valid_bits,
        uint32_t    valid_bits_bytes)

{
    if (!path || !dump_buf || dump_buf_bytes == 0)
        return NFC_STORAGE_ERR_NO_BUFFER;

    nfc_run_ctx_t* c = nfc_ctx_get();
    nfc_family_info_t faminfo;
    nfc_storage_result_t ret;

    /* Start file session: set source_kind, path */
    nfc_ctx_begin_file(path);

    /* Initialize header/dump */
    memset(&c->head, 0, sizeof(c->head));
    nfc_ctx_clear_dump();
    c->t2t.ultralight_c = false;
    c->parser.parse_error = 0;

    /* ---------- Phase 1: Parse header using INI style ---------- */
    ret = nfc_storage_parse_header_ini(c, &faminfo, path);

    if (ret != NFC_STORAGE_OK) {
        c->file.sys_error = 1;
        return ret;
    }

    /* ---------- Phase 2: Parse body (pages/blocks) ---------- */
    if (!nfcfio_open_read(&c->parser.io, path)) {
        c->file.sys_error = 1;
        return NFC_STORAGE_ERR_IO;
    }

    ret = nfc_storage_parse_body(c, &faminfo,
                                 dump_buf, dump_buf_bytes,
                                 valid_bits, valid_bits_bytes);

    nfcfio_close(&c->parser.io);

    if (ret == NFC_STORAGE_OK) {
        if (faminfo.family == M1NFC_FAM_15693)
            nfc_nfcv_load_security(c, path);
        /* Fix PACK for NTAG215 amiibo: page 134 bytes 0-1 must be 0x80 0x80 */
        if (c->head.family == M1NFC_FAM_ULTRALIGHT &&
            c->dump.unit_size == 4 && c->dump.max_seen_unit >= 134 &&
            dump_buf_bytes >= 135 * 4) {
            uint8_t *pack_page = &dump_buf[134 * 4];
            if (pack_page[0] == 0x00 && pack_page[1] == 0x00) {
                pack_page[0] = 0x80;
                pack_page[1] = 0x80;
                platformLog("[NFC] Fixed PACK at page 134: 80 80\r\n");
            }
        }
        nfc_ctx_refresh_ui();
        c->file.sys_error = 0;
    } else {
        c->file.sys_error = 1;
    }

    return ret;
}


/*============================================================================*/
/**
 * @brief Load raw binary NTAG dump (.bin) into nfc_ctx
 *
 * Reads a raw binary file (e.g., 540-byte Amiibo / NTAG215 dump) from SD card,
 * extracts the 7-byte UID from the NTAG page layout, sets up the NFC context
 * for NTAG215 emulation (ATQA, SAK, GET_VERSION), and populates the dump buffer.
 *
 * NTAG215 memory layout (135 pages × 4 bytes = 540 bytes):
 *   Page 0:   UID[0], UID[1], UID[2], BCC0
 *   Page 1:   UID[3], UID[4], UID[5], UID[6]
 *   Page 2:   BCC1, Internal, Lock0, Lock1
 *   Page 3:   Capability Container (4 bytes)
 *   Page 4-129: User data (504 bytes)
 *   Page 130:  Dynamic lock bytes
 *   Page 131-132: Configuration
 *   Page 133:  PWD (4 bytes)
 *   Page 134:  PACK (2 bytes) + RFUI (2 bytes)
 *
 * @param path             Full path on SD card (e.g., "0:/NFC/amiibo.bin")
 * @param dump_buf         Workspace buffer for page data
 * @param dump_buf_bytes   Size of dump_buf in bytes
 * @param valid_bits       Validity bitmap (optional)
 * @param valid_bits_bytes Size of valid_bits buffer
 * @return NFC_STORAGE_OK on success, error code on failure
 */
/*============================================================================*/
nfc_storage_result_t nfc_storage_load_bin(
        const char* path,
        uint8_t*    dump_buf,
        uint32_t    dump_buf_bytes,
        uint8_t*    valid_bits,
        uint32_t    valid_bits_bytes)
{
    FIL fil;
    FRESULT fres;
    UINT bytes_read;

    if (!path || !dump_buf || dump_buf_bytes == 0)
        return NFC_STORAGE_ERR_NO_BUFFER;

    nfc_run_ctx_t* c = nfc_ctx_get();

    /* Start file session */
    nfc_ctx_begin_file(path);
    memset(&c->head, 0, sizeof(c->head));
    nfc_ctx_clear_dump();

    /* Open binary file */
    fres = f_open(&fil, path, FA_READ);
    if (fres != FR_OK) {
        platformLog("[BIN] f_open('%s') failed: %d\r\n", path, fres);
        c->file.sys_error = 1;
        return NFC_STORAGE_ERR_IO;
    }

    /* Read raw data into dump buffer */
    UINT file_size = f_size(&fil);
    if (file_size == 0) {
        f_close(&fil);
        c->file.sys_error = 1;
        return NFC_STORAGE_ERR_FORMAT;
    }

    /* Clamp to buffer capacity */
    uint32_t read_size = file_size;
    if (read_size > dump_buf_bytes)
        read_size = dump_buf_bytes;

    memset(dump_buf, 0, dump_buf_bytes);
    fres = f_read(&fil, dump_buf, read_size, &bytes_read);
    f_close(&fil);

    if (fres != FR_OK || bytes_read == 0) {
        platformLog("[BIN] f_read failed: fres=%d, read=%u\r\n", fres, bytes_read);
        c->file.sys_error = 1;
        return NFC_STORAGE_ERR_IO;
    }

    /* Calculate page count (4 bytes per page) */
    uint32_t page_count = bytes_read / 4;
    if (page_count == 0) {
        c->file.sys_error = 1;
        return NFC_STORAGE_ERR_FORMAT;
    }

    /* Extract 7-byte UID from NTAG layout */
    if (bytes_read >= 8) {
        c->head.uid[0] = dump_buf[0];   /* Page 0, byte 0 */
        c->head.uid[1] = dump_buf[1];   /* Page 0, byte 1 */
        c->head.uid[2] = dump_buf[2];   /* Page 0, byte 2 */
        /* dump_buf[3] = BCC0, skip */
        c->head.uid[3] = dump_buf[4];   /* Page 1, byte 0 */
        c->head.uid[4] = dump_buf[5];   /* Page 1, byte 1 */
        c->head.uid[5] = dump_buf[6];   /* Page 1, byte 2 */
        c->head.uid[6] = dump_buf[7];   /* Page 1, byte 3 */
        c->head.uid_len = 7;
    } else {
        c->file.sys_error = 1;
        return NFC_STORAGE_ERR_FORMAT;
    }

    /* Set NFC-A identity for NTAG215 */
    c->head.tech         = M1NFC_TECH_A;
    c->head.family       = M1NFC_FAM_ULTRALIGHT;
    c->head.a.atqa[0]    = 0x44;
    c->head.a.atqa[1]    = 0x00;
    c->head.a.has_atqa   = true;
    c->head.a.sak        = 0x00;
    c->head.a.has_sak    = true;

    /* Set GET_VERSION for NTAG215 */
    uint8_t ntag215_ver[8] = { 0x00, 0x04, 0x04, 0x02, 0x01, 0x00, 0x11, 0x03 };
    nfc_ctx_set_t2t_version(ntag215_ver, 8);

    /* Fix PACK for amiibo: page 134 bytes 0-1 must be 0x80 0x80.
     * Many dump tools write 0x00 because PWD/PACK are write-only on real tags.
     * The Switch sends PWD_AUTH and checks the 2-byte PACK response. */
    if (page_count >= 135 && bytes_read >= 135 * 4) {
        uint8_t *pack_page = &dump_buf[134 * 4];
        if (pack_page[0] == 0x00 && pack_page[1] == 0x00) {
            pack_page[0] = 0x80;
            pack_page[1] = 0x80;
            platformLog("[BIN] Fixed PACK at page 134: 80 80\r\n");
        }
    }

    /* Amiibo re-signing: if the master keys (key_retail.bin) are present on SD,
     * regenerate the data + tag HMACs for THIS dump's UID so it validates on a
     * real console. Fixes dumps whose HMACs don't match their UID — the classic
     * "some worked, some didn't". Only the first 520 bytes (figure region) are
     * touched; the UID, config, PWD and PACK pages are preserved. */
    if (page_count >= 135 && bytes_read >= 540) {
        if (m1_amiibo_ensure_keys()) {
            if (m1_amiibo_resign(dump_buf)) {
                platformLog("[BIN] Amiibo re-signed for UID\r\n");
            }
        } else {
            platformLog("[BIN] Amiibo keys not found; served dump as-is\r\n");
        }
    }

    /* Mark all read pages as valid */
    if (valid_bits && valid_bits_bytes > 0)
        memset(valid_bits, 0, valid_bits_bytes);

    for (uint32_t i = 0; i < page_count; i++) {
        mark_unit_valid(valid_bits, valid_bits_bytes, i);
    }

    /* Set dump metadata */
    nfc_ctx_set_dump(4, page_count, 0, dump_buf, valid_bits,
                     page_count - 1, true);

    /* Update UI */
    nfc_ctx_refresh_ui();
    c->file.sys_error = 0;

    platformLog("[BIN] Loaded %lu pages from '%s', UID=%s\r\n",
                (unsigned long)page_count, path,
                hex2Str(c->head.uid, c->head.uid_len));

    return NFC_STORAGE_OK;
}
