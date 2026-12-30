/* See COPYING.txt for license details. */

/*
 * nfc_ctx.h
 *
 *      Author: watlogic22
 */

#ifndef NFC_DRV_NFC_CTX_H_
#define NFC_DRV_NFC_CTX_H_

#include <stdint.h>
#include <stdbool.h>
#include "rfal_nfc.h"
#include "nfc_fileio.h"
#include "nfc_desfire.h"
#include "nfc_st25tb.h"
#include "nfc_slix.h"
#include "nfc_poller_helpers.h"
#include "main.h"


/* ------- Size/parser line buffer defaults (redefine in project settings if needed) ------- */
#ifndef NFC_PATH_MAX
#define NFC_PATH_MAX        128
#endif

#ifndef NFC_LINE_MAX
#define NFC_LINE_MAX        256
#endif

#ifndef NFC_TITLE_MAX
#define NFC_TITLE_MAX       24
#endif

#ifndef NFC_UID_TEXT_MAX
#define NFC_UID_TEXT_MAX    32  /* "AA BB CC DD ..." */
#endif

// nfc_ctx.file.source_kind Info
#define LIVE_CARD   0   // Read card
#define LOAD_FILE   1   // Load file


#define M1NFC_FAM_CLASSIC        0
#define M1NFC_FAM_ULTRALIGHT     1
#define M1NFC_FAM_DESFIRE        2
#define M1NFC_FAM_ICLASS         3
#define M1NFC_FAM_15693          4
#define M1NFC_FAM_T4T            5
#define M1NFC_FAM_FELICA         6
#define M1NFC_FAM_ST25TB         7
#define M1NFC_FAM_GENERIC        8
#define M1NFC_FAM_NTAG4XX        9
#define M1NFC_FAM_EMV           10

#define M1NFC_TECH_A    0
#define M1NFC_TECH_B    1
#define M1NFC_TECH_F    2
#define M1NFC_TECH_V    3

#define NFC_T2T_NDEF_MAX_LEN   240   // Adjust later if needed


/* NFC dump workspace (size can be adjusted as needed) */
#define NFC_DUMP_BUF_SIZE    4096U                             /* Maximum dump data capacity */
#define NFC_VALID_BITS_SIZE  (NFC_DUMP_BUF_SIZE / 4U / 8U)     /* Based on minimum unit 4B (Type2 page) */
#define NFC_DUMP_MAX_UNITS      256U                             /* Maximum unit count (dump buffer / unit size) */
#define NFC_BYTE_VALID_BITS_SIZE (NFC_DUMP_BUF_SIZE / 8U)

extern uint8_t g_nfc_dump_buf[NFC_DUMP_BUF_SIZE];
extern uint8_t g_nfc_valid_bits[NFC_VALID_BITS_SIZE];
extern uint8_t g_nfc_byte_valid_bits[NFC_BYTE_VALID_BITS_SIZE];
extern uint16_t g_nfc_ntag_page_count;

/* ======================= 1) File/State ======================= */
/* State used in storage_browse() selection, extension check (.nfc), full path generation, etc. */
typedef struct {
    char     path[NFC_PATH_MAX]; /* Selected full path */
    uint8_t  uret;               /* Temporary return value (general purpose) */
    uint8_t  sys_error;          /* 0=OK, !0=error */
    uint8_t  ext_len;            /* Can be used for extension length check */
    uint8_t  ret_code;           /* For storing upper API return codes, etc. */
    bool     source_kind;
} nfc_file_state_t;

/* ======================= 2) Header (Card Identity) ======================= */
/* Core information needed for file header and UI summary: Tech/Family/UID/ATQA/SAK/ATS, etc. */
typedef struct {
    uint8_t       tech;                    /* M1NFC_TECH_A/B/F/V */
    uint8_t       family;                  /* M1NFC_FAM_CLASSIC/UL/… */

    uint8_t       uid[10];
    uint8_t       uid_len;

    /* Tech A additional information */
    struct {
        uint8_t   atqa[2];  bool has_atqa;
        uint8_t   sak;      bool has_sak;
        uint8_t   ats[32];  // default
        uint8_t   ats_len;  /* Can be 0 */
    } a;
    struct {
        uint8_t   application_data[4];
        uint8_t   protocol_info[3];
        bool      has_metadata;
        bool      is_iso_dep;
    } b;
} nfc_header_t;

