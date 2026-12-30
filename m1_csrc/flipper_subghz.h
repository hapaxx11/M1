/* See COPYING.txt for license details. */

/*
 * flipper_subghz.h
 *
 * Flipper Zero .sub file format parser for Sub-GHz signals
 *
 * M1 Project
 */

#ifndef FLIPPER_SUBGHZ_H_
#define FLIPPER_SUBGHZ_H_

#include "flipper_file.h"

#define FLIPPER_SUBGHZ_RAW_MAX_SAMPLES   8192
#define FLIPPER_SUBGHZ_PROTO_MAX_LEN     32
#define FLIPPER_SUBGHZ_PRESET_MAX_LEN    48
/* Width of the optional `Manufacture:` field in KeeLoq-family .sub files
 * — sized to match the longest entry in the built-in keeloq mfkeys table
 * (matches `KeeLoqMfrEntry::name`).  Kept on the parsed signal so the
 * SignalSettings save-back path can round-trip Manufacture
 * without re-opening the source file. */
#define FLIPPER_SUBGHZ_MANUF_MAX_LEN     48

/* Canonical Filetype: header string for Flipper-compatible RAW recordings
 * (.sub files with Protocol: RAW).  Used when writing files and kept here so
 * any module that emits Flipper-compatible RAW headers (e.g. m1_sub_ghz.c)
 * can share the constant without hardcoding the string. */
#define FLIPPER_SUBGHZ_RAW_FILETYPE      "Flipper SubGhz RAW File"

typedef enum {
	FLIPPER_SUBGHZ_TYPE_RAW = 0,
	FLIPPER_SUBGHZ_TYPE_PARSED
} flipper_subghz_type_t;

/*
 * Optional `CounterMode:` field carried by KeeLoq-family Flipper Key files
 * Selects the replay policy used by the KeeLoq encoder:
 *
 *   INCREMENT (default) — decrypt the captured hop word with the resolved
 *                          manufacturer key, increment the 16-bit rolling
 *                          counter, re-encrypt, and transmit.  Matches the
 *                          historical behaviour for every existing .sub file.
 *   STATIC              — re-emit the captured encrypted hop word verbatim
 *                          (no counter increment).  Useful for receivers
 *                          stuck on a known counter value.
 *
 * Files that omit the field, files that carry an unknown value, and all
 * non-KeeLoq protocols load as INCREMENT.
 */
typedef enum {
	FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT = 0,
	FLIPPER_SUBGHZ_COUNTER_MODE_STATIC    = 1,
} flipper_subghz_counter_mode_t;

typedef struct {
	flipper_subghz_type_t type;
	uint32_t frequency;                 /* Hz, e.g. 433920000 */
	char     preset[FLIPPER_SUBGHZ_PRESET_MAX_LEN];
	char     protocol[FLIPPER_SUBGHZ_PROTO_MAX_LEN];
	/* For parsed protocols */
	uint32_t bit_count;
	uint64_t key;
	uint32_t te;                        /* Timing element */
	uint32_t repeat;                    /* Optional Repeat field; zero = default */
	uint32_t serial;                    /* Optional ProtoPirate Serial field */
	uint32_t button;                    /* Optional ProtoPirate Btn field */
	uint32_t counter;                   /* Optional ProtoPirate Cnt field */
	/* For raw data */
	int16_t  raw_data[FLIPPER_SUBGHZ_RAW_MAX_SAMPLES];
	uint16_t raw_count;
	/* Optional `Manufacture:` field carried by KeeLoq-family Flipper Key
	 * files — empty string when not present.  Populated by the Key parser
	 * only; left as "" for RAW / M1-native files. */
	char     manufacture[FLIPPER_SUBGHZ_MANUF_MAX_LEN];
	/* Optional `CounterMode:` field. Defaults to INCREMENT
	 * for files that omit the field or carry an unrecognised value. */
	flipper_subghz_counter_mode_t counter_mode;
	/* Optional `Key_2:` field carried by ProtoPirate captures — the second
	 * key word (PSA: 16-bit; Renault V1: 24-bit; Ford V1: full 64-bit).
	 * The parser keeps up to 8 bytes, big-endian; `has_key_2` distinguishes
	 * "field absent" from a genuine zero value and is set only by the parser. */
	uint64_t key_2;
	bool     has_key_2;
	uint32_t crc;                           /* Optional Honda V7 CRC field */
	bool     has_crc;
	/* Complete upstream Raw frame: key holds bytes 0..7 and key_2 the rest.
	 * Protocol-specific tails are retained here; Lexus V0 keeps the full frame. */
	uint8_t  raw_len;
	uint8_t  raw_tail[40];
	uint8_t  variant;
	/* Optional PSA frame type, as written by ProtoPirate and in recovered files. */
	uint32_t protocol_type;
	bool     has_protocol_type;
	uint16_t installer_code;            /* Optional Nice O-Code IC field */
	bool     has_installer_code;
	/* Nice numeric CounterMode values use counter_mode directly; Static uses
	 * counter_mode == STATIC plus this flag to distinguish KAT numeric mode 1. */
	bool     nice_counter_replay;
	/* Set to true when the file was loaded from an M1 native .sgh format
	 * (not a Flipper .sub file).  Used to select the direct replay path
	 * which feeds the original file into the streaming engine without any
	 * temp-file conversion. */
	bool     is_m1_native;
} flipper_subghz_signal_t;