/* ======================= 3) Dump Metadata ======================= */
/* Format definition and workspace pointer for body data (pages/blocks/units) */
typedef struct {
    uint16_t  unit_size;        /* Type2=4, Classic=16, others situation-dependent */
    uint32_t  unit_count;       /* Number of units allocated (maximum) */
    uint32_t  origin;           /* Starting index (usually 0) */
    uint8_t  *data;             /* Global workspace bound by nfc_alloc_dump() */
    uint8_t  *valid_bits;       /* NULL if all valid, otherwise unit-wise valid bitmap */
    uint32_t  valid_bits_bytes; /* Capacity of valid_bits in bytes */
    uint8_t  *byte_valid_bits;  /* NULL if no byte-level map, otherwise byte-wise valid bitmap */
    uint32_t  max_seen_unit;    /* Maximum index actually observed during parsing */
    bool      has_dump;         /* Whether dump exists (for UI display) */
} nfc_dump_meta_t;

/* ======================= 4) Parser State ======================= */
/* Line-based I/O and current scan pointer — same concept as SubGhz block refill/line scan */
typedef struct {
    nfcfio_t  io;                      /* Line I/O context */
    char      line[NFC_LINE_MAX];      /* Single line buffer */
    char     *token;                   /* Token parsing pointer (temporary) */
    const char *p;                     /* Scan pointer (temporary) */
    uint8_t   parse_error;             /* 0=OK, otherwise=error code */
} nfc_parser_t;

/* ======================= 5) UI/Behavior State ======================= */
/* Runtime flags: immediate display text, emulation mode, preview count, etc. */
typedef struct {
    char    title_text[NFC_TITLE_MAX];   /* "Ultralight/NTAG", "Classic", etc. */
    char    uid_text[NFC_UID_TEXT_MAX];  /* UID HEX string "AA BB ..." */
    bool    emulate_uid_only;            /* true=UID-only emulation, false=RAW if possible */
    uint8_t preview_units;               /* Dump preview unit count (log/UI) */
} nfc_ui_state_t;

/* ======================= 6) NDEF Storage ======================= */
typedef struct {
    uint8_t  ndef[NFC_T2T_NDEF_MAX_LEN];
    uint16_t ndef_len;
    bool     valid;                  // Flag indicating if NDEF is actually filled
    bool     ultralight_c;
    uint8_t  ulc_auth_status;
    uint8_t  signature[32];
    uint32_t counters[3];
    uint8_t  tearing[3];
    uint32_t auth_attempts;
    uint8_t  metadata_valid;
} nfc_t2t_info_t;

enum {
    NFC_MFU_COUNTER_VALID_0 = 0x01,
    NFC_MFU_COUNTER_VALID_1 = 0x02,
    NFC_MFU_COUNTER_VALID_2 = 0x04,
    NFC_MFU_TEARING_VALID_0 = 0x08,
    NFC_MFU_TEARING_VALID_1 = 0x10,
    NFC_MFU_TEARING_VALID_2 = 0x20,
    NFC_MFU_SIGNATURE_VALID = 0x40,
};

typedef enum {
    NFC_AUTH_KEY_NONE = 0,
    NFC_AUTH_KEY_ULC,
    NFC_AUTH_KEY_DESFIRE,
    NFC_AUTH_KEY_XIAOMI,
} nfc_auth_key_owner_t;

typedef struct {
    uint8_t key[24];
    nfc_auth_key_owner_t owner;
    uint8_t key_size;
} nfc_auth_info_t;

/* ======================= Top-level Runtime Context ======================= */
/* Gathers the above 5 blocks in one place for clean passing between functions */
#define NFC_FELICA_SYSTEM_MAX 8U
#define NFC_FELICA_SERVICE_MAX 16U
#define NFC_FELICA_AREA_MAX 8U

typedef struct {
    uint16_t code;
    uint16_t end;
} nfc_felica_area_t;

typedef struct {
    uint8_t pmm[8];
    uint16_t system_codes[NFC_FELICA_SYSTEM_MAX];
    uint16_t service_codes[NFC_FELICA_SERVICE_MAX];
    nfc_felica_area_t areas[NFC_FELICA_AREA_MAX];
    uint8_t system_count;
    uint8_t service_count;
    uint8_t area_count;
    bool pmm_valid;
} nfc_felica_info_t;

#define NFC_DESFIRE_APP_LIMIT 8U

typedef struct {
    uint8_t version[NFC_DESFIRE_VERSION_SIZE + 1U];
    uint8_t app_ids[NFC_DESFIRE_APP_LIMIT][3];
    uint8_t file_ids[NFC_DESFIRE_APP_LIMIT][NFC_DESFIRE_FILE_MAX];
    uint8_t file_settings[NFC_DESFIRE_APP_LIMIT][NFC_DESFIRE_FILE_MAX][NFC_DESFIRE_FILE_SETTINGS_MAX];
    uint8_t file_settings_len[NFC_DESFIRE_APP_LIMIT][NFC_DESFIRE_FILE_MAX];
    uint16_t file_data_offsets[NFC_DESFIRE_APP_LIMIT][NFC_DESFIRE_FILE_MAX];
    uint16_t file_data_lengths[NFC_DESFIRE_APP_LIMIT][NFC_DESFIRE_FILE_MAX];
    uint16_t data_bytes;
    uint8_t file_counts[NFC_DESFIRE_APP_LIMIT];
    uint8_t app_key_flags[NFC_DESFIRE_APP_LIMIT];
    uint8_t app_max_keys[NFC_DESFIRE_APP_LIMIT];
    uint8_t app_key_types[NFC_DESFIRE_APP_LIMIT];
    uint8_t app_key_versions[NFC_DESFIRE_APP_LIMIT][NFC_DESFIRE_KEY_MAX];
    uint8_t app_key_version_counts[NFC_DESFIRE_APP_LIMIT];
    uint8_t app_key_valid;
    uint8_t key_versions[NFC_DESFIRE_KEY_MAX];
    uint8_t key_version_count;
    uint32_t free_bytes;
    uint8_t app_count;
    uint8_t key_flags;
    uint8_t max_keys;
    uint8_t key_type;
    bool version_valid;
    bool free_valid;
    bool key_valid;
} nfc_desfire_info_t;

typedef struct {
    uint8_t system_otp[NFC_ST25TB_BLOCK_SIZE];
    uint8_t type;
    bool system_otp_valid;
} nfc_st25tb_info_t;

typedef struct {
    nfc_file_state_t  file;
    nfc_header_t      head;
    nfc_dump_meta_t   dump;
    nfc_parser_t      parser;
    nfc_ui_state_t    ui;
    nfc_t2t_info_t    t2t;   // Type 2 Tag (NTAG, etc.) related information
    nfc_auth_info_t   auth;
    uint64_t          mfc_key_a_mask;
    uint64_t          mfc_key_b_mask;
    nfc_felica_info_t felica;
    nfc_desfire_info_t desfire;
    nfc_st25tb_info_t st25tb;
    nfc_emv_application_t emv;
    uint8_t slix_signature[NFC_SLIX_SIGNATURE_SIZE];
    nfc_slix_nxp_info_t slix_nxp_info;
    uint8_t slix_passwords[NFC_SLIX_PASSWORD_COUNT][4];
    uint8_t nfcv_security[256];
    uint16_t nfcv_security_count;
    uint8_t nfcv_system_flags;
    uint8_t nfcv_dsfid;
    uint8_t nfcv_afi;
    uint8_t nfcv_ic_ref;
    uint8_t slix_password_valid;
    bool slix_privacy;
    bool slix_accept_all_passwords;
    bool slix_nxp_info_valid;
    bool slix_signature_valid;
} nfc_run_ctx_t;


/**
 * @brief nfc_ctx_module_init - Initialize module: prepare global context/mutex
 * 
 * @retval None
 */
void nfc_ctx_module_init(void);

/**
 * @brief nfc_ctx_get - Return pointer for modules that need write access
 * 
 * @retval Pointer to global NFC context
 */
nfc_run_ctx_t* nfc_ctx_get(void);

/**
 * @brief nfc_run_ctx_init - Reset context to default values
 * 
 * @param[in,out] c Pointer to NFC context structure
 * @retval None
 */
void nfc_run_ctx_init(nfc_run_ctx_t* c);

/**
 * @brief nfc_ctx_begin_live - Source switch (Live): set basic fields
 * 
 * @retval None
 */