typedef struct {
	flipper_subghz_type_t type;
	uint32_t frequency;
	char     preset[FLIPPER_SUBGHZ_PRESET_MAX_LEN];
	char     protocol[FLIPPER_SUBGHZ_PROTO_MAX_LEN];
	uint32_t bit_count;
	uint64_t key;
	uint32_t te;
	uint32_t repeat;                    /* Optional Repeat field; zero = default */
	uint32_t serial;
	uint32_t button;
	uint32_t counter;
	char     manufacture[FLIPPER_SUBGHZ_MANUF_MAX_LEN];
	flipper_subghz_counter_mode_t counter_mode;
	uint64_t key_2;
	bool     has_key_2;
	uint32_t crc;
	bool     has_crc;
	uint8_t  raw_len;
	uint8_t  raw_tail[40];
	uint8_t  variant;
	uint32_t protocol_type;
	bool     has_protocol_type;
	uint16_t installer_code;
	bool     has_installer_code;
	bool     nice_counter_replay;
	bool     is_m1_native;
} flipper_subghz_key_file_t;

#define FLIPPER_SUBGHZ_PSA_TEA_TYPE 0x36u

static inline bool flipper_subghz_psa_is_tea_candidate(bool has_key_2,
                                                        bool has_protocol_type,
                                                        uint32_t protocol_type)
{
	return has_key_2 &&
	       (!has_protocol_type ||
	        protocol_type == FLIPPER_SUBGHZ_PSA_TEA_TYPE);
}

/*
 * Lightweight header probe — reads only the first few header lines of a
 * .sgh/.sub file to determine format and extract frequency/modulation without
 * loading any raw sample data.  Used by the playlist scene to dispatch each
 * playlist entry without the 16 KB overhead of a full flipper_subghz_signal_t.
 */
typedef struct {
	bool    is_m1_native;   /* true = M1 native .sgh format */
	bool    is_noise;       /* true = RAW/NOISE recording, false = PACKET/Key */
	uint32_t frequency;     /* Hz, from header */
	uint8_t modulation;     /* MODULATION_OOK / MODULATION_FSK / MODULATION_ASK */
} flipper_subghz_probe_t;

/* Probe just the header of a .sgh/.sub file (no Data: lines loaded).
 * Returns false if the file cannot be opened or frequency is missing. */
bool flipper_subghz_probe(const char *path, flipper_subghz_probe_t *out);

/* Load a .sub file (Flipper format) or M1 native .sgh file */
bool flipper_subghz_load(const char *path, flipper_subghz_signal_t *out);

/* Load only key metadata, bounding the full parser's temporary raw-sample storage. */
bool flipper_subghz_load_key_file(const char *path, flipper_subghz_key_file_t *out);

/* Save a Flipper-compatible .sub file */
bool flipper_subghz_save(const char *path, const flipper_subghz_signal_t *sig);

/* Save an M1 native .sgh PACKET file */
bool flipper_subghz_save_m1native(const char *path, const flipper_subghz_signal_t *sig);

/*
 * Lightweight key-only save helpers — write a parsed (decoded) signal directly
 * from its individual fields without requiring a flipper_subghz_signal_t on the
 * caller's stack.  Use these in any save path that deals with key/protocol
 * signals (never RAW); doing so avoids a ~16 KB stack or BSS allocation.
 */