void nfc_ctx_begin_live(void);

/**
 * @brief nfc_ctx_begin_file - Source switch (File): set basic fields
 * 
 * @param[in] fullpath Full path to NFC file
 * @retval None
 */
void nfc_ctx_begin_file(const char* fullpath);

/**
 * @brief nfc_ctx_refresh_ui - Update UI string with family/UID
 * 
 * @retval None
 */
void nfc_ctx_refresh_ui(void);

/**
 * @brief nfc_ctx_clear_dump - Clear dump metadata/pointer binding (set)/release (clear)
 * 
 * @retval None
 */
void nfc_ctx_clear_dump(void);

/**
 * @brief nfc_ctx_set_dump - Set dump metadata/pointer binding
 * 
 * @param[in] unit_size Size of each unit
 * @param[in] unit_count Total number of units
 * @param[in] origin Starting index
 * @param[in] data Pointer to dump data buffer
 * @param[in] valid_bits Pointer to valid bits bitmap
 * @param[in] max_seen_unit Maximum unit index seen
 * @param[in] has_dump Whether dump exists
 * @retval None
 */
void nfc_ctx_set_dump(uint16_t unit_size, uint32_t unit_count, uint32_t origin,
                      uint8_t* data, uint8_t* valid_bits, uint32_t max_seen_unit, bool has_dump);
void nfc_ctx_set_byte_valid_bits(uint8_t *valid_bits);

/**
 * @brief FillNfcContextFromDevice - Fill nfc_ctx from device (header/UI)
 * 
 * @param[in] dev Pointer to RFAL NFC device
 * @retval 0 Success
 * @retval 1 Invalid device
 * @retval 2 Unsupported device type
 */
uint8_t FillNfcContextFromDevice(const rfalNfcDevice* dev);

/**
 * @brief nfc_classify_family_from_nfca - Weak default rule: classify Family by SAK/ATQA (redefine in project if desired)
 * 
 * @param[in] sak SAK value
 * @param[in] atqa ATQA array (2 bytes)
 * @retval Family code (M1NFC_FAM_*), 0 if unknown
 */
uint8_t nfc_classify_family_from_nfca(uint8_t sak, const uint8_t atqa[2]);

/**
 * @brief nfc_ctx_sync_emu - Reflect current nfc_ctx.head content to emulator EmuNfcA(g_emuA)
 * 
 * @retval None
 */
void nfc_ctx_sync_emu(void);

/* Type 2 Tag NDEF helpers */
/**
 * @brief nfc_ctx_clear_t2t_ndef - Clear T2T NDEF data
 * 
 * @retval None
 */
void nfc_ctx_clear_t2t_ndef(void);

/**
 * @brief nfc_ctx_set_t2t_ndef - Set T2T NDEF data
 * 
 * @param[in] buf Pointer to NDEF data buffer
 * @param[in] len Length of NDEF data
 * @retval None
 */
void nfc_ctx_set_t2t_ndef(const uint8_t *buf, uint16_t len);

/**
 * @brief nfc_ctx_get_t2t_info - Get T2T info structure pointer
 * 
 * @retval Pointer to T2T info structure
 */
const nfc_t2t_info_t * nfc_ctx_get_t2t_info(void);

/*-------------util function-----------*/
/**
 * @brief nfc_ctx_dump_t2t_ndef - Dump T2T NDEF data in hex/ASCII format
 * 
 * @retval None
 */
void nfc_ctx_dump_t2t_ndef(void);

/**
 * @brief nfc_ctx_dump_t2t_pages - Dump T2T pages in hex/ASCII format
 * 
 * @retval None
 */
void nfc_ctx_dump_t2t_pages(void);

/**
 * @brief nfc_ctx_get_t2t_page_count - Return Type 2 / NTAG page count
 * 
 * @retval Page count, or 0 if not T2T or dump invalid
 */
uint16_t nfc_ctx_get_t2t_page_count(void);

/**
 * @brief nfc_ctx_get_t2t_page - Get T2T page data
 * 
 * @param[in] pageIndex Page index to retrieve
 * @param[out] out Output buffer (4 bytes)
 * @retval true Success
 * @retval false Failed
 */
bool nfc_ctx_get_t2t_page(uint16_t pageIndex, uint8_t out[4]);

/**
 * @brief nfc_ctx_format_t2t_page_line - Format T2T page as single line string
 * 
 * @param[in] pageIndex Page index to format
 * @param[out] buf Output buffer for formatted string
 * @param[in] bufSize Size of output buffer
 * @param[in] revealKeys Whether password and PACK pages may be displayed
 * @retval true Success
 * @retval false Failed
 */
bool nfc_ctx_format_t2t_page_line(uint16_t pageIndex, char *buf, size_t bufSize,
                                  bool revealKeys);

/**
 * @brief nfc_ctx_set_t2t_version - Set T2T version information
 * 
 * @param[in] ver Pointer to version data
 * @param[in] len Length of version data
 * @retval None
 */
void nfc_ctx_set_t2t_version(const uint8_t *ver, uint8_t len);

/**
 * @brief nfc_ctx_get_t2t_version - Get T2T version information
 * 
 * @param[out] out Output buffer (8 bytes)
 * @retval Length of version data (0 if not available)
 */
uint8_t nfc_ctx_get_t2t_version(uint8_t out[8]);

/**
 * @brief nfc_ctx_set_t2t_page - Set T2T page data
 * 
 * @param[in] page Page number to write
 * @param[in] data Page data (4 bytes)
 * @retval None
 */
void nfc_ctx_set_t2t_page(uint16_t page, const uint8_t data[4]);


/* --------- Password Auth helpers (Unlock with Password) ---------- */

/** Password source */
typedef enum {
    NFC_PWD_SRC_NONE = 0,
    NFC_PWD_SRC_MANUAL,     /**< User-entered via keyboard */
    NFC_PWD_SRC_CAPTURED    /**< Captured from reader during emulation */
} nfc_pwd_source_t;

/**
 * @brief Set manual password for next tag read
 * @param[in] pwd 4-byte password
 */
void nfc_ctx_set_manual_pwd(const uint8_t pwd[4]);

/**
 * @brief Get manual password if set
 * @param[out] pwd_out 4-byte output buffer
 * @retval true Password available
 */
bool nfc_ctx_get_manual_pwd(uint8_t pwd_out[4]);

/**
 * @brief Clear manual password
 */
void nfc_ctx_clear_manual_pwd(void);

void nfc_ctx_set_auth_key(const uint8_t key[16], nfc_auth_key_owner_t owner);
bool nfc_ctx_get_auth_key(uint8_t key_out[16], nfc_auth_key_owner_t owner);
bool nfc_ctx_set_auth_key_sized(const uint8_t *key, uint8_t key_size,
                                nfc_auth_key_owner_t owner);
uint8_t nfc_ctx_get_auth_key_sized(uint8_t *key_out, uint8_t capacity,
                                   nfc_auth_key_owner_t owner);
void nfc_ctx_set_auth_owner(nfc_auth_key_owner_t owner);
bool nfc_ctx_auth_pending(nfc_auth_key_owner_t owner);
void nfc_ctx_clear_auth_key(void);

#define NFC_CTX_ULC_AUTH_NONE     0U
#define NFC_CTX_ULC_AUTH_FAILED   1U
#define NFC_CTX_ULC_AUTH_SUCCESS  2U
void nfc_ctx_set_ulc_auth_status(uint8_t status);
uint8_t nfc_ctx_get_ulc_auth_status(void);

/**
 * @brief Set captured password (from reader during emulation)
 * @param[in] pwd 4-byte password
 */
void nfc_ctx_set_captured_pwd(const uint8_t pwd[4]);

/**
 * @brief Get captured password if available
 * @param[out] pwd_out 4-byte output buffer
 * @retval true Password available
 */
bool nfc_ctx_get_captured_pwd(uint8_t pwd_out[4]);

/**
 * @brief Clear captured password
 */
void nfc_ctx_clear_captured_pwd(void);

/**
 * @brief Check if any password is available (manual or captured)
 * @param[out] pwd_out 4-byte output buffer (manual takes priority)
 * @param[out] source  Source of the password (optional, NULL ok)
 * @retval true Password available
 */
bool nfc_ctx_get_best_pwd(uint8_t pwd_out[4], nfc_pwd_source_t *source);


#endif /* NFC_DRV_NFC_CTX_H_ */