bool flipper_subghz_save_key(const char *path, uint32_t frequency,
                              const char *preset, const char *protocol,
                              uint32_t bit_count, uint64_t key, uint32_t te);
bool flipper_subghz_save_key_repeat(const char *path, uint32_t frequency,
                                    const char *preset, const char *protocol,
                                    uint32_t bit_count, uint64_t key,
                                    uint32_t te, uint32_t repeat);

/*
 * Variant of flipper_subghz_save_key() that also writes a `Manufacture:`
 * field — required for KeeLoq-family Create-from-scratch keys so the
 * replay path can look up the manufacturer master key.  Pass a NULL or
 * empty @p manufacture and the function falls back to the plain
 * save_key() behaviour (no Manufacture: line written).
 */
bool flipper_subghz_save_key_with_manufacture(const char *path,
                                               uint32_t    frequency,
                                               const char *preset,
                                               const char *protocol,
                                               uint32_t    bit_count,
                                               uint64_t    key,
                                               uint32_t    te,
                                               const char *manufacture);

/*
 * Variant of flipper_subghz_save_key() that also writes the `Key_2:` field —
 * the second key word carried by ProtoPirate captures (PSA: 2 bytes; Renault
 * V1: 3 bytes) and required to seed the brute-force searches.  `key_2_len`
 * selects how many low bytes of `key_2` are written (big-endian); the Key_2
 * line follows the Key line, matching ProtoPirate capture field order.
 */
bool flipper_subghz_save_key_with_key2(const char *path,
                                        uint32_t    frequency,
                                        const char *preset,
                                        const char *protocol,
                                        uint32_t    bit_count,
                                        uint64_t    key,
                                        uint32_t    key_2,
                                        uint8_t     key_2_len,
                                        uint32_t    te);

/*
 * Save a PSA capture patched with the fields recovered by the TEA
 * brute-force search (Sub_Ghz/subghz_psa_bruteforce.c): the original
 * Key/Key_2 plus recovered Serial, Btn, Cnt, Type (0x36), CRC and Seed —
 * the same write-back set the ProtoPirate reference applies after a
 * successful search.
 */
struct subghz_psa_bf_result;  /* defined in Sub_Ghz/subghz_psa_bruteforce.h */
bool flipper_subghz_save_psa_recovered(const char *path,
                                        uint32_t    frequency,
                                        const char *preset,
                                        uint32_t    bit_count,
                                        uint64_t    key,
                                        uint32_t    key_2,
                                        uint32_t    te,
                                        const struct subghz_psa_bf_result *result);

/*
 * Save a Renault V1 capture patched with the seed (IV) recovered by the
 * Hitag2 brute-force search: Key/Key_2 plus Serial, Btn, Cnt (full counter
 * reconstructed from the seed), Hop, Seed (4 hex bytes) and Recovered: 01 —
 * the ProtoPirate post-search write-back set.
 */
bool flipper_subghz_save_renault_v1_recovered(const char *path,
                                               uint32_t    frequency,
                                               const char *preset,
                                               uint32_t    bit_count,
                                               uint64_t    key,
                                               uint32_t    key_2,
                                               uint32_t    te,
                                               uint32_t    seed);

/*
 * Save a Kia V6 capture with the fields needed to re-encrypt frames for TX
 * (Sub_Ghz/subghz_kia_v6_encoder.c): Key (serial<<32|counter, the decoder
 * layout) plus Btn and Fx.
 */
bool flipper_subghz_save_kia_v6(const char *path,
                                 uint32_t    frequency,
                                 const char *preset,
                                 uint32_t    bit_count,
                                 uint64_t    key,
                                 uint32_t    te,
                                 uint8_t     button,
                                 uint8_t     fx);

/*
 * Save a VAG capture with the ProtoPirate field set needed to re-encrypt
 * frames for TX (Sub_Ghz/subghz_vag_encoder.c): Key (logical Key1; its top
 * byte is the manufacturer tag), `Key_2:`, plus Serial/Btn/Cnt/Type.
 * Readers also accept the legacy VAG `Key2:` spelling.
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
                              uint8_t     type);

/*
 * Save variant that additionally writes the optional
 * `CounterMode:` field.  The field is only emitted when @p counter_mode
 * differs from the default (Increment), so files round-tripped from
 * existing files continue to look identical on disk.  @p manufacture is
 * handled exactly as in flipper_subghz_save_key_with_manufacture().
 */
bool flipper_subghz_save_key_full(const char *path,
                                   uint32_t    frequency,
                                   const char *preset,
                                   const char *protocol,
                                   uint32_t    bit_count,
                                   uint64_t    key,
                                   uint32_t    te,
                                   const char *manufacture,
                                   flipper_subghz_counter_mode_t counter_mode);

bool flipper_subghz_save_m1native_key(const char *path, uint32_t frequency,
                                       const char *preset, const char *protocol,
                                       uint32_t bit_count, uint64_t key, uint32_t te);
bool flipper_subghz_save_m1native_key_with_key2(
    const char *path, uint32_t frequency, const char *preset,
    const char *protocol, uint32_t bit_count, uint64_t key,
    uint32_t key_2, uint8_t key_2_len, uint32_t te);

typedef struct {
    uint32_t frequency;
    const char *preset;
    const char *protocol;
    uint32_t bit_count;
    uint64_t key;
    uint64_t key_2;
    uint8_t key_2_len;
    uint32_t te;
    uint32_t serial;
    uint32_t button;
    uint32_t counter;
    uint8_t type;
    uint8_t fx;
    uint8_t raw_len;
    const uint8_t *raw_tail;
    uint8_t variant;
    uint16_t installer_code;
    bool     has_installer_code;
    uint8_t  counter_mode;
    bool     nice_counter_replay;
    const uint8_t *urmet_raw;
    uint8_t  urmet_raw_len;
} flipper_subghz_key_capture_t;

bool flipper_subghz_save_key_capture(const char *path, bool m1_native,
                                      const flipper_subghz_key_capture_t *capture);

/* Map Flipper preset name to M1 modulation type */
uint8_t flipper_subghz_preset_to_modulation(const char *preset);

/* Convert frequency in Hz to closest M1 SI4463 band */
uint8_t flipper_subghz_freq_to_band(uint32_t freq_hz);

/* Pure-logic helper: returns true if filetype/version header strings indicate
 * an M1 native .sgh file (as opposed to a Flipper .sub file).
 * Exposed for unit testing without file I/O dependencies. */
bool flipper_subghz_is_m1_native_header(const char *filetype_val,
                                         const char *version_val);

/*
 * Emulate replay path selector — pure dispatch logic.
 *
 * Encoding the decision as a named function (rather than an inline
 * comparison) makes the dispatch gate testable in isolation, documents
 * the contract precisely, and prevents silent regressions: if anyone
 * changes the dispatch rule the corresponding unit test will fail.
 *
 * DIRECT   → sub_ghz_replay_datafile()    — feeds the original .sgh file
 *             straight into the streaming engine; no conversion, no temp file.
 *             Used for M1 native NOISE recordings from Hapax, C3.12, SiN360.
 *
 * CONVERT  → sub_ghz_replay_flipper_file() — converts to temp .sgh before
 *             streaming.  Used for Flipper .sub RAW files (need sign-strip)
 *             and all PACKET/key files (need the key encoder path).
 */
typedef enum {
	FLIPPER_SUBGHZ_EMULATE_DIRECT,  /* sub_ghz_replay_datafile()      */
	FLIPPER_SUBGHZ_EMULATE_CONVERT, /* sub_ghz_replay_flipper_file()  */
} flipper_subghz_emulate_path_t;

/**
 * @brief  Choose the replay path for a loaded signal.
 *
 * @param  is_raw       true when the loaded file is a RAW/NOISE recording
 *                      (FLIPPER_SUBGHZ_TYPE_RAW), false for PACKET/key files.
 * @param  is_m1_native true when flipper_subghz_load() set is_m1_native
 *                      (M1 native .sgh format), false for Flipper .sub files.
 * @return DIRECT when the file can stream without conversion; CONVERT otherwise.
 */
static inline flipper_subghz_emulate_path_t
flipper_subghz_emulate_path(bool is_raw, bool is_m1_native)
{
	/* Only M1 native NOISE files skip conversion.
	 * PACKET files (even native) always need the key encoder path.
	 * Flipper .sub RAW files always need the sign-strip conversion. */
	return (is_raw && is_m1_native)
	       ? FLIPPER_SUBGHZ_EMULATE_DIRECT
	       : FLIPPER_SUBGHZ_EMULATE_CONVERT;
}

#endif /* FLIPPER_SUBGHZ_H_ */
