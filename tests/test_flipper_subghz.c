/* See COPYING.txt for license details. */

/*
 * test_flipper_subghz.c
 *
 * Regression tests for flipper_subghz.c — preset-to-modulation and
 * frequency-to-band mapping functions.
 *
 * Bug context:
 *   1. Sub-GHz 2FSK replay at all frequencies — Emulate incorrectly used OOK
 *      for FSK presets because the preset parser was case-sensitive and did
 *      not recognize mixed-case Flipper preset strings like
 *      "FuriHalSubGhzPreset2FSKDev238Async".
 *   2. ASK presets were not recognized at all, causing modulation to fall
 *      through to MODULATION_UNKNOWN.
 *   3. Frequency-to-band mapping determines which SI4463 radio config to
 *      load; incorrect mapping causes the radio to fail to transmit.
 *
 * Build:
 *   cmake -B build-tests -S tests && cmake --build build-tests
 *   ctest --test-dir build-tests --output-on-failure
 */

#include "unity.h"
#include "m1_sub_ghz.h"
#include <stdio.h>
#include <stdlib.h>

/* Declaration from flipper_subghz.h — we include the header directly */
#include "flipper_subghz.h"
#include "subghz_saved_capture.h"
#include "subghz_urmet.h"
#include "subghz_raw_decoder.h"
#include "subghz_modem_profile.h"
#include "subghz_audi_v3.h"
#include "subghz_psa_bruteforce.h"  /* subghz_psa_bf_result_t */
#include "ff.h"

void setUp(void) {}
void tearDown(void) {}

static void assert_key_file_fields(const char *path, const char *protocol,
                                   uint32_t bit_count, uint64_t key, uint64_t key_2)
{
    flipper_subghz_key_file_t loaded;
    TEST_ASSERT_TRUE(flipper_subghz_load_key_file(path, &loaded));
    TEST_ASSERT_EQUAL_STRING(protocol, loaded.protocol);
    TEST_ASSERT_EQUAL_UINT32(bit_count, loaded.bit_count);
    TEST_ASSERT_EQUAL_HEX64(key, loaded.key);
    TEST_ASSERT_TRUE(loaded.has_key_2);
    TEST_ASSERT_EQUAL_HEX64(key_2, loaded.key_2);
}

/* ===================================================================
 * flipper_subghz_preset_to_modulation — case-insensitive matching
 *
 * This was the core bug: the original parser used strcmp/strstr which
 * was case-sensitive.  Flipper .sub files use mixed-case preset names
 * like "FuriHalSubGhzPresetOok650Async".  The fix added stristr()
 * for case-insensitive substring matching.
 * =================================================================== */

void test_preset_ook_standard(void)
{
	/* Standard Flipper OOK preset — most common in .sub files */
	TEST_ASSERT_EQUAL_UINT8(MODULATION_OOK,
		flipper_subghz_preset_to_modulation("FuriHalSubGhzPresetOok650Async"));
}

void test_preset_ook_270(void)
{
	TEST_ASSERT_EQUAL_UINT8(MODULATION_OOK,
		flipper_subghz_preset_to_modulation("FuriHalSubGhzPresetOok270Async"));
}

void test_preset_ook_lowercase(void)
{
	/* Case-insensitive: all lowercase should still match */
	TEST_ASSERT_EQUAL_UINT8(MODULATION_OOK,
		flipper_subghz_preset_to_modulation("furihalsubghzpresetook650async"));
}

void test_preset_ook_uppercase(void)
{
	/* Case-insensitive: all uppercase */
	TEST_ASSERT_EQUAL_UINT8(MODULATION_OOK,
		flipper_subghz_preset_to_modulation("FURIHALSUBGHZPRESETOOK650ASYNC"));
}

void test_preset_fsk_2fsk(void)
{
	/* 2FSK preset — this was the bug: standard band configs forced OOK
	 * for all frequencies, and CUSTOM band only checked FSK >= 850 MHz */
	TEST_ASSERT_EQUAL_UINT8(MODULATION_FSK,
		flipper_subghz_preset_to_modulation("FuriHalSubGhzPreset2FSKDev238Async"));
}

void test_preset_fsk_2fsk_476(void)
{
	TEST_ASSERT_EQUAL_UINT8(MODULATION_FSK,
		flipper_subghz_preset_to_modulation("FuriHalSubGhzPreset2FSKDev476Async"));
}

void test_preset_fsk_gfsk(void)
{
	TEST_ASSERT_EQUAL_UINT8(MODULATION_GFSK,
		flipper_subghz_preset_to_modulation("FuriHalSubGhzPresetGFSK9_99KbAsync"));
}

void test_preset_fsk_lowercase(void)
{
	TEST_ASSERT_EQUAL_UINT8(MODULATION_FSK,
		flipper_subghz_preset_to_modulation("furihalsubghzpreset2fskdev238async"));
}

void test_preset_msk(void)
{
	TEST_ASSERT_EQUAL_UINT8(MODULATION_MSK,
		flipper_subghz_preset_to_modulation("FuriHalSubGhzPresetMSK99_97KbAsync"));
}

void test_preset_ask(void)
{
	/* ASK preset — was completely unrecognized before the fix */
	TEST_ASSERT_EQUAL_UINT8(MODULATION_ASK,
		flipper_subghz_preset_to_modulation("FuriHalSubGhzPresetASK"));
}

void test_preset_ask_lowercase(void)
{
	TEST_ASSERT_EQUAL_UINT8(MODULATION_ASK,
		flipper_subghz_preset_to_modulation("ask_custom_preset"));
}

void test_preset_unknown(void)
{
	/* Unrecognized preset */
	TEST_ASSERT_EQUAL_UINT8(MODULATION_UNKNOWN,
		flipper_subghz_preset_to_modulation("SomeUnknownPreset"));
}

void test_preset_null(void)
{
	TEST_ASSERT_EQUAL_UINT8(MODULATION_UNKNOWN,
		flipper_subghz_preset_to_modulation(NULL));
}

void test_preset_empty(void)
{
	TEST_ASSERT_EQUAL_UINT8(MODULATION_UNKNOWN,
		flipper_subghz_preset_to_modulation(""));
}

/* ===================================================================
 * flipper_subghz_freq_to_band — frequency to SI4463 band mapping
 *
 * Correct band mapping is essential for loading the right radio config.
 * A wrong band means the radio may not transmit or may use the wrong
 * antenna path.
 * =================================================================== */

void test_freq_to_band_300mhz(void)
{
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_300,
		flipper_subghz_freq_to_band(300000000));
}

void test_freq_to_band_310mhz(void)
{
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_310,
		flipper_subghz_freq_to_band(310000000));
}

void test_freq_to_band_315mhz(void)
{
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_315,
		flipper_subghz_freq_to_band(315000000));
}

void test_freq_to_band_345mhz(void)
{
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_345,
		flipper_subghz_freq_to_band(345000000));
}

void test_freq_to_band_390mhz(void)
{
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_390,
		flipper_subghz_freq_to_band(390000000));
}

void test_freq_to_band_433mhz(void)
{
	/* 433 MHz exactly: freq_mhz = 433, which is <= 433 → BAND_433 */
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_433,
		flipper_subghz_freq_to_band(433000000));
}

void test_freq_to_band_433_92mhz(void)
{
	/* 433.92 MHz — the most common frequency for garage doors/remotes.
	 * freq_mhz = 433920000/1000000 = 433, which is <= 433 → BAND_433 */
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_433,
		flipper_subghz_freq_to_band(433920000));
}

void test_freq_to_band_868mhz(void)
{
	/* 868 MHz: freq_mhz = 868, which is > 500 → BAND_915 */
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_915,
		flipper_subghz_freq_to_band(868000000));
}

void test_freq_to_band_915mhz(void)
{
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_915,
		flipper_subghz_freq_to_band(915000000));
}

void test_freq_to_band_boundary_305(void)
{
	/* 305 MHz: freq_mhz=305, <= 305 → BAND_300 (boundary) */
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_300,
		flipper_subghz_freq_to_band(305000000));
}

void test_freq_to_band_boundary_306(void)
{
	/* 306 MHz: freq_mhz=306, > 305 but <= 312 → BAND_310 */
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_310,
		flipper_subghz_freq_to_band(306000000));
}

void test_freq_to_band_330mhz(void)
{
	/* 330 MHz: freq_mhz=330, > 320 but <= 358 → BAND_345
	 * 330 MHz is a common Asian gate remote frequency. */
	TEST_ASSERT_EQUAL_UINT8(SUB_GHZ_BAND_345,
		flipper_subghz_freq_to_band(330000000));
}

/* ===================================================================
 * flipper_subghz_is_m1_native_header — M1 native .sgh file detection
 *
 * Bug context (GitHub issue "Emulate sgh failure"):
 *   Files saved by C3.12 (fw 0.8.x) and SiN360 (fw 0.9.x) in M1 native
 *   .sgh format could not be selected in the Saved scene — the scene popped
 *   back to the menu instead of showing the action menu (Emulate/Info/
 *   Rename/Delete).
 *
 *   Root cause: flipper_subghz_load() only accepted Flipper .sub format
 *   versions "1" and "2".  M1 native .sgh files use the firmware version
 *   as the Version: field (e.g. "0.8", "0.9"), so the version check failed
 *   and flipper_subghz_load() returned false.  open_saved_browser() treated
 *   false as "load failed" and popped the scene.
 *
 *   Fix: save the Filetype: value before reading the Version: line, then
 *   detect "M1 SubGHz" in the filetype to route to the new M1-native
 *   parsers (m1sgh_parse_raw / m1sgh_parse_packet).
 *
 * These tests exercise flipper_subghz_is_m1_native_header(), the pure-logic
 * helper that was extracted from the fixed code path for testability.
 * All test_m1_* assertions below would have failed (returned false/true
 * respectively) before the fix.
 * =================================================================== */

void test_m1_native_noise_v09(void)
{
	/* Hapax / SiN360 fw 0.9.x RAW recording — must be detected as M1 native */
	TEST_ASSERT_TRUE(
		flipper_subghz_is_m1_native_header("M1 SubGHz NOISE", "0.9"));
}

void test_m1_native_noise_v08(void)
{
	/* C3.12 fw 0.8.x RAW recording — must be detected as M1 native */
	TEST_ASSERT_TRUE(
		flipper_subghz_is_m1_native_header("M1 SubGHz NOISE", "0.8"));
}

void test_m1_native_packet_v08(void)
{
	/* M1 native PACKET file (legacy) — must be detected as M1 native */
	TEST_ASSERT_TRUE(
		flipper_subghz_is_m1_native_header("M1 SubGHz PACKET", "0.8"));
}

void test_m1_native_packet_v09(void)
{
	TEST_ASSERT_TRUE(
		flipper_subghz_is_m1_native_header("M1 SubGHz PACKET", "0.9"));
}

void test_flipper_raw_not_m1(void)
{
	/* Flipper RAW .sub file (version 1) — must NOT be detected as M1 native */
	TEST_ASSERT_FALSE(
		flipper_subghz_is_m1_native_header("Flipper SubGhz RAW File", "1"));
}

void test_flipper_key_not_m1(void)
{
	/* Flipper Key .sub file (version 2) — must NOT be detected as M1 native */
	TEST_ASSERT_FALSE(
		flipper_subghz_is_m1_native_header("Flipper SubGhz Key File", "2"));
}

void test_flipper_raw_v2_not_m1(void)
{
	/* Flipper RAW .sub file (version 2) */
	TEST_ASSERT_FALSE(
		flipper_subghz_is_m1_native_header("Flipper SubGhz RAW File", "2"));
}

void test_m1_native_null_filetype(void)
{
	TEST_ASSERT_FALSE(flipper_subghz_is_m1_native_header(NULL, "0.9"));
}

void test_m1_native_null_version(void)
{
	TEST_ASSERT_FALSE(flipper_subghz_is_m1_native_header("M1 SubGHz NOISE", NULL));
}

void test_m1_native_both_null(void)
{
	TEST_ASSERT_FALSE(flipper_subghz_is_m1_native_header(NULL, NULL));
}

void test_m1_native_unknown_filetype(void)
{
	/* Unknown format — must return false */
	TEST_ASSERT_FALSE(flipper_subghz_is_m1_native_header("SomeOtherFormat", "0.9"));
}

/* ===================================================================
 * flipper_subghz_load() — is_m1_native flag and file parsing
 *
 * These tests write temporary files to /tmp and exercise the full
 * flipper_subghz_load() path, which requires the stdio-backed ff.h stub.
 *
 * Bug context (fixed in this PR):
 *   C3.12 and SiN360 .sgh NOISE files caused "Memory error" (error 5)
 *   when Emulate was chosen in the Saved scene because they were always
 *   routed through sub_ghz_replay_flipper_file(), which wrote a temp file
 *   and then tried to parse it via sub_ghz_raw_samples_init().  The fix is
 *   to set is_m1_native = true during flipper_subghz_load() and use
 *   sub_ghz_replay_datafile() (direct path, no temp file) for these files.
 * =================================================================== */

/* Helper: write a string to a temp file */
static void write_tmp(const char *path, const char *content)
{
	FILE *f = fopen(path, "w");
	if (f) { fputs(content, f); fclose(f); }
}

void test_load_m1_native_noise_sets_flag(void)
{
	/* C3.12 / SiN360 style M1 native NOISE file with CRLF line endings */
	const char *path = "/tmp/test_m1_noise.sgh";
	write_tmp(path,
	    "Filetype: M1 SubGHz NOISE\r\n"
	    "Version: 0.9\r\n"
	    "Frequency: 433920000\r\n"
	    "Modulation: OOK\r\n"
	    "Data: 100 200 300 400\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_TRUE(sig.is_m1_native);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_TYPE_RAW, sig.type);
	TEST_ASSERT_EQUAL_UINT32(433920000UL, sig.frequency);
	TEST_ASSERT_EQUAL_UINT16(4, sig.raw_count); /* 4 unsigned values loaded */

	remove(path);
}

void test_load_m1_native_noise_lf_only(void)
{
	/* C3.12-style file with LF-only line endings (as produced on Linux).
	 * flipper_subghz_load() must parse this correctly (the stdio ff_read_line
	 * path handles LF-only; the sub_ghz_raw_samples_init CRLF fix handles
	 * the streaming engine path). */
	const char *path = "/tmp/test_m1_noise_lf.sgh";
	write_tmp(path,
	    "Filetype: M1 SubGHz NOISE\n"
	    "Version: 0.8\n"
	    "Frequency: 315000000\n"
	    "Modulation: OOK\n"
	    "Data: 500 600 700 800 900\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_TRUE(sig.is_m1_native);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_TYPE_RAW, sig.type);
	TEST_ASSERT_EQUAL_UINT32(315000000UL, sig.frequency);
	TEST_ASSERT_EQUAL_UINT16(5, sig.raw_count);

	remove(path);
}

void test_load_m1_native_noise_long_data_line(void)
{
	/* Regression test for issue #262: C3.12/SiN360 .sgh files with very long
	 * Data: lines (typically 2000+ chars) caused "Memory error" when Emulate
	 * was chosen because the file was routed through sub_ghz_replay_flipper_file()
	 * instead of sub_ghz_replay_datafile().
	 *
	 * FF_LINE_BUF_LEN (512) causes ff_read_line() to truncate long lines, so
	 * flipper_subghz_load() only parses ~90 samples from the first chunk.
	 * This is acceptable: raw_count > 0 still ensures is_raw_file = true, which
	 * triggers the DIRECT replay path that streams the full original file without
	 * truncation.  The key assertions are is_m1_native and raw_count > 0. */
	const char *path = "/tmp/test_c3_long_line.sgh";
	FILE *f = fopen(path, "wb"); /* binary: \r\n written literally */
	TEST_ASSERT_NOT_NULL(f);
	fputs("Filetype: M1 SubGHz NOISE\r\n", f);
	fputs("Version: 0.8\r\n", f);
	fputs("Frequency: 433920000\r\n", f);
	fputs("Modulation: OOK\r\n", f);
	/* Write 150 values on one Data: line — line is ~616 chars, well over
	 * FF_LINE_BUF_LEN (512), matching the C3.12 per-line sample density. */
	fputs("Data:", f);
	for (int i = 0; i < 150; i++)
		fprintf(f, " %d", 100 + (i % 50));
	fputs("\r\n", f);
	fclose(f);

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_TRUE(sig.is_m1_native);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_TYPE_RAW, sig.type);
	TEST_ASSERT_EQUAL_UINT32(433920000UL, sig.frequency);
	/* At least some samples must be parsed from the truncated first read
	 * so open_saved_browser() sets is_raw_file = true. */
	TEST_ASSERT_TRUE(sig.raw_count > 0);

	/* The emulate path for this file must be DIRECT — bypass conversion */
	bool is_raw = (sig.type == FLIPPER_SUBGHZ_TYPE_RAW);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_EMULATE_DIRECT,
	    flipper_subghz_emulate_path(is_raw, sig.is_m1_native));

	remove(path);
}

void test_load_flipper_raw_not_m1_native(void)
{
	/* Flipper .sub RAW file — must NOT set is_m1_native */
	const char *path = "/tmp/test_flipper_raw.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz RAW File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: RAW\r\n"
	    "RAW_Data: 100 -200 300 -400\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_FALSE(sig.is_m1_native);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_TYPE_RAW, sig.type);
	TEST_ASSERT_EQUAL_UINT32(433920000UL, sig.frequency);

	remove(path);
}

static void assert_raw_preset_roundtrip(const char *preset,
                                        uint8_t expected_mod,
                                        int16_t expected_idx)
{
    const char *path = "/tmp/test_flipper_profile.sub";
    char content[512];
    snprintf(content, sizeof(content),
        "Filetype: Flipper SubGhz RAW File\r\n"
        "Version: 1\r\n"
        "Frequency: 433920000\r\n"
        "Preset: %s\r\n"
        "Protocol: RAW\r\n"
        "RAW_Data: 100 -200 300 -400\r\n", preset);
    write_tmp(path, content);

    flipper_subghz_signal_t sig;
    memset(&sig, 0, sizeof(sig));
    TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
    TEST_ASSERT_EQUAL_STRING(preset, sig.preset);
    TEST_ASSERT_EQUAL_UINT8(expected_mod,
        flipper_subghz_preset_to_modulation(preset));
    TEST_ASSERT_EQUAL_INT16(expected_idx,
        subghz_modem_profile_find_flipper(preset));
    const SubGhzModemProfile *profile = subghz_modem_profile_get(expected_idx);
    TEST_ASSERT_NOT_NULL(profile);
    TEST_ASSERT_EQUAL_UINT8(expected_mod, profile->mod);
    remove(path);
}

void test_gfsk_raw_preset_roundtrip(void)
{
    assert_raw_preset_roundtrip("FuriHalSubGhzPresetGFSK9_99KbAsync", 3, 6);
}

void test_msk_raw_preset_roundtrip(void)
{
    assert_raw_preset_roundtrip("FuriHalSubGhzPresetMSK99_97KbAsync", 4, 5);
}

void test_repeat_field_load_and_save_roundtrip(void)
{
	const char *source = "/tmp/test_repeat_source.sgh";
	const char *flipper = "/tmp/test_repeat_flipper.sub";
	const char *native = "/tmp/test_repeat_native.sgh";
	flipper_subghz_signal_t sig;

	write_tmp(source,
	    "Filetype: M1 SubGHz PACKET\r\n"
	    "Version: 0.9\r\n"
	    "Frequency: 433920000\r\n"
	    "Modulation: OOK\r\n"
	    "Protocol: Princeton\r\n"
	    "Bits: 24\r\n"
	    "Payload: 0x000000000052A12E\r\n"
	    "BT: 400\r\n"
	    "Repeat: 7\r\n");
	TEST_ASSERT_TRUE(flipper_subghz_load(source, &sig));
	TEST_ASSERT_EQUAL_UINT32(7, sig.repeat);
	TEST_ASSERT_TRUE(flipper_subghz_save(flipper, &sig));

	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(flipper, &sig));
	TEST_ASSERT_EQUAL_UINT32(7, sig.repeat);
	TEST_ASSERT_TRUE(flipper_subghz_save_m1native(native, &sig));
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(native, &sig));
	TEST_ASSERT_EQUAL_UINT32(7, sig.repeat);

	remove(source);
	remove(flipper);
	remove(native);
}

void test_load_flipper_key_packet_fields(void)
{
	/* Flipper Key .sub file — PACKET round-trip: key, bits, TE must survive */
	const char *path = "/tmp/test_flipper_key.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: Princeton\r\n"
	    "Bit: 24\r\n"
	    "Key: 00 00 00 00 00 52 A1 2E\r\n"
	    "TE: 400\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_FALSE(sig.is_m1_native);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_TYPE_PARSED, sig.type);
	TEST_ASSERT_EQUAL_UINT32(433920000UL, sig.frequency);
	TEST_ASSERT_EQUAL_UINT32(24, sig.bit_count);
	TEST_ASSERT_EQUAL_UINT32(400, sig.te);
	TEST_ASSERT_EQUAL_UINT64(0x52A12EULL, sig.key);

	remove(path);
}

void test_load_m1_native_packet_not_noise(void)
{
	/* M1 native PACKET file — is_m1_native true, but is NOT a NOISE file.
	 * The dispatch in the saved scene must not use sub_ghz_replay_datafile()
	 * for PACKET files (the key encoder path handles them). */
	const char *path = "/tmp/test_m1_packet.sgh";
	write_tmp(path,
	    "Filetype: M1 SubGHz PACKET\r\n"
	    "Version: 0.9\r\n"
	    "Frequency: 433920000\r\n"
	    "Modulation: OOK\r\n"
	    "Protocol: Princeton\r\n"
	    "Bits: 24\r\n"
	    "Payload: 0x000000000052A12E\r\n"
	    "BT: 400\r\n"
	    "IT: 0\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_TRUE(sig.is_m1_native);            /* is native */
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_TYPE_PARSED, sig.type); /* but NOT RAW */
	TEST_ASSERT_EQUAL_UINT32(433920000UL, sig.frequency);
	TEST_ASSERT_EQUAL_UINT32(24, sig.bit_count);
	TEST_ASSERT_EQUAL_UINT32(400, sig.te);

	remove(path);
}

/* ===================================================================
 * Issue #248 regression — corrupted Payload field (fw 0.9.0.122 bug)
 *
 * The save routine in fw 0.9.0.122 used a broken printf format that
 * produced "Payload: 0x000000000000000lX" instead of a real hex key.
 * strtoull stops at 'l' → key=0.  The loader must return true (frequency
 * is present) and set key=0 rather than crashing or returning false.
 *
 * Both files from issue #248 were Princeton signals:
 *  - 330.00 MHz  (Asia/APAC gate remote band)
 *  - 433.92 MHz  (global ISM gate remote band)
 *
 * The third test ("valid_key") shows what a correctly-saved 330 MHz
 * Princeton file looks like after the format bug was fixed, and validates
 * the end-to-end load path for that frequency.
 * =================================================================== */

void test_issue248_corrupted_payload_330mhz(void)
{
	/* Exact content from the 330 MHz .sgh file attached to issue #248.
	 * "Payload: 0x000000000000000lX" is the literal string written by
	 * the buggy fw 0.9.0.122 saver. */
	const char *path = "/tmp/test_issue248_330.sgh";
	write_tmp(path,
	    "Filetype: M1 SubGHz PACKET\r\n"
	    "Version: 0.9\r\n"
	    "Frequency: 330000000\r\n"
	    "Modulation: OOK\r\n"
	    "Protocol: Princeton\r\n"
	    "Bits: 24\r\n"
	    "Payload: 0x000000000000000lX\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	/* File is structurally valid (frequency present) — must not return false */
	TEST_ASSERT_TRUE(ok);
	/* Frequency must be preserved exactly (330 MHz = Asia/APAC gate band) */
	TEST_ASSERT_EQUAL_UINT32(330000000UL, sig.frequency);
	/* Protocol and bit-count must be parsed even though payload is corrupt */
	TEST_ASSERT_EQUAL_STRING("Princeton", sig.protocol);
	TEST_ASSERT_EQUAL_UINT32(24, sig.bit_count);
	/* strtoull stops at 'l' → key resolves to 0 */
	TEST_ASSERT_EQUAL_UINT64(0ULL, sig.key);
	/* File is M1 native format */
	TEST_ASSERT_TRUE(sig.is_m1_native);

	remove(path);
}

void test_issue248_corrupted_payload_433mhz(void)
{
	/* Same corrupted format, but from the 433.92 MHz file in issue #248. */
	const char *path = "/tmp/test_issue248_433.sgh";
	write_tmp(path,
	    "Filetype: M1 SubGHz PACKET\r\n"
	    "Version: 0.9\r\n"
	    "Frequency: 433920000\r\n"
	    "Modulation: OOK\r\n"
	    "Protocol: Princeton\r\n"
	    "Bits: 24\r\n"
	    "Payload: 0x000000000000000lX\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_EQUAL_UINT32(433920000UL, sig.frequency);
	TEST_ASSERT_EQUAL_STRING("Princeton", sig.protocol);
	TEST_ASSERT_EQUAL_UINT32(24, sig.bit_count);
	TEST_ASSERT_EQUAL_UINT64(0ULL, sig.key);
	TEST_ASSERT_TRUE(sig.is_m1_native);

	remove(path);
}

void test_load_330mhz_princeton_valid_key(void)
{
	/* Correctly-formed 330 MHz Princeton PACKET file — what the issue #248
	 * files would look like if re-captured and saved with the fixed firmware
	 * (which uses "0x%016llX").  Validates the full load path for the
	 * Asia/APAC gate-remote frequency. */
	const char *path = "/tmp/test_330mhz_valid.sgh";
	write_tmp(path,
	    "Filetype: M1 SubGHz PACKET\r\n"
	    "Version: 0.9\r\n"
	    "Frequency: 330000000\r\n"
	    "Modulation: OOK\r\n"
	    "Protocol: Princeton\r\n"
	    "Bits: 24\r\n"
	    "Payload: 0x000000000052A12E\r\n"
	    "BT: 370\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_EQUAL_UINT32(330000000UL, sig.frequency);
	TEST_ASSERT_EQUAL_STRING("Princeton", sig.protocol);
	TEST_ASSERT_EQUAL_UINT32(24, sig.bit_count);
	TEST_ASSERT_EQUAL_UINT64(0x52A12EULL, sig.key);
	TEST_ASSERT_EQUAL_UINT32(370, sig.te);
	TEST_ASSERT_TRUE(sig.is_m1_native);

	remove(path);
}

/* ===================================================================
 * flipper_subghz_probe() — lightweight header probe
 *
 * Verifies that probe() extracts is_m1_native, is_noise, frequency, and
 * modulation without loading any Data: samples.
 * =================================================================== */

void test_probe_m1_native_noise(void)
{
	const char *path = "/tmp/test_probe_noise.sgh";
	write_tmp(path,
	    "Filetype: M1 SubGHz NOISE\r\n"
	    "Version: 0.9\r\n"
	    "Frequency: 433920000\r\n"
	    "Modulation: OOK\r\n"
	    "Data: 100 200 300\r\n");

	flipper_subghz_probe_t probe;
	bool ok = flipper_subghz_probe(path, &probe);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_TRUE(probe.is_m1_native);
	TEST_ASSERT_TRUE(probe.is_noise);
	TEST_ASSERT_EQUAL_UINT32(433920000UL, probe.frequency);
	TEST_ASSERT_EQUAL_UINT8(MODULATION_OOK, probe.modulation);

	remove(path);
}

void test_probe_flipper_raw_not_m1(void)
{
	const char *path = "/tmp/test_probe_flipper.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz RAW File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 868350000\r\n"
	    "Preset: FuriHalSubGhzPreset2FSKDev238Async\r\n"
	    "Protocol: RAW\r\n"
	    "RAW_Data: 100 -200\r\n");

	flipper_subghz_probe_t probe;
	bool ok = flipper_subghz_probe(path, &probe);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_FALSE(probe.is_m1_native);
	TEST_ASSERT_TRUE(probe.is_noise); /* Flipper RAW = noise */
	TEST_ASSERT_EQUAL_UINT32(868350000UL, probe.frequency);
	TEST_ASSERT_EQUAL_UINT8(MODULATION_FSK, probe.modulation);

	remove(path);
}

void test_probe_nonexistent_file(void)
{
	flipper_subghz_probe_t probe;
	bool ok = flipper_subghz_probe("/tmp/does_not_exist_xyz.sgh", &probe);
	TEST_ASSERT_FALSE(ok);
}

/* ===================================================================
 * flipper_subghz_emulate_path() — dispatch gate for the Emulate action
 *
 * This is the most important test suite in this file.  It directly
 * asserts the contract that prevents the "Memory error" regression:
 *
 *   An M1 native .sgh NOISE file MUST use FLIPPER_SUBGHZ_EMULATE_DIRECT
 *   (sub_ghz_replay_datafile) and MUST NOT use FLIPPER_SUBGHZ_EMULATE_CONVERT
 *   (sub_ghz_replay_flipper_file).
 *
 * The dispatch logic lives in flipper_subghz_emulate_path(), an inline
 * pure function in flipper_subghz.h.  Both the Saved scene and the Playlist
 * scene call it, so a single test suite covers both callers.
 *
 * WHY EXTRACT THE DISPATCH FUNCTION?
 *   The actual dispatch in m1_subghz_scene_saved.c::handle_action() cannot
 *   be called in a host test (it requires the display, queues, and radio).
 *   Encoding the decision as a named pure function decouples the policy
 *   (which files bypass conversion) from the mechanism (which function to
 *   call), making the policy testable in isolation.  This is the preferred
 *   pattern for all routing/dispatch decisions that would otherwise be buried
 *   inside hardware-coupled code.
 *
 * REGRESSION GUARD:
 *   If anyone removes is_m1_native from flipper_subghz_signal_t, stops
 *   setting it in flipper_subghz_load(), or changes the dispatch condition
 *   in flipper_subghz_emulate_path(), THESE TESTS WILL FAIL — providing
 *   immediate, deterministic feedback before any hardware is involved.
 * =================================================================== */

void test_emulate_path_sgh_noise_is_direct(void)
{
	/* Core regression test: an M1 native .sgh NOISE file loaded from disk
	 * MUST produce DIRECT replay, bypassing sub_ghz_replay_flipper_file().
	 * This is the exact condition that previously caused "Memory error". */
	const char *path = "/tmp/test_emulate_dispatch.sgh";
	write_tmp(path,
	    "Filetype: M1 SubGHz NOISE\r\n"
	    "Version: 0.9\r\n"
	    "Frequency: 433920000\r\n"
	    "Modulation: OOK\r\n"
	    "Data: 100 200 300 400\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));

	bool is_raw = (sig.type == FLIPPER_SUBGHZ_TYPE_RAW);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_EMULATE_DIRECT,
	    flipper_subghz_emulate_path(is_raw, sig.is_m1_native));

	remove(path);
}

void test_emulate_path_flipper_sub_raw_is_convert(void)
{
	/* A Flipper .sub RAW file must use the CONVERT path — it needs sign-strip
	 * conversion to remove negative values before the streaming engine can
	 * process it.  Bypassing conversion for these files would produce garbage. */
	const char *path = "/tmp/test_emulate_dispatch.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz RAW File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: RAW\r\n"
	    "RAW_Data: 100 -200 300 -400\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));

	bool is_raw = (sig.type == FLIPPER_SUBGHZ_TYPE_RAW);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_EMULATE_CONVERT,
	    flipper_subghz_emulate_path(is_raw, sig.is_m1_native));

	remove(path);
}

void test_emulate_path_native_packet_is_convert(void)
{
	/* An M1 native PACKET file — is_m1_native is true, but the type is
	 * PARSED (not RAW), so it must use the CONVERT path which invokes the
	 * key encoder.  Direct replay only applies to NOISE recordings. */
	const char *path = "/tmp/test_emulate_dispatch_packet.sgh";
	write_tmp(path,
	    "Filetype: M1 SubGHz PACKET\r\n"
	    "Version: 0.9\r\n"
	    "Frequency: 433920000\r\n"
	    "Modulation: OOK\r\n"
	    "Protocol: Princeton\r\n"
	    "Bits: 24\r\n"
	    "Payload: 0x000000000052A12E\r\n"
	    "BT: 400\r\n"
	    "IT: 0\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));

	bool is_raw = (sig.type == FLIPPER_SUBGHZ_TYPE_RAW);
	TEST_ASSERT_FALSE_MESSAGE(is_raw, "PACKET file must not be typed as RAW");
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_EMULATE_CONVERT,
	    flipper_subghz_emulate_path(is_raw, sig.is_m1_native));

	remove(path);
}

void test_emulate_path_flipper_key_is_convert(void)
{
	/* Flipper Key .sub file → always CONVERT regardless of modulation */
	const char *path = "/tmp/test_emulate_dispatch_key.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: Princeton\r\n"
	    "Bit: 24\r\n"
	    "Key: 00 00 00 00 00 52 A1 2E\r\n"
	    "TE: 400\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));

	bool is_raw = (sig.type == FLIPPER_SUBGHZ_TYPE_RAW);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_EMULATE_CONVERT,
	    flipper_subghz_emulate_path(is_raw, sig.is_m1_native));

	remove(path);
}

/* Pure-logic variants — no file I/O, test the dispatch function directly.
 * These verify each branch of flipper_subghz_emulate_path() without
 * depending on the file loading stack at all. */

void test_emulate_path_direct_when_raw_and_native(void)
{
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_EMULATE_DIRECT,
	    flipper_subghz_emulate_path(true, true));
}

void test_emulate_path_convert_when_raw_not_native(void)
{
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_EMULATE_CONVERT,
	    flipper_subghz_emulate_path(true, false));
}

void test_emulate_path_convert_when_not_raw_native(void)
{
	/* PACKET + native → CONVERT (key encoder handles it) */
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_EMULATE_CONVERT,
	    flipper_subghz_emulate_path(false, true));
}

void test_emulate_path_convert_when_not_raw_not_native(void)
{
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_EMULATE_CONVERT,
	    flipper_subghz_emulate_path(false, false));
}

/* ===================================================================
 * Manufacture field load / save round-trip
 *
 * The SignalSettings save-back path (`subghz_signal_settings_apply_button`)
 * requires that:
 *   1. `flipper_subghz_load` parses the optional `Manufacture:` line into
 *      `signal.manufacture` (empty when not present).
 *   2. `flipper_subghz_save_key_with_manufacture` round-trips the field
 *      verbatim — re-loading the saved file yields the same Manufacture
 *      string.
 *   3. Loading a file with no Manufacture line yields an empty string
 *      (regression guard against accidental write of "(none)" or stale
 *      stack data).
 * =================================================================== */

void test_load_flipper_key_manufacture_field(void)
{
	const char *path = "/tmp/test_flipper_key_mfg.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: KeeLoq\r\n"
	    "Bit: 64\r\n"
	    "Key: 11 22 33 44 55 66 77 88\r\n"
	    "TE: 400\r\n"
	    "Manufacture: AN-Motors\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_TYPE_PARSED, sig.type);
	TEST_ASSERT_EQUAL_STRING("KeeLoq", sig.protocol);
	TEST_ASSERT_EQUAL_STRING("AN-Motors", sig.manufacture);

	remove(path);
}

void test_load_flipper_key_no_manufacture_empty(void)
{
	const char *path = "/tmp/test_flipper_key_no_mfg.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: Princeton\r\n"
	    "Bit: 24\r\n"
	    "Key: 00 00 00 00 00 52 A1 2E\r\n"
	    "TE: 400\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_EQUAL_STRING("", sig.manufacture);

	remove(path);
}

void test_save_key_with_manufacture_roundtrip(void)
{
	const char *path = "/tmp/test_save_key_mfg.sub";
	bool ok = flipper_subghz_save_key_with_manufacture(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "KeeLoq", 64, 0x1122334455667788ULL, 400,
	    "Came_Space");
	TEST_ASSERT_TRUE(ok);

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_TYPE_PARSED, sig.type);
	TEST_ASSERT_EQUAL_UINT32(433920000UL, sig.frequency);
	TEST_ASSERT_EQUAL_STRING("KeeLoq", sig.protocol);
	TEST_ASSERT_EQUAL_UINT32(64, sig.bit_count);
	TEST_ASSERT_EQUAL_UINT64(0x1122334455667788ULL, sig.key);
	TEST_ASSERT_EQUAL_UINT32(400, sig.te);
	TEST_ASSERT_EQUAL_STRING("Came_Space", sig.manufacture);

	remove(path);
}

void test_save_key_with_manufacture_null_writes_no_line(void)
{
	const char *path = "/tmp/test_save_key_null_mfg.sub";
	bool ok = flipper_subghz_save_key_with_manufacture(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "Princeton", 24, 0x52A12EULL, 400,
	    NULL);
	TEST_ASSERT_TRUE(ok);

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	/* No Manufacture: line in the file → field stays empty. */
	TEST_ASSERT_EQUAL_STRING("", sig.manufacture);

	remove(path);
}

/* ===================================================================
 * CounterMode field load / save round-trip
 *
 * Replay-policy override carried by KeeLoq-family .sub files:
 *   1. Missing `CounterMode:` line  → INCREMENT (default).
 *   2. `CounterMode: Static`        → STATIC.
 *   3. `CounterMode: Increment`     → INCREMENT (explicit).
 *   4. `CounterMode: Bogus`         → INCREMENT (defensive: unknown
 *                                     values must not silently flip the
 *                                     replay policy).
 *   5. flipper_subghz_save_key_full() with STATIC → file contains the
 *      line, round-trips back to STATIC on load.
 *   6. flipper_subghz_save_key_full() with INCREMENT → no `CounterMode:`
 *      line is written (default kept off-disk for forward compat).
 *   7. flipper_subghz_save_key_with_manufacture() never writes the line.
 * =================================================================== */

void test_load_flipper_key_counter_mode_missing_is_increment(void)
{
	const char *path = "/tmp/test_flipper_key_cm_missing.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: KeeLoq\r\n"
	    "Bit: 64\r\n"
	    "Key: 11 22 33 44 55 66 77 88\r\n"
	    "TE: 400\r\n"
	    "Manufacture: AN-Motors\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0xAA, sizeof(sig));  /* poison: prove load resets the field */
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT, sig.counter_mode);

	remove(path);
}

void test_load_flipper_key_counter_mode_static(void)
{
	const char *path = "/tmp/test_flipper_key_cm_static.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: KeeLoq\r\n"
	    "Bit: 64\r\n"
	    "Key: 11 22 33 44 55 66 77 88\r\n"
	    "TE: 400\r\n"
	    "Manufacture: AN-Motors\r\n"
	    "CounterMode: Static\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_COUNTER_MODE_STATIC, sig.counter_mode);
	/* Sanity: other fields still parsed correctly alongside CounterMode. */
	TEST_ASSERT_EQUAL_STRING("AN-Motors", sig.manufacture);
	TEST_ASSERT_EQUAL_UINT32(64, sig.bit_count);

	remove(path);
}

void test_load_flipper_key_counter_mode_increment_explicit(void)
{
	const char *path = "/tmp/test_flipper_key_cm_inc.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: KeeLoq\r\n"
	    "Bit: 64\r\n"
	    "Key: 11 22 33 44 55 66 77 88\r\n"
	    "TE: 400\r\n"
	    "Manufacture: AN-Motors\r\n"
	    "CounterMode: Increment\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT, sig.counter_mode);

	remove(path);
}

void test_load_flipper_key_counter_mode_invalid_is_increment(void)
{
	const char *path = "/tmp/test_flipper_key_cm_bogus.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: KeeLoq\r\n"
	    "Bit: 64\r\n"
	    "Key: 11 22 33 44 55 66 77 88\r\n"
	    "TE: 400\r\n"
	    "Manufacture: AN-Motors\r\n"
	    "CounterMode: Bogus\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT, sig.counter_mode);

	remove(path);
}

void test_save_key_full_static_roundtrip(void)
{
	const char *path = "/tmp/test_save_key_cm_static.sub";
	bool ok = flipper_subghz_save_key_full(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "KeeLoq", 64, 0x1122334455667788ULL, 400,
	    "Came_Space",
	    FLIPPER_SUBGHZ_COUNTER_MODE_STATIC);
	TEST_ASSERT_TRUE(ok);

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL_STRING("KeeLoq", sig.protocol);
	TEST_ASSERT_EQUAL_STRING("Came_Space", sig.manufacture);
	TEST_ASSERT_EQUAL_UINT64(0x1122334455667788ULL, sig.key);
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_COUNTER_MODE_STATIC, sig.counter_mode);

	remove(path);
}

void test_save_key_full_increment_writes_no_line(void)
{
	const char *path = "/tmp/test_save_key_cm_inc.sub";
	bool ok = flipper_subghz_save_key_full(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "KeeLoq", 64, 0x1122334455667788ULL, 400,
	    "Came_Space",
	    FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT);
	TEST_ASSERT_TRUE(ok);

	/* File should NOT contain a CounterMode: line — Increment is the
	 * implicit default and gets elided to keep existing saved files
	 * byte-identical. */
	FILE *f = fopen(path, "rb");
	TEST_ASSERT_NOT_NULL(f);
	char buf[1024];
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	buf[n] = '\0';
	fclose(f);
	TEST_ASSERT_NULL(strstr(buf, "CounterMode"));

	/* And of course load yields INCREMENT (the parser default). */
	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT, sig.counter_mode);

	remove(path);
}

void test_save_key_with_manufacture_never_writes_counter_mode(void)
{
	/* Contract: `save_key_with_manufacture` stays byte-stable and
	 * must never emit a CounterMode line. */
	const char *path = "/tmp/test_save_key_legacy_no_cm.sub";
	bool ok = flipper_subghz_save_key_with_manufacture(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "KeeLoq", 64, 0x1122334455667788ULL, 400,
	    "Came_Space");
	TEST_ASSERT_TRUE(ok);

	FILE *f = fopen(path, "rb");
	TEST_ASSERT_NOT_NULL(f);
	char buf[1024];
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	buf[n] = '\0';
	fclose(f);
	TEST_ASSERT_NULL(strstr(buf, "CounterMode"));

	remove(path);
}

/*
 * CounterMode preservation when re-saving from a loaded
 * signal struct (mimics what the SignalSettings scene's apply_button /
 * apply_counter helpers now do: read s_signal.counter_mode after
 * flipper_subghz_load() and feed it back to flipper_subghz_save_key_full()).
 *
 * Cases:
 *   1. STATIC file → load → resave with s_signal.counter_mode → still STATIC.
 *   2. INCREMENT file (no field) → load → resave with s_signal.counter_mode
 *      → still INCREMENT, file contains no CounterMode: line.
 *
 * Guards against a regression where the scene wrappers reverted to the
 * legacy save_key_with_manufacture() helper and silently reset a Static
 * file to Increment on any Button/Counter edit.
 */

void test_resave_static_via_save_key_full_preserves_mode(void)
{
	const char *path = "/tmp/test_resave_static_preserve.sub";

	/* Write a STATIC file. */
	bool ok = flipper_subghz_save_key_full(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "KeeLoq", 64, 0xDEADBEEFCAFEBABEULL, 400,
	    "Came_Space",
	    FLIPPER_SUBGHZ_COUNTER_MODE_STATIC);
	TEST_ASSERT_TRUE(ok);

	/* Load it, then re-save using the loaded struct's counter_mode —
	 * exactly what the SignalSettings scene's apply_button now does. */
	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_COUNTER_MODE_STATIC, sig.counter_mode);

	/* Simulate an edit that mutates the key but preserves all other
	 * metadata (the scene's Button-substitute → reassemble path). */
	ok = flipper_subghz_save_key_full(
	    path, sig.frequency, sig.preset, sig.protocol,
	    sig.bit_count, 0x1111222233334444ULL, sig.te,
	    sig.manufacture, sig.counter_mode);
	TEST_ASSERT_TRUE(ok);

	/* Verify CounterMode survived the resave. */
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_COUNTER_MODE_STATIC, sig.counter_mode);
	TEST_ASSERT_EQUAL_UINT64(0x1111222233334444ULL, sig.key);
	TEST_ASSERT_EQUAL_STRING("Came_Space", sig.manufacture);

	remove(path);
}

void test_resave_increment_via_save_key_full_omits_field(void)
{
	const char *path = "/tmp/test_resave_increment_preserve.sub";

	/* Write a default-INCREMENT file via the legacy helper (the most
	 * common legacy state on disk: no CounterMode: line). */
	bool ok = flipper_subghz_save_key_with_manufacture(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "KeeLoq", 64, 0xDEADBEEFCAFEBABEULL, 400,
	    "Came_Space");
	TEST_ASSERT_TRUE(ok);

	/* Load and round-trip via save_key_full with the loaded mode. */
	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_COUNTER_MODE_INCREMENT, sig.counter_mode);

	ok = flipper_subghz_save_key_full(
	    path, sig.frequency, sig.preset, sig.protocol,
	    sig.bit_count, 0x1111222233334444ULL, sig.te,
	    sig.manufacture, sig.counter_mode);
	TEST_ASSERT_TRUE(ok);

	/* Saved file must still omit the CounterMode line (Increment is
	 * elided as the default) — keeps saved files byte-identical to
	 * legacy output. */
	FILE *f = fopen(path, "rb");
	TEST_ASSERT_NOT_NULL(f);
	char buf[1024];
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	buf[n] = '\0';
	fclose(f);
	TEST_ASSERT_NULL(strstr(buf, "CounterMode"));

	remove(path);
}

/* ===================================================================
 * Runner
 * =================================================================== */

/* ===================================================================
 * Key_2 field load / save round-trip (PSA brute-force captures)
 *
 * ProtoPirate PSA captures carry a 16-bit second key word in `Key_2:` —
 * required to seed the TEA brute-force search.  The parser must populate
 * key_2/has_key_2, absent fields must leave has_key_2 false, and
 * flipper_subghz_save_key_with_key2() must round-trip the field.
 * =================================================================== */

void test_load_flipper_key_psa_key2_field(void)
{
	const char *path = "/tmp/test_psa_key2.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: PSA\r\n"
	    "Bit: 80\r\n"
	    "Key: 12 3A 44 55 66 77 88 99\r\n"
	    "Key_2: B1 AA\r\n"
	    "TE: 250\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_EQUAL_STRING("PSA", sig.protocol);
	TEST_ASSERT_EQUAL_UINT64(0x123A445566778899ULL, sig.key);
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX16(0xB1AAu, sig.key_2);

	remove(path);
}

void test_load_flipper_key_psa_padded_key2_field(void)
{
	const char *path = "/tmp/test_psa_padded_key2.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: PSA\r\n"
	    "Bit: 80\r\n"
	    "Key: 12 3A 44 55 66 77 88 99\r\n"
	    "Key_2: 00 00 00 00 00 00 B1 AA\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX16(0xB1AAu, sig.key_2);

	remove(path);
}

void test_load_psa_type_rejects_direct_xor_for_tea_search(void)
{
	const char *path = "/tmp/test_psa_direct_type.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: PSA\r\n"
	    "Bit: 80\r\n"
	    "Key: 12 3A 44 55 66 77 88 99\r\n"
	    "Key_2: 00 00 00 00 00 00 B1 AA\r\n"
	    "Type: 0x23\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_TRUE(sig.has_protocol_type);
	TEST_ASSERT_EQUAL_UINT32(0x23u, sig.protocol_type);
	TEST_ASSERT_FALSE(flipper_subghz_psa_is_tea_candidate(
	    sig.has_key_2, sig.has_protocol_type, sig.protocol_type));
	TEST_ASSERT_TRUE(flipper_subghz_psa_is_tea_candidate(true, false, 0u));
	TEST_ASSERT_TRUE(flipper_subghz_psa_is_tea_candidate(true, true, 0x36u));

	remove(path);
}

void test_load_flipper_key_rejects_truncated_key2_field(void)
{
	const char *path = "/tmp/test_psa_truncated_key2.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: PSA\r\n"
	    "Bit: 80\r\n"
	    "Key: 12 3A 44 55 66 77 88 99\r\n"
	    "Key_2: B1\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_FALSE(sig.has_key_2);

	remove(path);
}

void test_load_flipper_key_without_key2_clears_flag(void)
{
	const char *path = "/tmp/test_no_key2.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: Princeton\r\n"
	    "Bit: 24\r\n"
	    "Key: 00 00 00 00 00 52 A1 2E\r\n"
	    "TE: 400\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_FALSE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX16(0u, sig.key_2);

	remove(path);
}

void test_save_key_with_key2_roundtrip(void)
{
	const char *path = "/tmp/test_save_key2.sub";
	bool ok = flipper_subghz_save_key_with_key2(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "PSA", 80, 0x123A445566778899ULL, 0xB1AAu, 2u, 250);
	TEST_ASSERT_TRUE(ok);

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL_STRING("PSA", sig.protocol);
	TEST_ASSERT_EQUAL_UINT32(80, sig.bit_count);
	TEST_ASSERT_EQUAL_UINT64(0x123A445566778899ULL, sig.key);
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX32(0xB1AAu, sig.key_2);
	TEST_ASSERT_EQUAL_UINT32(250, sig.te);

	remove(path);
}

void test_load_flipper_key_renault_key2_8byte_field(void)
{
	/* ProtoPirate writes Renault V1 Key_2 as 8 hex bytes; the frame tail
	 * lives in the low 3. */
	const char *path = "/tmp/test_renault_key2.sub";
	write_tmp(path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 433920000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: Renault V1\r\n"
	    "Bit: 88\r\n"
	    "Key: 11 22 33 44 55 66 77 88\r\n"
	    "Key_2: 00 00 00 00 00 99 AA 55\r\n"
	    "TE: 125\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	bool ok = flipper_subghz_load(path, &sig);

	TEST_ASSERT_TRUE(ok);
	TEST_ASSERT_EQUAL_STRING("Renault V1", sig.protocol);
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX32(0x99AA55u, sig.key_2);

	remove(path);
}

void test_save_key_with_key2_three_bytes_roundtrip(void)
{
	const char *path = "/tmp/test_save_key2_3b.sub";
	bool ok = flipper_subghz_save_key_with_key2(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "Renault V1", 104, 0x123456781A8CDEADULL, 0xBEEF42u, 3u, 125);
	TEST_ASSERT_TRUE(ok);

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX32(0xBEEF42u, sig.key_2);

	remove(path);
}

void test_save_key_plain_writes_no_key2_line(void)
{
	const char *path = "/tmp/test_save_plain_no_key2.sub";
	bool ok = flipper_subghz_save_key(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "Princeton", 24, 0x52A12EULL, 400);
	TEST_ASSERT_TRUE(ok);

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_FALSE(sig.has_key_2);

	remove(path);
}

void test_save_m1native_key_with_key2_roundtrip(void)
{
	const char *path = "/tmp/test_save_native_key2.sgh";
	TEST_ASSERT_TRUE(flipper_subghz_save_m1native_key_with_key2(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    "PSA", 80, 0x123A445566778899ULL, 0xB1AAu, 2u, 250));

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_TRUE(sig.is_m1_native);
	TEST_ASSERT_EQUAL_STRING("PSA", sig.protocol);
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX16(0xB1AAu, sig.key_2);

	remove(path);
}

static void read_tmp(const char *path, char *buf, size_t cap);

void test_cardin_s508_data_roundtrip(void)
{
	const char *path = "/tmp/test_cardin_s508.sub";
	const flipper_subghz_key_capture_t capture = {
		.frequency = 868350000,
		.preset = "FuriHalSubGhzPreset2FSKDev12kAsync",
		.protocol = "Cardin S508",
		.bit_count = 128,
		.key = 0x0123456789ABCDEFULL,
		.key_2 = 0xFEDCBA9876543210ULL,
		.key_2_len = 8,
	};
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, false, &capture));
	char text[640];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text,
	    "Key: FE DC BA 98 76 54 32 10"));
	TEST_ASSERT_NOT_NULL(strstr(text,
	    "Data: 01 23 45 67 89 AB CD EF"));

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL_STRING("Cardin S508", sig.protocol);
	TEST_ASSERT_EQUAL_HEX64(capture.key_2, sig.key);
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX64(capture.key, sig.key_2);
	remove(path);
}

void test_belkorn_data_roundtrip(void)
{
	const char *path = "/tmp/test_belkorn.sub";
	const flipper_subghz_key_capture_t capture = {
		.frequency = 433920000,
		.preset = "FuriHalSubGhzPresetOok650Async",
		.protocol = "BelKorn",
		.bit_count = 118,
		.key = 0x801123456789ABCDULL,
		.key_2 = 0x00123456789ABCDEULL,
		.key_2_len = 8,
		.serial = 0x12345678,
		.button = 4,
		.counter = 0x1234,
	};
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, false, &capture));
	char text[640];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text,
	    "Key: 80 11 23 45 67 89 AB CD"));
	TEST_ASSERT_NOT_NULL(strstr(text,
	    "Data: 00 12 34 56 78 9A BC DE"));
	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL_STRING("BelKorn", sig.protocol);
	TEST_ASSERT_EQUAL_HEX64(capture.key, sig.key);
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX64(capture.key_2, sig.key_2);
	TEST_ASSERT_EQUAL_UINT32(capture.counter, sig.counter);
	remove(path);
}

/* ===================================================================
 * PSA brute-force recovered-capture write-back
 * =================================================================== */

/* Helper: read a whole small text file into buf (NUL-terminated). */
static void read_tmp(const char *path, char *buf, size_t cap)
{
	FILE *f = fopen(path, "r");
	size_t n = 0;
	if (f)
	{
		n = fread(buf, 1, cap - 1, f);
		fclose(f);
	}
	buf[n] = '\0';
}

void test_save_vag_key_capture_preserves_native_fields(void)
{
	const char *path = "/tmp/test_vag_capture_native.sgh";
	const flipper_subghz_key_capture_t capture = {
		.frequency = 434420000,
		.preset = "FuriHalSubGhzPresetOok650Async",
		.protocol = "VAG",
		.bit_count = 96,
		.key = 0xC0AABBCCDDEEFF00ULL,
		.key_2 = 0x4E2Au,
		.te = 300,
		.serial = 0x12345678u,
		.button = 2u,
		.counter = 0x005634u,
		.type = 1u,
	};
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, true, &capture));

	char text[640];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Filetype: M1 SubGHz PACKET"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key_2: 4E 2A"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 305419896"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 2"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 22068"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Type: 1"));

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_TRUE(sig.is_m1_native);
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX16(0x4E2Au, sig.key_2);

	remove(path);
}

void test_save_key_capture_reports_close_failure(void)
{
	const char *path = "/tmp/test_capture_close_failure.sub";
	const flipper_subghz_key_capture_t capture = {
		.frequency = 433920000,
		.protocol = "Ford V1",
		.bit_count = 64,
		.key = 1,
	};

	ff_stub_close_result = FR_DISK_ERR;
	const bool saved = flipper_subghz_save_key_capture(path, false, &capture);
	ff_stub_close_result = FR_OK;
	TEST_ASSERT_FALSE(saved);
	remove(path);
}

void test_save_kia_v6_key_capture_preserves_native_fields(void)
{
	const char *path = "/tmp/test_kia_v6_capture_native.sgh";
	const flipper_subghz_key_capture_t capture = {
		.frequency = 433920000,
		.preset = "FuriHalSubGhzPresetOok650Async",
		.protocol = "Kia V6",
		.bit_count = 144,
		.key = 0x123456003CF089ULL,
		.te = 200,
		.button = 2u,
		.fx = 0x34u,
	};
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, true, &capture));

	char text[640];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Filetype: M1 SubGHz PACKET"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Kia V6"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 2"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Fx: 52"));

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_TRUE(sig.is_m1_native);
	TEST_ASSERT_EQUAL_STRING("Kia V6", sig.protocol);

	remove(path);
}

void test_save_decoded_key_capture_preserves_identity_fields(void)
{
	const char *path = "/tmp/test_decoded_capture.sub";
	const flipper_subghz_key_capture_t capture = {
		.frequency = 433920000,
		.preset = "FuriHalSubGhzPresetOok650Async",
		.protocol = "Renault V1",
		.bit_count = 104,
		.key = 0x123A445566778899ULL,
		.key_2 = 0xA1B2C3,
		.key_2_len = 3,
		.te = 250,
		.serial = 0x12345678,
		.button = 2,
		.counter = 0x4321,
	};
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, false, &capture));

	char text[768];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key_2: A1 B2 C3"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 305419896"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 2"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 17185"));
	remove(path);
}

void test_save_fiat_v2_capture_preserves_raw_frame(void)
{
	const char *path = "/tmp/test_fiat_v2_capture.sub";
	const flipper_subghz_key_capture_t capture = {
		.frequency = 433920000,
		.preset = "FuriHalSubGhzPresetOok650Async",
		.protocol = "Fiat V2",
		.bit_count = 112,
		.key = 0x00011234567800C0ULL,
		.key_2 = 0x9ABCDEF01234ULL,
		.key_2_len = 6,
		.te = 210,
		.serial = 0x12345678,
		.button = 3,
		.counter = 0x2345,
		.raw_len = 14,
	};
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, false, &capture));

	char text[768];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 305419896"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 3"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 9029"));
	TEST_ASSERT_NOT_NULL(strstr(text,
	    "Raw: 00 01 12 34 56 78 00 C0 9A BC DE F0 12 34"));

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL_UINT8(14, sig.raw_len);
	TEST_ASSERT_EQUAL_HEX64(0x00011234567800C0ULL, sig.key);
	TEST_ASSERT_EQUAL_HEX64(0x9ABCDEF01234ULL, sig.key_2);
	TEST_ASSERT_EQUAL_HEX32(0x12345678, sig.serial);
	TEST_ASSERT_EQUAL_UINT32(3, sig.button);
	TEST_ASSERT_EQUAL_HEX32(0x2345, sig.counter);
	remove(path);
}

void test_save_kia_v6_flipper_derives_identity_fields(void)
{
	const char *path = "/tmp/test_kia_v6_capture.sub";
	const flipper_subghz_key_capture_t capture = {
		.frequency = 433920000,
		.preset = "FuriHalSubGhzPresetOok650Async",
		.protocol = "Kia V6",
		.bit_count = 144,
		.key = 0x123456003CF089ULL,
		.te = 200,
		.button = 2,
		.fx = 0x34,
	};
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, false, &capture));

	char text[768];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 1193046"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 2"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 3993737"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Fx: 52"));
	remove(path);
}

static uint16_t test_ford_v1_crc16(uint64_t key1, uint64_t key2)
{
	uint8_t raw[15] = {0};
	uint16_t remainder = 0;
	for (uint8_t i = 0; i < 7; i++)
		raw[i] = (uint8_t)(key1 >> (48u - i * 8u));
	for (uint8_t i = 0; i < 8; i++)
		raw[7u + i] = (uint8_t)(key2 >> (56u - i * 8u));
	for (uint8_t byte = 3; byte < 15; byte++)
	{
		remainder ^= (uint16_t)raw[byte] << 8;
		for (uint8_t bit = 0; bit < 8; bit++)
			remainder = (remainder & 0x8000u)
			                ? (uint16_t)((remainder << 1) ^ 0x1021u)
			                : (uint16_t)(remainder << 1);
	}
	return remainder;
}

void test_save_ford_v1_capture_preserves_aux_fields(void)
{
	const uint64_t key1 = 0x12085678ULL;
	const uint64_t key2 = 0x2204663010263000ULL;
	const uint16_t crc = test_ford_v1_crc16(key1, key2);
	const flipper_subghz_key_capture_t capture = {
		.frequency = 433920000,
		.preset = "FuriHalSubGhzPresetOok650Async",
		.protocol = "Ford V1",
		.bit_count = 136,
		.key = key1,
		.key_2 = key2,
		.key_2_len = 8,
		.te = 65,
		.serial = 0x12345678,
		.button = 2,
		.counter = 0x1234,
	};
	char expected[64];
	snprintf(expected, sizeof(expected), "Key_3: 00 00 %02X %02X",
	         (unsigned int)(crc >> 8), (unsigned int)(crc & 0xFFu));

	const char *path = "/tmp/test_ford_v1_capture.sub";
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, false, &capture));
	char text[1024];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key_2: 22 04 66 30 10 26 30 00"));
	TEST_ASSERT_NOT_NULL(strstr(text, expected));

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_UINT64(key2, sig.key_2);
	remove(path);

	path = "/tmp/test_ford_v1_capture.sgh";
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, true, &capture));
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key_2: 22 04 66 30 10 26 30 00"));
	TEST_ASSERT_NOT_NULL(strstr(text, expected));
	remove(path);
}

void test_save_ford_v2_capture_preserves_tail_fields(void)
{
	const flipper_subghz_key_capture_t capture = {
		.frequency = 433920000,
		.preset = "FuriHalSubGhzPresetOok650Async",
		.protocol = "Ford V2",
		.bit_count = 104,
		.key = 0x7FA7123456781109ULL,
		.key_2 = 0x1A5A5A5A5AULL,
		.key_2_len = 5,
		.te = 200,
		.serial = 0x12345678,
		.button = 0x11,
		.counter = 0x1234,
	};

	const char *path = "/tmp/test_ford_v2_capture.sub";
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, false, &capture));
	char text[1024];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Tail31: 1515870810"));
	TEST_ASSERT_NOT_NULL(strstr(text, "TailRaw: 1A 5A 5A 5A 5A"));
	remove(path);

	path = "/tmp/test_ford_v2_capture.sgh";
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, true, &capture));
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Tail31: 1515870810"));
	TEST_ASSERT_NOT_NULL(strstr(text, "TailRaw: 1A 5A 5A 5A 5A"));
	remove(path);
}

void test_save_ford_v3_capture_preserves_raw_fields(void)
{
	const flipper_subghz_key_capture_t capture = {
		.frequency = 434250000,
		.preset = "FuriHalSubGhzPreset2FSKDev476Async",
		.protocol = "Ford V3",
		.bit_count = 104,
		.key = 0xFF12345678800711ULL,
		.key_2 = 0x2211223344ULL,
		.te = 240,
		.serial = 0x12345678,
		.button = 0x07,
		.counter = 0x1122,
		.raw_len = 13,
		.variant = 1,
	};

	const char *path = "/tmp/test_ford_v3_capture.sub";
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, false, &capture));
	char text[1024];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text,
	    "Raw: FF 12 34 56 78 80 07 11 22 11 22 33 44"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Variant: 1"));

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL_UINT8(13, sig.raw_len);
	TEST_ASSERT_EQUAL_UINT8(1, sig.variant);
	TEST_ASSERT_EQUAL_UINT64(capture.key, sig.key);
	TEST_ASSERT_EQUAL_UINT64(capture.key_2, sig.key_2);
	remove(path);

	path = "/tmp/test_ford_v3_capture.sgh";
	TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, true, &capture));
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text,
	    "Raw: FF 12 34 56 78 80 07 11 22 11 22 33 44"));
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL_UINT8(13, sig.raw_len);
	TEST_ASSERT_EQUAL_UINT64(capture.key_2, sig.key_2);
	remove(path);
}

void test_load_vag_legacy_key2_field_aliases(void)
{
	const char *flipper_path = "/tmp/test_vag_legacy_key2.sub";
	write_tmp(flipper_path,
	    "Filetype: Flipper SubGhz Key File\r\n"
	    "Version: 1\r\n"
	    "Frequency: 434420000\r\n"
	    "Preset: FuriHalSubGhzPresetOok650Async\r\n"
	    "Protocol: VAG\r\n"
	    "Bit: 96\r\n"
	    "Key: C0 AA BB CC DD EE FF 00\r\n"
	    "Key2: 4E 2A\r\n");

	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(flipper_path, &sig));
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX16(0x4E2Au, sig.key_2);
	remove(flipper_path);

	const char *native_path = "/tmp/test_vag_legacy_key2.sgh";
	write_tmp(native_path,
	    "Filetype: M1 SubGHz PACKET\r\n"
	    "Version: 0.9\r\n"
	    "Frequency: 434420000\r\n"
	    "Modulation: OOK\r\n"
	    "Protocol: VAG\r\n"
	    "Bits: 96\r\n"
	    "Payload: 0xC0AABBCCDDEEFF00\r\n"
	    "Key2: 4E 2A\r\n");
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(native_path, &sig));
	TEST_ASSERT_TRUE(sig.is_m1_native);
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX16(0x4E2Au, sig.key_2);
	remove(native_path);
}

void test_save_psa_recovered_writes_all_fields(void)
{
	const char *path = "/tmp/test_psa_recovered.sub";
	subghz_psa_bf_result_t r = {
		.serial    = 0x051309u,
		.seed      = 0x051309u,
		.counter   = 0x086F0u,
		.candidate = 0x23ABCD01u,
		.crc       = 0x42u,
		.button    = 1u,
		.type      = 0x36u,
	};

	bool ok = flipper_subghz_save_psa_recovered(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    80, 0x123A445566778899ULL, 0xB1AAu, 250, &r);
	TEST_ASSERT_TRUE(ok);

	char text[640];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: PSA"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Bit: 80"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key: 12 3A 44 55 66 77 88 99"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key_2: B1 AA"));
	TEST_ASSERT_NOT_NULL(strstr(text, "TE: 250"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 332553"));
	TEST_ASSERT_NULL(strstr(text, "Serial: 05 13 09"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 1"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 34544"));    /* 0x86F0 */
	TEST_ASSERT_NOT_NULL(strstr(text, "Type: 54"));     /* 0x36 */
	TEST_ASSERT_NOT_NULL(strstr(text, "CRC: 66"));      /* 0x42 */
	TEST_ASSERT_NOT_NULL(strstr(text, "Seed: 332553"));
	TEST_ASSERT_NULL(strstr(text, "Seed: 05 13 09"));

	/* The recovered file re-parses as a valid PSA capture with Key_2. */
	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL_STRING("PSA", sig.protocol);
	TEST_ASSERT_EQUAL_UINT64(0x123A445566778899ULL, sig.key);
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX16(0xB1AAu, sig.key_2);
	TEST_ASSERT_TRUE(sig.has_protocol_type);
	TEST_ASSERT_EQUAL_UINT32(0x36u, sig.protocol_type);
	TEST_ASSERT_TRUE(flipper_subghz_psa_is_tea_candidate(
	    sig.has_key_2, sig.has_protocol_type, sig.protocol_type));

	remove(path);
}

void test_save_psa_recovered_rejects_null(void)
{
	subghz_psa_bf_result_t r = {0};
	TEST_ASSERT_FALSE(flipper_subghz_save_psa_recovered(
	    NULL, 433920000, "FuriHalSubGhzPresetOok650Async",
	    80, 0x123A445566778899ULL, 0xB1AAu, 250, &r));
	TEST_ASSERT_FALSE(flipper_subghz_save_psa_recovered(
	    "/tmp/test_psa_recovered_null.sub", 433920000,
	    "FuriHalSubGhzPresetOok650Async", 80, 0x123A445566778899ULL,
	    0xB1AAu, 250, NULL));
}

/* ===================================================================
 * Renault V1 Hitag2 brute-force recovered-capture write-back
 * =================================================================== */

void test_save_renault_v1_recovered_writes_all_fields(void)
{
	/* Frame: serial 0x12345678, btn 1, cnt10 0x2A3, hop from bytes below.
	 * raw = 12 34 56 78 1A 8C DE AD BE EF <xor8=BC> */
	const uint64_t key = 0x123456781A8CDEADULL;
	const uint32_t key_2 = 0xBEEFBCu;
	const uint32_t seed = 0x12345678u;

	const char *path = "/tmp/test_renault_recovered.sub";
	bool ok = flipper_subghz_save_renault_v1_recovered(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    104, key, key_2, 125, seed);
	TEST_ASSERT_TRUE(ok);

	char text[768];
	char expect[48];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Renault V1"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key: 12 34 56 78 1A 8C DE AD"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key_2: BE EF BC"));
	TEST_ASSERT_NOT_NULL(strstr(text, "TE: 125"));
	snprintf(expect, sizeof(expect), "Serial: %lu", 0x12345678UL);
	TEST_ASSERT_NOT_NULL(strstr(text, expect));
	TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 1"));
	/* Cnt = counter_from_seed(0x12345678) = 0x6341 */
	snprintf(expect, sizeof(expect), "Cnt: %lu", 0x6341UL);
	TEST_ASSERT_NOT_NULL(strstr(text, expect));
	/* hop = (0x8C&3)<<30 | DE<<22 | AD<<14 | BE<<6 | EF>>2 */
	snprintf(expect, sizeof(expect), "Hop: %lu",
	         (unsigned long)((0xDEUL << 22) | (0xADUL << 14) |
	                         (0xBEUL << 6) | (0xEFUL >> 2)));
	TEST_ASSERT_NOT_NULL(strstr(text, expect));
	TEST_ASSERT_NOT_NULL(strstr(text, "Seed: 12 34 56 78"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Recovered: 01"));

	/* The recovered file re-parses with Key and 3-byte Key_2 intact. */
	flipper_subghz_signal_t sig;
	memset(&sig, 0, sizeof(sig));
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL_STRING("Renault V1", sig.protocol);
	TEST_ASSERT_EQUAL_UINT64(key, sig.key);
	TEST_ASSERT_TRUE(sig.has_key_2);
	TEST_ASSERT_EQUAL_HEX32(key_2, sig.key_2);

	remove(path);
}

void test_save_renault_v1_recovered_rejects_null(void)
{
	TEST_ASSERT_FALSE(flipper_subghz_save_renault_v1_recovered(
	    NULL, 433920000, "FuriHalSubGhzPresetOok650Async",
	    104, 0x123456781A8CDEADULL, 0xBEEFBCu, 125, 0x12345678u));
}

void test_save_kia_v6_writes_tx_fields(void)
{
	const char *path = "/tmp/test_kia_v6.sub";
	bool ok = flipper_subghz_save_kia_v6(
	    path, 433920000, "FuriHalSubGhzPresetOok650Async",
	    144, 0x123456003CF089ULL, 200, 2u, 0x34u);
	TEST_ASSERT_TRUE(ok);

	char text[512];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Kia V6"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Bit: 144"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key: 00 12 34 56 00 3C F0 89"));
	TEST_ASSERT_NOT_NULL(strstr(text, "TE: 200"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 2"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Fx: 52"));   /* 0x34 */

	remove(path);
}

void test_save_vag_writes_tx_fields(void)
{
	const char *path = "/tmp/test_vag.sub";
	bool ok = flipper_subghz_save_vag(
	    path, 434420000, "FuriHalSubGhzPresetOok650Async",
	    96, 0xC0AABBCCDDEEFF00ULL, 0x4E2Au, 300,
	    0x12345678u, 2u, 0x005634u, 1u);
	TEST_ASSERT_TRUE(ok);

	char text[640];
	read_tmp(path, text, sizeof(text));
	TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: VAG"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Bit: 96"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key: C0 AA BB CC DD EE FF 00"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Key_2: 4E 2A"));
	TEST_ASSERT_NOT_NULL(strstr(text, "TE: 300"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 305419896"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 2"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 22068"));
	TEST_ASSERT_NOT_NULL(strstr(text, "Type: 1"));

	remove(path);
}

void test_multiword_capture_widths_roundtrip(void)
{
    const struct {
        uint16_t protocol;
        const char *name;
        uint8_t width;
    } cases[] = {
        {ALUTECH_AT4N, "Alutech AT-4N", 1},
        {JAROLIFT, "Jarolift", 8},
        {BENINCA_ARC, "Beninca ARC", 8},
        {HORMANN_BISECUR, "Hormann BiSecur", 8},
        {SECURITY_PLUS_20, "Security+ 2.0", 8},
        {ELERO, "Elero", 8},
        {SOMFY_IOHC, "Somfy-IOHC", 8},
        {ROJAFLEX, "RojaFlex-Remote", 8},
        {MICROCHIP_HCS361, "Microchip-HCS361", 1},
        {MICROCHIP_HCS362, "Microchip-HCS362", 1},
        {RENAULT_ONE_BUTTON, "Renault 1-Button", 1},
        {KIA_MOBIS, "Kia Mobis", 1},
        {KIA_DENSO, "Kia Denso", 6},
        {KIA_FORTE, "Kia Forte", 3},
        {GM_RFA, "GM RFA", 3},
        {SUBARU_V2, "Subaru V2", 8},
        {ISUZU_ROLLING, "Isuzu Rolling", 1},
        {MITSUBISHI_V0, "Mitsubishi V0", 4},
        {CHEVROLET_V0, "Chevrolet V0", 4},
        {BMW, "BMW", 8},
        {HONDA_V5, "Honda V5", 8},
        {HONDA_KR5V2X1X, "Honda-KR5V2X1X", 7},
        {OPEL_MOKKA, "Opel-Mokka", 3},
        {SIEMENS_5WY72XX, "Siemens-5WY72XX", 4},
        {MERCEDES_V0, "Mercedes V0", 6},
        {OPEL_V1, "Opel V1", 4},
        {GM, "GM", 6},
        {MERCEDES_V1, "Mercedes V1", 8},
        {NIDEC_RKE, "Nidec RKE", 2},
        {RENAULT_V2, "Renault V2", 3},
        {MITSUBISHI_V1, "Mitsubishi V1", 6},
        {LEXUS_UX, "Lexus UX", 8},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
        TEST_ASSERT_EQUAL_UINT8(cases[i].width,
            subghz_capture_key2_len(cases[i].protocol, 0x12345678));
        SubGHz_Dec_Info_t info = {
            .protocol = cases[i].protocol, .key = 0x0123456789ABCDEFULL,
            .key2 = 0xFEDCBA9876543210ULL, .bit_len = 72, .te = 400,
            .serial_number = 0x12345678, .rolling_code = 0x1234, .button_id = 2,
        };
        flipper_subghz_key_capture_t capture;
        subghz_saved_capture_from_info(&info, 433920000, cases[i].name, &capture);
        const char *path = i & 1 ? "/tmp/test_aux_capture.sgh" : "/tmp/test_aux_capture.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, i & 1, &capture));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_TRUE(loaded.has_key_2);
        uint64_t mask = cases[i].protocol == RENAULT_V2 ? 0x3FFFFu
            : cases[i].protocol == MITSUBISHI_V1 ? 0x3FFFFFFFFFFULL
            : cases[i].width == 8 ? UINT64_MAX
            : (1ULL << (cases[i].width * 8u)) - 1u;
        TEST_ASSERT_EQUAL_HEX64(info.key2 & mask, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX64(info.key, loaded.key);
        remove(path);
    }
}

void test_bmw_fzv_nissan_v0_file_roundtrip(void)
{
    const struct {
        uint16_t protocol;
        const char *name;
        uint64_t key;
    } cases[] = {
        {BMW_FZV, "BMW FZV", 0x30341026DDF240AFULL},
        {NISSAN_V0, "Nissan V0", 0xC6ABCDEF01230955ULL},
    };
    for (uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        SubGHz_Dec_Info_t info = {
            .protocol = cases[i].protocol, .key = cases[i].key,
            .bit_len = 64, .te = 500, .serial_number = i == 0 ? 0x40 : 0,
        };
        flipper_subghz_key_capture_t capture;
        subghz_saved_capture_from_info(&info, 433920000, cases[i].name, &capture);
        const char *path = i == 0 ? "/tmp/test_diff_replay.sub" : "/tmp/test_diff_replay.sgh";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, i != 0, &capture));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING(cases[i].name, loaded.protocol);
        TEST_ASSERT_EQUAL_UINT16(64, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(cases[i].key, loaded.key);
        TEST_ASSERT_EQUAL_UINT32(500, loaded.te);
        remove(path);
    }
}

void test_lexus_v0_raw_frame_roundtrip(void)
{
    static const uint8_t raw[28] = {
        0x80, 0x00, 0x00, 0x01,
        0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6, 0x07, 0x18, 0x29, 0x3A,
        0x4B, 0x5C, 0x6D, 0x7E, 0x8F, 0x90, 0x01, 0x12, 0x23, 0x34,
        0x13, 0x57, 0x9B, 0xDF,
    };
    SubGHz_Dec_Info_t info = {
        .protocol = LEXUS_V0, .key = 0xA1B2C3D4E5F60718ULL,
        .bit_len = 224, .te = 350, .serial_number = 0x13579BDF,
        .capture_frame_len = 28,
    };
    memcpy(info.capture_frame, raw, sizeof(raw));
    for (uint8_t native = 0; native < 2u; native++) {
        flipper_subghz_key_capture_t capture;
        subghz_saved_capture_from_info(&info, 433920000, "Lexus V0", &capture);
        TEST_ASSERT_EQUAL_UINT8(28, capture.raw_len);
        TEST_ASSERT_NOT_NULL(capture.raw_tail);
        uint8_t packed[40];
        TEST_ASSERT_EQUAL_UINT8(28, subghz_capture_raw_bytes(&info, packed));
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, packed, sizeof(raw));
        const char *path = native ? "/tmp/test_lexus_v0.sgh" : "/tmp/test_lexus_v0.sub";
        const char *second = native ? "/tmp/test_lexus_v0_second.sgh" :
                                      "/tmp/test_lexus_v0_second.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Lexus V0", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT16(224, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(info.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(info.serial_number, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(28, loaded.raw_len);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, loaded.raw_tail, sizeof(raw));
        TEST_ASSERT_TRUE(native ? flipper_subghz_save_m1native(second, &loaded) :
                                  flipper_subghz_save(second, &loaded));
        flipper_subghz_signal_t reloaded;
        memset(&reloaded, 0, sizeof(reloaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(second, &reloaded));
        TEST_ASSERT_EQUAL_UINT8(28, reloaded.raw_len);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, reloaded.raw_tail, sizeof(raw));
        remove(path);
        remove(second);
    }
    info.capture_frame_len = 0;
    flipper_subghz_key_capture_t legacy;
    subghz_saved_capture_from_info(&info, 433920000, "Lexus V0", &legacy);
    TEST_ASSERT_FALSE(flipper_subghz_save_key_capture("/tmp/test_lexus_v0_legacy.sub",
                                                       false, &legacy));
}

void test_honda_v2_v3_file_roundtrip(void)
{
    static const uint8_t raw[15] = {
        0x6A, 0x3D, 0xAB, 0xCD, 0x8C, 0x82,
        1, 2, 3, 4, 5, 6, 7, 8, 0x55,
    };
    for (uint8_t variant = 0; variant < 2u; variant++) {
        SubGHz_Dec_Info_t info = {
            .protocol = HONDA_V2_V3,
            .key = variant == 0 ? 0x1234562ADEADBEEFULL : 0xABCD8C3D55000000ULL,
            .key2 = variant == 0 ? 0x10000417EULL : 0x0102030405060708ULL,
            .bit_len = variant == 0 ? 148 : 120,
            .te = variant == 0 ? 96 : 250,
            .serial_number = variant == 0 ? 0x123456 : 0xABCD,
            .rolling_code = variant == 0 ? 0x2A : 0x3D >> 2,
            .button_id = variant == 0 ? 0x40 : 0x8C,
        };
        if (variant != 0) {
            info.capture_frame_len = sizeof(raw);
            memcpy(info.capture_frame, raw, sizeof(raw));
            uint8_t packed[40];
            TEST_ASSERT_EQUAL_UINT8(15, subghz_capture_raw_bytes(&info, packed));
            TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, packed, sizeof(raw));
        }
        for (uint8_t native = 0; native < 2u; native++) {
            flipper_subghz_key_capture_t capture;
            subghz_saved_capture_from_info(&info, 433920000, "HondaV2&V3", &capture);
            TEST_ASSERT_EQUAL_UINT8(variant == 0 ? 5 : 8, capture.key_2_len);
            TEST_ASSERT_EQUAL_UINT8(variant == 0 ? 0 : 15, capture.raw_len);
            const char *path = native ? "/tmp/test_honda_v2_v3.sgh" :
                                        "/tmp/test_honda_v2_v3.sub";
            TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
            flipper_subghz_signal_t loaded;
            memset(&loaded, 0, sizeof(loaded));
            TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
            TEST_ASSERT_EQUAL_STRING("HondaV2&V3", loaded.protocol);
            TEST_ASSERT_EQUAL_UINT16(info.bit_len, loaded.bit_count);
            TEST_ASSERT_EQUAL_HEX64(info.key, loaded.key);
            TEST_ASSERT_EQUAL_HEX64(info.key2, loaded.key_2);
            TEST_ASSERT_EQUAL_HEX32(info.serial_number, loaded.serial);
            TEST_ASSERT_EQUAL_HEX32(info.rolling_code, loaded.counter);
            TEST_ASSERT_EQUAL_UINT8(info.button_id, loaded.button);
            if (variant != 0) {
                TEST_ASSERT_EQUAL_UINT8(15, loaded.raw_len);
                TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, loaded.raw_tail, sizeof(raw));
                const char *second = native ? "/tmp/test_honda_v3_second.sgh" :
                                              "/tmp/test_honda_v3_second.sub";
                TEST_ASSERT_TRUE(native ? flipper_subghz_save_m1native(second, &loaded) :
                                          flipper_subghz_save(second, &loaded));
                flipper_subghz_signal_t reloaded;
                memset(&reloaded, 0, sizeof(reloaded));
                TEST_ASSERT_TRUE(flipper_subghz_load(second, &reloaded));
                TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, reloaded.raw_tail, sizeof(raw));
                remove(second);
            }
            remove(path);
        }
    }
    SubGHz_Dec_Info_t legacy = {
        .protocol = HONDA_V2_V3, .key = 0xABCD8C3D55000000ULL,
        .key2 = 0x0102030405060708ULL, .bit_len = 120, .te = 250,
    };
    flipper_subghz_key_capture_t capture;
    subghz_saved_capture_from_info(&legacy, 433920000, "HondaV2&V3", &capture);
    TEST_ASSERT_FALSE(flipper_subghz_save_key_capture("/tmp/test_honda_v3_legacy.sub",
                                                       false, &capture));
}

void test_rojaflex_file_roundtrip(void)
{
    for (uint8_t variant = 0; variant < 2u; variant++) {
        SubGHz_Dec_Info_t info = {
            .protocol = ROJAFLEX, .key = 0x0123456789ABCDEFULL,
            .key2 = variant == 0 ? 0xA1ULL : 0xA1B2C3ULL,
            .bit_len = variant == 0 ? 72 : 88, .te = 100,
            .serial_number = 0x0123456, .button_id = 0x1A,
        };
        for (uint8_t native = 0; native < 2u; native++) {
            flipper_subghz_key_capture_t capture;
            subghz_saved_capture_from_info(&info, 433920000, "RojaFlex-Remote", &capture);
            const char *path = native ? "/tmp/test_rojaflex.sgh" : "/tmp/test_rojaflex.sub";
            TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
            flipper_subghz_signal_t loaded;
            memset(&loaded, 0, sizeof(loaded));
            TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
            TEST_ASSERT_EQUAL_STRING("RojaFlex-Remote", loaded.protocol);
            TEST_ASSERT_EQUAL_UINT16(info.bit_len, loaded.bit_count);
            TEST_ASSERT_EQUAL_HEX64(info.key, loaded.key);
            TEST_ASSERT_EQUAL_HEX64(info.key2, loaded.key_2);
            TEST_ASSERT_EQUAL_HEX32(info.serial_number, loaded.serial);
            TEST_ASSERT_EQUAL_UINT8(info.button_id, loaded.button);
            remove(path);
        }
    }
}

void test_elero_raw_frame_roundtrip(void)
{
    uint8_t raw[30];
    for (uint8_t i = 0; i < sizeof(raw); i++)
        raw[i] = (uint8_t)(i * 7u + 3u);
    SubGHz_Dec_Info_t info = {
        .protocol = ELERO, .key = 0x030A111C27323D48ULL,
        .key2 = 0x9DA4ABB2B9C0C7CEULL, .bit_len = 240, .te = 13,
        .serial_number = 0x123456, .rolling_code = 0x7A, .button_id = 0x20,
        .capture_frame_len = 30,
    };
    memcpy(info.capture_frame, raw, sizeof(raw));
    for (uint8_t native = 0; native < 2u; native++) {
        flipper_subghz_key_capture_t capture;
        subghz_saved_capture_from_info(&info, 869400000, "Elero", &capture);
        TEST_ASSERT_EQUAL_UINT8(30, capture.raw_len);
        TEST_ASSERT_NOT_NULL(capture.raw_tail);
        uint8_t packed[40];
        TEST_ASSERT_EQUAL_UINT8(30, subghz_capture_raw_bytes(&info, packed));
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, packed, sizeof(raw));
        const char *path = native ? "/tmp/test_elero.sgh" : "/tmp/test_elero.sub";
        const char *second = native ? "/tmp/test_elero_second.sgh" :
                                      "/tmp/test_elero_second.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Elero", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT16(240, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(info.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX64(info.key2, loaded.key_2);
        TEST_ASSERT_EQUAL_UINT8(30, loaded.raw_len);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, loaded.raw_tail, sizeof(raw));
        TEST_ASSERT_TRUE(native ? flipper_subghz_save_m1native(second, &loaded) :
                                  flipper_subghz_save(second, &loaded));
        flipper_subghz_signal_t reloaded;
        memset(&reloaded, 0, sizeof(reloaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(second, &reloaded));
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, reloaded.raw_tail, sizeof(raw));
        remove(path);
        remove(second);
    }
    info.capture_frame_len = 0;
    flipper_subghz_key_capture_t legacy;
    subghz_saved_capture_from_info(&info, 869400000, "Elero", &legacy);
    TEST_ASSERT_FALSE(flipper_subghz_save_key_capture("/tmp/test_elero_legacy.sub",
                                                       false, &legacy));
}

void test_somfy_iohc_raw_frame_roundtrip(void)
{
    uint8_t raw[19];
    for (uint8_t i = 0; i < sizeof(raw); i++)
        raw[i] = (uint8_t)(i * 9u + 1u);
    SubGHz_Dec_Info_t info = {
        .protocol = SOMFY_IOHC, .bit_len = 152, .te = 26,
        .serial_number = 0x123456, .rolling_code = 0x1234, .button_id = 0x61,
        .capture_frame_len = 19,
    };
    for (uint8_t i = 0; i < 8u; i++) {
        info.key = (info.key << 8) | raw[i];
        info.key2 = (info.key2 << 8) | raw[sizeof(raw) - 8u + i];
    }
    memcpy(info.capture_frame, raw, sizeof(raw));
    for (uint8_t native = 0; native < 2u; native++) {
        flipper_subghz_key_capture_t capture;
        subghz_saved_capture_from_info(&info, 868350000, "Somfy-IOHC", &capture);
        TEST_ASSERT_EQUAL_UINT8(19, capture.raw_len);
        TEST_ASSERT_NOT_NULL(capture.raw_tail);
        uint8_t packed[40];
        TEST_ASSERT_EQUAL_UINT8(19, subghz_capture_raw_bytes(&info, packed));
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, packed, sizeof(raw));
        const char *path = native ? "/tmp/test_somfy_iohc.sgh" : "/tmp/test_somfy_iohc.sub";
        const char *second = native ? "/tmp/test_somfy_iohc_second.sgh" :
                                      "/tmp/test_somfy_iohc_second.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Somfy-IOHC", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT16(152, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(info.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX64(info.key2, loaded.key_2);
        TEST_ASSERT_EQUAL_UINT8(19, loaded.raw_len);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, loaded.raw_tail, sizeof(raw));
        TEST_ASSERT_TRUE(native ? flipper_subghz_save_m1native(second, &loaded) :
                                  flipper_subghz_save(second, &loaded));
        flipper_subghz_signal_t reloaded;
        memset(&reloaded, 0, sizeof(reloaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(second, &reloaded));
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, reloaded.raw_tail, sizeof(raw));
        remove(path);
        remove(second);
    }
    info.capture_frame_len = 0;
    flipper_subghz_key_capture_t legacy;
    subghz_saved_capture_from_info(&info, 868350000, "Somfy-IOHC", &legacy);
    TEST_ASSERT_FALSE(flipper_subghz_save_key_capture("/tmp/test_somfy_iohc_legacy.sub",
                                                       false, &legacy));
}

void test_opel_v0_v1_file_roundtrip(void)
{
    const struct {
        uint16_t protocol;
        const char *name;
        uint64_t key;
        uint64_t key2;
        uint16_t bits;
        uint32_t serial;
        uint32_t counter;
        uint8_t button;
    } cases[] = {
        {OPEL_V0, "Opel V0", 0x58664CEC6B7CC78BULL, 0x40000000, 66, 0, 0, 0},
        {OPEL_V1, "Opel V1", 0x127933CB45276D80ULL, 0x0559BD48, 93,
         0x4F2679, 0x6B5E, 0x73},
    };
    for (uint8_t i = 0; i < 2u; i++) {
        SubGHz_Dec_Info_t info = {
            .protocol = cases[i].protocol, .key = cases[i].key, .key2 = cases[i].key2,
            .bit_len = cases[i].bits, .te = i == 0 ? 830 : 120,
            .serial_number = cases[i].serial, .rolling_code = cases[i].counter,
            .button_id = cases[i].button,
        };
        for (uint8_t native = 0; native < 2u; native++) {
            flipper_subghz_key_capture_t capture;
            subghz_saved_capture_from_info(&info, 433920000, cases[i].name, &capture);
            TEST_ASSERT_EQUAL_UINT8(4, capture.key_2_len);
            const char *path = native ? "/tmp/test_opel.sgh" : "/tmp/test_opel.sub";
            TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
            flipper_subghz_signal_t loaded;
            memset(&loaded, 0, sizeof(loaded));
            TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
            TEST_ASSERT_EQUAL_STRING(cases[i].name, loaded.protocol);
            TEST_ASSERT_EQUAL_UINT16(cases[i].bits, loaded.bit_count);
            TEST_ASSERT_EQUAL_HEX64(cases[i].key, loaded.key);
            TEST_ASSERT_EQUAL_HEX64(cases[i].key2, loaded.key_2);
            TEST_ASSERT_EQUAL_HEX32(cases[i].serial, loaded.serial);
            TEST_ASSERT_EQUAL_HEX32(cases[i].counter, loaded.counter);
            TEST_ASSERT_EQUAL_UINT8(cases[i].button, loaded.button);
            remove(path);
        }
    }
}

void test_mic6sc2_variable_tail_roundtrip(void)
{
    const uint16_t widths[] = {48, 80, 88};
    for (uint8_t i = 0; i < sizeof(widths) / sizeof(widths[0]); i++) {
        SubGHz_Dec_Info_t info = {
            .protocol = MIC6SC2, .key = 0x0123456789ABCDEFULL,
            .key2 = 0xFEDCBA9876543210ULL, .bit_len = widths[i], .te = 250,
            .rolling_code = 0x1234, .button_id = 2,
        };
        flipper_subghz_key_capture_t capture;
        subghz_saved_capture_from_info(&info, 315100000, "MIC6SC2-CarRemote", &capture);
        const uint8_t expected = widths[i] > 64u ? (widths[i] - 64u + 7u) / 8u : 0u;
        TEST_ASSERT_EQUAL_UINT8(expected, capture.key_2_len);
        const char *path = i & 1 ? "/tmp/test_mic6sc2.sgh" : "/tmp/test_mic6sc2.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, i & 1, &capture));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_UINT16(widths[i], loaded.bit_count);
        const uint64_t mask = expected == 0u ? 0u : (1ULL << (expected * 8u)) - 1u;
        TEST_ASSERT_EQUAL_HEX64(info.key2 & mask, loaded.key_2);
        TEST_ASSERT_EQUAL_UINT8(expected != 0u, loaded.has_key_2);
        remove(path);
    }
}

static uint8_t honda_v5_test_crc(const uint8_t *data, uint8_t length,
                                 uint8_t poly, uint8_t initial, bool reflected)
{
    uint8_t crc = initial;
    for (uint8_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8u; bit++) {
            if (reflected)
                crc = (crc & 1u) ? (crc >> 1) ^ poly : crc >> 1;
            else
                crc = (crc & 0x80u) ? (crc << 1) ^ poly : crc << 1;
        }
    }
    return crc;
}

void test_honda_v5_file_roundtrips(void)
{
    uint8_t standard[17] = {0x6C, 0x0F, 0x62, 0x08,
                            0xB5, 0x3E, 0xFF, 0x72, 0x21, 0,
                            0x1C, 0x07, 0x5C, 0x48, 0x0D, 0x69, 0};
    standard[16] = honda_v5_test_crc(standard, 16, 0x2F, 3, false);
    uint8_t alternate[22] = {0x64, 0x28, 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC,
                             0xD1, 0xE2, 0xF3, 0x04, 0x15, 0x26, 0x37, 0x48,
                             0x59, 0x6A, 0x7B, 0x8C, 0, 0};
    alternate[20] = honda_v5_test_crc(alternate, 20, 0x4D, 0, true);
    for (uint8_t variant = 0; variant < 2u; variant++) {
        const uint8_t *raw = variant == 0u ? standard : alternate;
        const uint8_t bytes = variant == 0u ? 17u : 22u;
        uint64_t key = 0;
        uint64_t key2 = 0;
        for (uint8_t i = 0; i < 8u; i++) {
            key = (key << 8) | raw[i];
            key2 = (key2 << 8) | raw[8u + i];
        }
        flipper_subghz_key_capture_t capture = {
            .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
            .protocol = "Honda V5", .bit_count = variant == 0u ? 135u : 168u,
            .key = key, .key_2 = key2, .key_2_len = 8, .te = 63,
            .raw_len = variant == 0u ? 0u : 22u,
            .raw_tail = variant == 0u ? NULL : raw + 16,
        };
        for (uint8_t native = 0; native < 2u; native++) {
            const char *path = native ? "/tmp/test_honda_v5.sgh" : "/tmp/test_honda_v5.sub";
            TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
            char text[1024];
            read_tmp(path, text, sizeof(text));
            if (variant == 0u) {
                TEST_ASSERT_NULL(strstr(text, "Raw: "));
            } else {
                TEST_ASSERT_NOT_NULL(strstr(text,
                    "Raw: 64 28 12 34 56 78 9A BC D1 E2 F3 04 15 26 37 48"));
            }
            flipper_subghz_signal_t loaded;
            memset(&loaded, 0, sizeof(loaded));
            TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
            TEST_ASSERT_EQUAL_UINT16(capture.bit_count, loaded.bit_count);
            TEST_ASSERT_EQUAL_HEX64(key, loaded.key);
            TEST_ASSERT_EQUAL_HEX64(key2, loaded.key_2);
            TEST_ASSERT_EQUAL_UINT8(capture.raw_len, loaded.raw_len);
            if (variant != 0u)
                TEST_ASSERT_EQUAL_UINT8_ARRAY(raw + 16, loaded.raw_tail, 6u);
            if (native) {
                const char *resaved = "/tmp/test_honda_v5_resaved.sgh";
                TEST_ASSERT_TRUE(flipper_subghz_save_m1native(resaved, &loaded));
                remove(resaved);
            } else {
                const char *resaved = "/tmp/test_honda_v5_resaved.sub";
                TEST_ASSERT_TRUE(flipper_subghz_save(resaved, &loaded));
                remove(resaved);
            }
            remove(path);
        }
        if (variant != 0u) {
            SubGHz_Dec_Info_t info = {
                .protocol = HONDA_V5, .bit_len = 168, .key = key, .key2 = key2,
                .capture_frame_len = 6,
            };
            memcpy(info.capture_frame, raw + 16, 6u);
            uint8_t packed[22];
            TEST_ASSERT_EQUAL_UINT8(22, subghz_capture_raw_bytes(&info, packed));
            TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, packed, bytes);
            flipper_subghz_key_capture_t from_info;
            subghz_saved_capture_from_info(&info, 433920000, "Honda V5", &from_info);
            TEST_ASSERT_EQUAL_UINT8(22, from_info.raw_len);
            TEST_ASSERT_NOT_NULL(from_info.raw_tail);
        }
    }
}

void test_vw1_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "VW-1", .bit_count = 60,
        .key = 0x025AE2FE837CEF6CULL, .serial = 0x2AA93AC5,
        .button = 2, .te = 500,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_vw1.sgh" : "/tmp/test_vw1.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("VW-1", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(60, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        remove(path);
    }
}

void test_opel_rolling_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433889000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Opel Rolling", .bit_count = 60,
        .key = 0xA71597D768EF12BULL, .serial = 0x71597D,
        .button = 0x0A, .counter = 0x421, .te = 150,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_opel_rolling.sgh" : "/tmp/test_opel_rolling.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Opel Rolling", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(60, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(capture.counter, loaded.counter);
        remove(path);
    }
}

void test_renault_v4_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Renault/xHorse V4", .bit_count = 88,
        .key = 0x12AB34CDE55CB279ULL, .key_2 = 0x37718B, .key_2_len = 3,
        .serial = 0x12AB34CD, .button = 0x0E, .counter = 0x57, .te = 125,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_renault_v4.sgh" : "/tmp/test_renault_v4.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[900];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Renault/xHorse V4"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 313210061"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 14"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 87"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Data2: 3633547"));
        TEST_ASSERT_NOT_NULL(strstr(text,
            "Data: 12 AB 34 CD E5 5C B2 79 37 71 8B"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(capture.counter, loaded.counter);
        remove(path);
    }
}

void test_datsun_lada_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Datsun Lada", .bit_count = 88,
        .key = 0x12345678416A2A5CULL, .key_2 = 0xE7A210, .key_2_len = 3,
        .raw_len = 11, .serial = 0x12345678, .button = 0x40, .counter = 0x5A,
        .te = 250,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_datsun_lada.sgh" : "/tmp/test_datsun_lada.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[900];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Datsun Lada"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 305419896"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 64"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 90"));
        TEST_ASSERT_NOT_NULL(strstr(text,
            "Raw: 10 A2 E7 5C 2A 6A 41 78 56 34 12"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(capture.counter, loaded.counter);
        remove(path);
    }
    const char *path = "/tmp/test_datsun_lada_bad.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPreset2FSKDev476Async\nProtocol: Datsun Lada\nBit: 88\n"
        "Key: 12 34 56 78 41 6A 2A 5C\n"
        "Raw: 11 A2 E7 5C 2A 6A 41 78 56 34 12\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_renault_arf_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Renault V1 (ARF)", .bit_count = 82,
        .key = 0x560D8304EC7218DEULL, .key_2 = 0x10035352, .key_2_len = 4,
        .serial = 0x560D83, .button = 4, .counter = 0xEC, .te = 125,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_renault_arf.sgh" : "/tmp/test_renault_arf.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[900];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "Protocol: Renault V1 (ARF)" :
                                                   "Protocol: Renault V1\n"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Key2: 217938"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Preamble: 16"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Recovered: 00"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Renault V1 (ARF)", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(82, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(capture.counter, loaded.counter);
        remove(path);
    }
}

void test_suzuki_ts002_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Suzuki TS002", .bit_count = 72,
        .key = 0x1401ADE9987DE217ULL, .key_2 = 0xC6, .key_2_len = 1,
        .serial = 0xADE998, .button = 1, .counter = 0x106, .te = 257,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_suzuki_ts002.sgh" :
                                    "/tmp/test_suzuki_ts002.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[900];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Suzuki TS002"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Key_2: C6"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Suzuki TS002", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(72, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX64(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(1, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(0x106, loaded.counter);
        remove(path);
    }
    const char *path = "/tmp/test_suzuki_ts002_invalid.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: Suzuki TS002\nBit: 72\nKey: 14 01 AD E9 98 3D E2 17\n"
        "Key_2: C6\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_bmw_cas3_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "BMW CAS3", .bit_count = 70,
        .key = 0x3F3755BFFEF82E48ULL, .key_2 = 0x33, .key_2_len = 8,
        .serial = 0x3F3755BF, .te = 250,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_bmw_cas3.sgh" : "/tmp/test_bmw_cas3.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[900];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: BMW CAS3"));
        TEST_ASSERT_NOT_NULL(strstr(text,
            "Data: 00 00 00 00 00 00 00 33"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("BMW CAS3", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(70, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX64(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        remove(path);
    }
    const char *path = "/tmp/test_bmw_cas3_invalid.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: BMW CAS3\nBit: 70\nKey: 3F 37 55 BF FE F8 2E 48\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: BMW CAS3\nBit: 64\nKey: 3F 37 55 BF FE F8 2E 48\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
    TEST_ASSERT_FALSE(loaded.has_key_2);
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: BMW CAS3\nBit: 70\nKey: 3F 37 55 BF FE F8 2E\n"
        "Data: 00 00 00 00 00 00 00 33\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_audi_v3_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t cases[] = {
        {
            .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
            .protocol = "Audi V3", .bit_count = 96,
            .key = 0x0C11223344556677ULL, .key_2 = 0x00ABCDEF5AULL,
            .key_2_len = 5, .button = 0x0C, .counter = 0xCDEF, .te = 383,
        },
        {
            .frequency = 868350000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
            .protocol = "Audi V3", .bit_count = 96,
            .key = 0x2A3CA50F965AC300ULL,
            .key_2 = SUBGHZ_AUDI_V3_BCM2_FLAG | 0x0000010005D3ULL,
            .key_2_len = 5, .button = 0x2A, .counter = 0x0005, .te = 383,
        },
    };
    for (uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        for (uint8_t native = 0; native < 2u; native++) {
            const char *path = native ? "/tmp/test_audi_v3.sgh" : "/tmp/test_audi_v3.sub";
            TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &cases[i]));
            char text[1100];
            read_tmp(path, text, sizeof(text));
            TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Audi V3"));
            TEST_ASSERT_NOT_NULL(strstr(text, "Data: "));
            TEST_ASSERT_NOT_NULL(strstr(text, "Chk: "));
            TEST_ASSERT_NOT_NULL(strstr(text, i == 0 ? "Cnt: 11259375" : "Cnt: 65541"));
            flipper_subghz_signal_t loaded;
            memset(&loaded, 0, sizeof(loaded));
            TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
            TEST_ASSERT_EQUAL_STRING("Audi V3", loaded.protocol);
            TEST_ASSERT_EQUAL_UINT32(96, loaded.bit_count);
            TEST_ASSERT_EQUAL_HEX64(cases[i].key, loaded.key);
            TEST_ASSERT_EQUAL_HEX64(cases[i].key_2, loaded.key_2);
            TEST_ASSERT_EQUAL_UINT8(cases[i].button, loaded.button);
            TEST_ASSERT_EQUAL_HEX32(cases[i].counter, loaded.counter);
            assert_key_file_fields(path, "Audi V3", 96, cases[i].key, cases[i].key_2);
            remove(path);
        }
    }
    const char *path = "/tmp/test_audi_v3_wrong_bits.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPreset2FSKDev476Async\n"
        "Protocol: Audi V3\nBit: 64\nKey: 0C 11 22 33 44 55 66 77\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_bmw_v3_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "BMW/Mini V3", .bit_count = 64,
        .key = 0x04ABCD123456789AULL, .serial = 0xABCD,
        .button = 0x04, .counter = 0x9A, .te = 95,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_bmw_v3.sgh" : "/tmp/test_bmw_v3.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[800];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: BMW/Mini V3"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 43981"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 4"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 154"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("BMW/Mini V3", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(64, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(capture.counter, loaded.counter);
        remove(path);
    }
    const char *path = "/tmp/test_bmw_v3_wrong_bits.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPreset2FSKDev476Async\n"
        "Protocol: BMW/Mini V3\nBit: 56\nKey: 04 AB CD 12 34 56 78 9A\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_bmw_v2_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "BMW V2", .bit_count = 56,
        .key = 0x00CF9A3C5E7F213AULL, .serial = 0x9A3C5E,
        .counter = 0x7F21, .te = 500,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_bmw_v2.sgh" : "/tmp/test_bmw_v2.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[800];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: BMW V2"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 10107998"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 32545"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Hdr: 207"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Trl: 58"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("BMW V2", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(56, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_HEX32(capture.counter, loaded.counter);
        remove(path);
    }
    const char *path = "/tmp/test_bmw_v2_wrong_bits.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: BMW V2\nBit: 64\nKey: 00 CF 9A 3C 5E 7F 21 3A\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_toyota_foxfw_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t cases[] = {
        {
            .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
            .protocol = "Toyota (FoxFW)", .bit_count = 68,
            .key = 0x3F2E50987231804BULL, .key_2 = 0x0F, .key_2_len = 1,
            .serial = 0x07231804, .button = 0x0B, .counter = 2, .te = 400,
        },
        {
            .frequency = 315000000, .preset = "FuriHalSubGhzPresetOok650Async",
            .protocol = "Toyota (FoxFW)", .bit_count = 67,
            .key = 0x5EED12340BEEF42AULL, .key_2 = 3, .key_2_len = 1,
            .serial = 0x0BEEF42, .button = 0x0A, .counter = 1, .te = 200,
        },
    };
    for (uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        for (uint8_t native = 0; native < 2u; native++) {
            const char *path = native ? "/tmp/test_toyota_foxfw.sgh" :
                                        "/tmp/test_toyota_foxfw.sub";
            TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &cases[i]));
            char text[900];
            read_tmp(path, text, sizeof(text));
            TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Toyota\n"));
            TEST_ASSERT_TRUE(strstr(text, native ? "Bits: 67" : "Bit: 67") != NULL ||
                             strstr(text, native ? "Bits: 68" : "Bit: 68") != NULL);
            TEST_ASSERT_NOT_NULL(strstr(text, cases[i].key_2 == 0x0F ?
                                               "Tail: 15" : "Tail: 3"));
            flipper_subghz_signal_t loaded;
            memset(&loaded, 0, sizeof(loaded));
            TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
            TEST_ASSERT_EQUAL_STRING("Toyota (FoxFW)", loaded.protocol);
            TEST_ASSERT_EQUAL_UINT32(cases[i].bit_count, loaded.bit_count);
            TEST_ASSERT_EQUAL_HEX64(cases[i].key, loaded.key);
            TEST_ASSERT_TRUE(loaded.has_key_2);
            TEST_ASSERT_EQUAL_HEX32(cases[i].key_2, loaded.key_2);
            TEST_ASSERT_EQUAL_HEX32(cases[i].serial, loaded.serial);
            TEST_ASSERT_EQUAL_UINT8(cases[i].button, loaded.button);
            TEST_ASSERT_EQUAL_HEX32(cases[i].counter, loaded.counter);
            remove(path);
        }
    }
    const char *path = "/tmp/test_toyota_foxfw_missing_tail.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: Toyota\nBit: 68\nKey: 3F 2E 50 98 72 31 80 4B\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
    TEST_ASSERT_EQUAL_STRING("Toyota (FoxFW)", loaded.protocol);
    TEST_ASSERT_FALSE(loaded.has_key_2);
    TEST_ASSERT_EQUAL_HEX32(2, loaded.counter);
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: Toyota\nBit: 65\nKey: 3F 2E 50 98 72 31 80 4B\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: Toyota\nBit: 96\nKey: 3F 2E 50 98 72 31 80 4B\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
    TEST_ASSERT_EQUAL_STRING("Toyota", loaded.protocol);
    remove(path);
}

void test_mazda_v1_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Mazda V1", .bit_count = 71,
        .key = 0xEC26B01579BDE246ULL, .key_2 = 0x45, .key_2_len = 1,
        .serial = 44, .button = 0x26, .counter = 24, .te = 505,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_mazda_v1.sgh" : "/tmp/test_mazda_v1.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[800];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Mazda V1"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "Bits: 71" : "Bit: 71"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Key_2: 45"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Mazda V1", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(71, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_TRUE(loaded.has_key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(capture.counter, loaded.counter);
        remove(path);
    }
}

void test_mazda_v2_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Mazda V2", .bit_count = 63,
        .key = 0x0821C13B8C1C4180ULL, .button = 8, .counter = 0x83, .te = 500,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_mazda_v2.sgh" : "/tmp/test_mazda_v2.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[800];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Mazda V2"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "Bits: 63" : "Bit: 63"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Hdr: 33"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Disp: Mazda V2 - Unlock"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(0, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(8, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(0x83, loaded.counter);
        TEST_ASSERT_FALSE(loaded.has_key_2);
        remove(path);
    }
    const char *path = "/tmp/test_mazda_v2_fields.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: Mazda V2\nBit: 63\nKey: 08 21 C1 3B 8C 1C 41 80\n"
        "Serial: 131\nBtn: 99\nCnt: 1\nKey_2: FF FF FF FF FF FF FF FF\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
    TEST_ASSERT_EQUAL_UINT8(8, loaded.button);
    TEST_ASSERT_EQUAL_HEX32(0x83, loaded.counter);
    TEST_ASSERT_FALSE(loaded.has_key_2);
    remove(path);
}

void test_mitsubishi_v1_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Mitsubishi V1", .bit_count = 96,
        .key = 0x1260F206E02E46F6ULL, .key_2 = 0x2F6CABD5F47ULL,
        .key_2_len = 6, .serial = 0x1260F206, .button = 2,
        .counter = 0x391, .te = 200,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_mitsubishi_v1.sgh" : "/tmp/test_mitsubishi_v1.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[1000];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 308343302"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 2"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 913"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Fix: 224"));
        TEST_ASSERT_NOT_NULL(strstr(text, "HopHi: 758"));
        TEST_ASSERT_NOT_NULL(strstr(text, "HopLo: 3401408327"));
        TEST_ASSERT_NOT_NULL(strstr(text,
            "Data: 12 60 F2 06 E0 2E 46 F6 CA BD 5F 47"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Mitsubishi V1", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(96, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX64(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(capture.counter, loaded.counter);
        assert_key_file_fields(path, "Mitsubishi V1", 96, capture.key, capture.key_2);
        remove(path);
    }
    const char *path = "/tmp/test_mitsubishi_v1_bare.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPreset2FSKDev476Async\n"
        "Protocol: Mitsubishi V1\nBit: 96\n"
        "Key: 12 60 F2 06 E0 2E 46 F6\nFix: 224\nBtn: 2\nCnt: 913\n"
        "Data: 12 60 F2 06 E0 2E 46 F6 CA BD 5F 47\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
    TEST_ASSERT_EQUAL_HEX64(0, loaded.key_2);
    remove(path);
}

void test_honda_v10_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Honda V10", .bit_count = 96,
        .key = 0xA1B2C3F7FEDCBA42ULL, .key_2 = 0x0BADF00D, .key_2_len = 4,
        .serial = 0xA1B2C3, .button = 0x0F, .counter = 0x012345, .te = 104,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_honda_v10.sgh" : "/tmp/test_honda_v10.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[900];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 10597059"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 15"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 74565"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Flags: 7"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Status: 66"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Tail: 195948557"));
        TEST_ASSERT_NOT_NULL(strstr(text,
            "Data: A1 B2 C3 F7 FE DC BA 42 0B AD F0 0D"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Honda V10", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(96, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(capture.counter, loaded.counter);
        assert_key_file_fields(path, "Honda V10", 96, capture.key, capture.key_2);
        remove(path);
    }
}

void test_continental_file_roundtrip(void)
{
    const uint8_t raw[14] = {
        0x12, 0x34, 0x56, 0x78, 0x10, 0x30, 0xAB, 0xCD,
        0xEF, 0x9A, 0xBC, 0xDE, 0xF0, 0,
    };
    uint8_t check = 0;
    for (uint8_t i = 0; i < 13u; i++)
        check ^= raw[i];
    uint8_t frame[14];
    memcpy(frame, raw, 14);
    frame[13] = check;
    uint64_t key = 0;
    uint64_t tail = 0;
    for (uint8_t i = 0; i < 8u; i++)
        key = (key << 8) | frame[i];
    for (uint8_t i = 8; i < 14u; i++)
        tail = (tail << 8) | frame[i];
    const flipper_subghz_key_capture_t capture = {
        .frequency = 313850000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Continental-KR5V2X", .bit_count = 112,
        .key = key, .key_2 = tail, .key_2_len = 6, .raw_len = 14,
        .serial = 0x12345678, .button = 3, .counter = 0xCDEF, .te = 100,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_continental.sgh" : "/tmp/test_continental.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[900];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Continental RKE"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "Bits: 64" : "Bit: 64"));
        TEST_ASSERT_NOT_NULL(strstr(text,
            "Raw: 12 34 56 78 10 30 AB CD EF 9A BC DE F0"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_UINT32(112, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(key, loaded.key);
        TEST_ASSERT_EQUAL_HEX64(tail, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX16(capture.counter, loaded.counter);
        assert_key_file_fields(path, "Continental RKE", 112, key, tail);
        remove(path);
    }
    const flipper_subghz_key_capture_t legacy = {
        .frequency = 313850000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Continental RKE", .bit_count = 64, .key = key,
        .serial = 0x12345678, .button = 3,
    };
    const char *path = "/tmp/test_continental_legacy.sub";
    TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, false, &legacy));
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
    TEST_ASSERT_EQUAL_UINT32(64, loaded.bit_count);
    TEST_ASSERT_EQUAL_HEX64(key, loaded.key);
    TEST_ASSERT_EQUAL_HEX32(legacy.serial, loaded.serial);
    TEST_ASSERT_EQUAL_UINT8(legacy.button, loaded.button);
    remove(path);
}

void test_alps_foxfw_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Alps-FWB1U545", .bit_count = 76,
        .key = 0x5513579BDFE3E324ULL, .key_2 = 0x68A,
        .raw_len = 10, .serial = 0x13579BDF, .button = 0xE,
        .counter = 0x2468, .te = 500,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_alps.sgh" : "/tmp/test_alps.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[900];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Alps FWB1U545"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "Bits: 76" : "Bit: 76"));
        TEST_ASSERT_NOT_NULL(strstr(text,
            native ? "Payload: 0x13579BDFE3E32468" :
                     "Key: 13 57 9B DF E3 E3 24 68"));
        TEST_ASSERT_NOT_NULL(strstr(text,
            "Data: 55 13 57 9B DF E3 E3 24 68 00"));
        TEST_ASSERT_NOT_NULL(strstr(text,
            "Raw: 55 13 57 9B DF E3 E3 24 68 A0"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Alps-FWB1U545", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(76, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX16(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX16(capture.counter, loaded.counter);
        remove(path);
    }

    const char *legacy_path = "/tmp/test_alps_legacy.sub";
    write_tmp(legacy_path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPreset2FSKDev476Async\nProtocol: Alps FWB1U545\n"
        "Bit: 76\nKey: 13 57 9B DF E3 E3 24 68\n"
        "Data: 55 13 57 9B DF E3 E3 24 68 00\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_TRUE(flipper_subghz_load(legacy_path, &loaded));
    TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
    TEST_ASSERT_EQUAL_HEX16(0x680, loaded.key_2);
    TEST_ASSERT_EQUAL_HEX16(0x2468, loaded.counter);
    remove(legacy_path);

    write_tmp(legacy_path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPreset2FSKDev476Async\nProtocol: Alps FWB1U545\n"
        "Bit: 76\nKey: 13 57 9B DF E3 E3 24 69\n"
        "Raw: 55 13 57 9B DF E3 E3 24 68 A0\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(legacy_path, &loaded));
    write_tmp(legacy_path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPreset2FSKDev476Async\nProtocol: Alps FWB1U545\n"
        "Bit: 72\nKey: 13 57 9B DF E3 E3 24 68\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(legacy_path, &loaded));
    write_tmp(legacy_path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPreset2FSKDev476Async\nProtocol: Alps FWB1U545\n"
        "Bit: 76\nKey: 13 57 9B DF E3 E3 24 68\n"
        "Raw: 55 13 57 9B DF E3 E3 24 68 A1\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(legacy_path, &loaded));
    write_tmp(legacy_path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPreset2FSKDev476Async\nProtocol: Alps FWB1U545\n"
        "Bit: 76\nKey: 13 57 9B DF E3 E3 24 68\n"
        "Raw: 55 13 57 9B DF E3 E3 24 68\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(legacy_path, &loaded));
    remove(legacy_path);
}

void test_code_alarm_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "CodeAlarm-FRDPC2002", .bit_count = 60,
        .key = 0x0657E65FD7CULL << 1, .serial = 0xB1B988,
        .button = 6, .te = 550,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_code_alarm.sgh" : "/tmp/test_code_alarm.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING(capture.protocol, loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(60, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(6, loaded.button);
        remove(path);
    }
}

void test_astrostart_foxfw_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 372400000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Astrostart-2000", .bit_count = 52,
        .key = 0x0002BD41234ABCD8ULL, .serial = 0x1234ABCD,
        .button = 0x2B, .te = 326,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_astrostart.sgh" : "/tmp/test_astrostart.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[600];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: AstroStart 2000"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "Bits: 52" : "Bit: 52"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ?
            "Payload: 0x0002BD41234ABCD8" : "Key: 00 02 BD 41 23 4A BC D8"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Astrostart-2000", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(52, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        remove(path);
    }

    const char *path = "/tmp/test_astrostart_invalid.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 372400000\n"
        "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: AstroStart 2000\n"
        "Bit: 52\nKey: 00 02 BD 41 23 4A BC D9\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 372400000\n"
        "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: AstroStart 2000\n"
        "Bit: 51\nKey: 00 02 BD 41 23 4A BC D8\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_chrysler_car_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 315100000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Chrysler-CarRemote", .bit_count = 48,
        .key = 0xFDA70148FB98ULL, .serial = 0x401A7FED,
        .button = 2, .te = 350,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_chrysler_car.sgh" : "/tmp/test_chrysler_car.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING(capture.protocol, loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(48, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(2, loaded.button);
        remove(path);
    }
}

void test_compustar_foxfw_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Compustar-1WG3R", .bit_count = 35,
        .key = 0x00000005A3CEF10EULL >> 1, .serial = 0x5A3C,
        .button = 0x87, .te = 708,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_compustar.sgh" : "/tmp/test_compustar.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[600];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Compustar"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "Bits: 36" : "Bit: 36"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ?
            "Payload: 0x00000005A3CEF10E" : "Key: 00 00 00 05 A3 CE F1 0E"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Compustar-1WG3R", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(35, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_FALSE(loaded.key_2);
        remove(path);
    }

    const char *path = "/tmp/test_compustar_36.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: Compustar\n"
        "Bit: 36\nKey: 00 00 00 05 A3 CF CC 33\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
    TEST_ASSERT_EQUAL_HEX32(0x5A3C, loaded.serial);
    TEST_ASSERT_EQUAL_UINT8(0x19, loaded.button);
    TEST_ASSERT_TRUE(loaded.key_2);
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: Compustar\n"
        "Bit: 36\nKey: 00 00 00 05 A3 CE F0 0E\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_audiovox_foxfw_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 303000000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Audiovox-PROOE3B", .bit_count = 25,
        .key = 0x0000000001D95023ULL, .serial = 0x1357,
        .button = 0x0A, .te = 445,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_audiovox.sgh" : "/tmp/test_audiovox.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[600];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Audiovox PRO"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "Bits: 25" : "Bit: 25"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ?
            "Payload: 0x0000000001D95023" : "Key: 00 00 00 00 01 D9 50 23"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Audiovox-PROOE3B", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(25, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        remove(path);
    }

    const char *path = "/tmp/test_audiovox_invalid.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 303000000\n"
        "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: Audiovox PRO\n"
        "Bit: 25\nKey: 00 00 00 00 01 D9 50 AB\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 303000000\n"
        "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: Audiovox PRO\n"
        "Bit: 24\nKey: 00 00 00 00 01 D9 50 23\n");
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_urmet_capture_history_file_and_replay_roundtrip(void)
{
    const uint8_t raw[] = {
        0x55, 0x57, 0x5D, 0x5F, 0x75, 0x77, 0x7D, 0x7F,
        0xD5, 0xD7, 0xDD, 0xDF, 0xF5, 0xF7, 0xFD, 0xFF,
        0x55, 0x7D,
    };
    SubGHz_History_Entry_t entry = {0};
    entry.info.protocol = URMET;
    entry.info.key = 0xFD55575D5F75777DULL;
    entry.info.bit_len = sizeof(raw) * 8u;
    entry.info.te = 500;
    entry.info.capture_frame_len = sizeof(raw);
    memcpy(entry.info.capture_frame, raw, sizeof(raw));
    entry.frequency = 433920000;
    flipper_subghz_key_capture_t capture;
    subghz_saved_capture_from_history(&entry, "Urmet", &capture);
    TEST_ASSERT_EQUAL_PTR(entry.info.capture_frame, capture.urmet_raw);
    TEST_ASSERT_EQUAL_UINT8(sizeof(raw), capture.urmet_raw_len);
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_urmet.sgh" : "/tmp/test_urmet.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[1200];
        read_tmp(path, text, sizeof(text));
        const char *raw_line = strstr(text, "Raw: ");
        const char *gaps_line = strstr(text, "Gaps: ");
        TEST_ASSERT_NOT_NULL(raw_line);
        TEST_ASSERT_NOT_NULL(gaps_line);
        TEST_ASSERT_NOT_NULL(strstr(text,
            "Raw: 55 57 5D 5F 75 77 7D 7F D5 D7 DD DF F5 F7 FD FF 55 7D"));
        uint8_t loaded_raw[40];
        uint8_t gaps[192];
        char raw_value[121];
        char gap_value[600];
        const char *raw_end = strchr(raw_line, '\n');
        const char *gaps_end = strchr(gaps_line, '\n');
        TEST_ASSERT_NOT_NULL(raw_end);
        TEST_ASSERT_NOT_NULL(gaps_end);
        size_t raw_span = (size_t)(raw_end - (raw_line + 5));
        size_t gaps_span = (size_t)(gaps_end - (gaps_line + 6));
        TEST_ASSERT_TRUE(raw_span < sizeof(raw_value));
        TEST_ASSERT_TRUE(gaps_span < sizeof(gap_value));
        memcpy(raw_value, raw_line + 5, raw_span);
        raw_value[raw_span] = '\0';
        memcpy(gap_value, gaps_line + 6, gaps_span);
        gap_value[gaps_span] = '\0';
        const uint8_t raw_len = ff_parse_hex_bytes(raw_value, loaded_raw, 40);
        const uint16_t gap_count = ff_parse_hex_bytes(gap_value, gaps, 192);
        TEST_ASSERT_EQUAL_UINT8(sizeof(raw), raw_len);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, loaded_raw, raw_len);
        TEST_ASSERT_GREATER_THAN_UINT16(1, gap_count);
        const SubGhzKeyExtension extension = {
            .raw = loaded_raw, .raw_len = raw_len,
            .gaps = gaps, .gap_count = gap_count,
        };
        SubGhzKeyParams params = {0};
        params.bit_count = raw_len * 8u;
        params.extension = &extension;
        const uint32_t required = urmet_required_pairs(&params, 5);
        TEST_ASSERT_GREATER_THAN_UINT32(0, required);
        SubGhzRawPair *out = malloc(required * sizeof(*out));
        TEST_ASSERT_NOT_NULL(out);
        TEST_ASSERT_EQUAL_UINT32(required,
            urmet_encode(&params, out, required, 5));
        free(out);
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_UINT32(sizeof(raw) * 8u, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(entry.info.key, loaded.key);
        remove(path);
    }
}

void test_hitag2_rke_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Hitag2", .bit_count = 103,
        .key = 0xA1B2C3D45A9C4D5EULL, .key_2 = 0xE113579BDFULL,
        .key_2_len = 5, .serial = 0xA1B2C3D4, .button = 5,
        .counter = 679, .te = 240,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_hitag2_rke.sgh" : "/tmp/test_hitag2_rke.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[700];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Protocol: Hitag2"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Ks: 324508639"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Data: "));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_UINT32(103, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX64(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX16(capture.counter, loaded.counter);
        assert_key_file_fields(path, "Hitag2", 103, capture.key, capture.key_2);
        remove(path);
    }

    const char *path = "/tmp/test_hitag2_missing_ks.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: Hitag2\n"
        "Bit: 103\nKey: A1 B2 C3 D4 5A 9C 4D 5E\n");
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_honda_v9_file_roundtrip(void)
{
    const uint8_t bytes[17] = {
        0xA1, 0x12, 0x34, 0x53, 0xDE, 0xAD, 0xBE, 0xEF,
        0x44, 0x5A, 0x6B, 0x7C, 0x00, 0x07, 0x11, 0x22, 0,
    };
    uint8_t crc = 0;
    for (uint8_t i = 0; i < 16u; i++) {
        crc ^= bytes[i];
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x2Fu) : (uint8_t)(crc << 1);
    }
    crc ^= 0x0Cu;
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Honda V9", .bit_count = 136,
        .key = 0xA1123453DEADBEEFULL, .key_2 = 0x445A6B7C00071122ULL,
        .key_2_len = 8, .serial = 0x12345, .button = 0x44, .counter = 7, .te = 63,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_honda_v9.sgh" : "/tmp/test_honda_v9.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[1200];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 74565"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 68"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 7"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Fingerprint: 3735928559"));
        char expected[240];
        snprintf(expected, sizeof(expected), "CRC: %u", crc);
        TEST_ASSERT_NOT_NULL(strstr(text, expected));
        snprintf(expected, sizeof(expected), "TailHi: %lu",
                 (unsigned long)(capture.key_2 >> 32));
        TEST_ASSERT_NOT_NULL(strstr(text, expected));
        snprintf(expected, sizeof(expected), "TailLo: %lu",
                 (unsigned long)(uint32_t)capture.key_2);
        TEST_ASSERT_NOT_NULL(strstr(text, expected));
        TEST_ASSERT_NOT_NULL(strstr(text,
            "Data: A1 12 34 53 DE AD BE EF 44 5A 6B 7C 00 07 11 22"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Honda V9", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(136, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX64(capture.key_2, loaded.key_2);
        TEST_ASSERT_TRUE(loaded.has_key_2 && loaded.has_crc);
        TEST_ASSERT_EQUAL_UINT8(crc, loaded.crc);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_UINT8(capture.counter, loaded.counter);
        remove(path);
    }
}

void test_honda_v7_file_roundtrip(void)
{
    const uint8_t bytes[8] = {0x91, 0x23, 0x45, 0x67, 0xFE, 0xDC, 0xBA, 0x30};
    uint8_t crc = 0;
    for (uint8_t i = 0; i < 8u; i++)
        crc ^= bytes[i];
    const uint32_t tail = ((uint32_t)crc << 16) | 0xA53C;
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Honda V7", .bit_count = 88,
        .key = 0x91234567FEDCBA30ULL, .key_2 = tail, .key_2_len = 3,
        .serial = 0x01234567, .button = 9, .counter = 0xFEDCBA, .te = 250,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_honda_v7.sgh" : "/tmp/test_honda_v7.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[900];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 19088743"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 9"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 16702650"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Mode: 3"));
        char expected[160];
        snprintf(expected, sizeof(expected), "CRC: %u", crc);
        TEST_ASSERT_NOT_NULL(strstr(text, expected));
        snprintf(expected, sizeof(expected), "Tail: %lu", (unsigned long)tail);
        TEST_ASSERT_NOT_NULL(strstr(text, expected));
        snprintf(expected, sizeof(expected),
            "Data: 91 23 45 67 FE DC BA 30 %02X A5 3C", crc);
        TEST_ASSERT_NOT_NULL(strstr(text, expected));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Honda V7", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(88, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_TRUE(loaded.has_key_2 && loaded.has_crc);
        TEST_ASSERT_EQUAL_HEX32(tail, loaded.key_2);
        TEST_ASSERT_EQUAL_UINT8(crc, loaded.crc);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_HEX32(capture.counter, loaded.counter);
        remove(path);
    }
    const char *path = "/tmp/test_honda_v7_bad.sub";
    char content[512];
    snprintf(content, sizeof(content),
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: Honda V7\nBit: 88\n"
        "Key: 91 23 45 67 FE DC BA 30\nCRC: %u\nTail: %lu\n",
        (unsigned int)(crc ^ 1u), (unsigned long)tail);
    write_tmp(path, content);
    flipper_subghz_signal_t loaded;
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_honda_v6_foxfw_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Honda V6", .bit_count = 64,
        .key = 0xAAB0051CED847C77ULL, .te = 800,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_honda_v6.sgh" : "/tmp/test_honda_v6.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[768];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "Bits: 102" : "Bit: 102"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "Payload: 0x62AA100019105088" :
                                                   "Key: 62 AA 10 00 19 10 50 88"));
        TEST_ASSERT_NOT_NULL(strstr(text, "DataHi: 41 44 01 10 80 00 00 00"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 1655312384"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 51"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Variant: 2"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Honda V6", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(64, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_UINT8(2, loaded.variant);
        remove(path);
    }
    const char *path = "/tmp/test_honda_v6_bad.sub";
    write_tmp(path,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPreset2FSKDev476Async\nProtocol: Honda V6\nBit: 102\n"
        "Key: 62 AA 10 00 19 10 50 88\nVariant: 0\n"
        "DataHi: 41 44 01 10 80 00 00 00\n");
    flipper_subghz_signal_t loaded;
    TEST_ASSERT_FALSE(flipper_subghz_load(path, &loaded));
    remove(path);
}

void test_ducato_v0_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Fiat Ducato V0", .bit_count = 71,
        .key = 0x5A6B7C8D00C0FFE1ULL, .key_2 = 1, .key_2_len = 1,
        .serial = 0xC0FF, .button = 0xE1, .te = 200,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_ducato_v0.sgh" : "/tmp/test_ducato_v0.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[768];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NULL(strstr(text, "Key_2:"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 49407"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 225"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Hop: 1516993677"));
        TEST_ASSERT_NOT_NULL(strstr(text, "CRC: 1"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Data: 5A 6B 7C 8D 00 C0 FF E1 02"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Fiat Ducato V0", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(71, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_TRUE(loaded.has_key_2);
        TEST_ASSERT_EQUAL_UINT8(1, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        remove(path);
    }
}

void test_vag_polo_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "VAG Polo", .bit_count = 80,
        .key = 0x89D78AC00EB2C231ULL, .key_2 = 0xBD48, .key_2_len = 2,
        .serial = 0x4889D78A, .button = 2, .te = 300,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_vag_polo.sgh" : "/tmp/test_vag_polo.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[768];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NULL(strstr(text, "Key_2:"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 1216993162"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 2"));
        TEST_ASSERT_NOT_NULL(strstr(text, "ButtonRaw: 189"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Hdr: 48456"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Data: BD 48 89 D7 8A C0 0E B2 C2 31"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("VAG Polo", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(80, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_TRUE(loaded.has_key_2);
        TEST_ASSERT_EQUAL_HEX16(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        remove(path);
    }
}

void test_marelli_file_roundtrip_and_derived_fields(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "MARELLI", .bit_count = 96,
        .key = 0xFFFD12345678B598ULL, .key_2 = 0x12345678, .key_2_len = 4,
        .te = 104, .serial = 1, .button = 2, .counter = 3,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_marelli.sgh" : "/tmp/test_marelli.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[640];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Extra: 305419896"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Extra_bits: 32"));
        TEST_ASSERT_NOT_NULL(strstr(text, native ? "BT: 104" : "TE: 104"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("MARELLI", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(96, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_TRUE(loaded.has_key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(0x12345678, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(0x0B, loaded.button);
        TEST_ASSERT_EQUAL_UINT8(0x13, loaded.counter);
        remove(path);
    }
}

void test_santa_fe_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "SantaFe 13-16", .bit_count = 80,
        .key = 0x89ABCDEF12345642ULL, .key_2 = 0x02A3, .key_2_len = 2,
        .serial = 0x123456, .button = 2, .counter = 66, .te = 125,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_santa_fe.sgh" : "/tmp/test_santa_fe.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[640];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Key_2: 02 A3"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 1193046"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 2"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 66"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Rolling: 2309737967"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("SantaFe 13-16", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(80, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_TRUE(loaded.has_key_2);
        TEST_ASSERT_EQUAL_HEX16(capture.key_2, loaded.key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        TEST_ASSERT_EQUAL_UINT8(capture.counter, loaded.counter);
        remove(path);
    }
}

void test_hyundai_kia_rio_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Hyundai/Kia RIO", .bit_count = 64,
        .key = 0x1A2B3C4D0100D899ULL, .serial = 0x1A2B3C4D,
        .button = 1, .te = 312,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_hyundai_kia_rio.sgh" : "/tmp/test_hyundai_kia_rio.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[512];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Serial: 439041101"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Btn: 1"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Hyundai/Kia RIO", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(64, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX32(capture.serial, loaded.serial);
        TEST_ASSERT_EQUAL_UINT8(capture.button, loaded.button);
        remove(path);
    }
}

void test_renault_v2_data2_file_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Renault V2", .bit_count = 82,
        .key = 0x71EA74B0ED2965A1ULL, .key_2 = 0x378E1,
        .key_2_len = 3, .te = 230,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_renault_v2.sgh" : "/tmp/test_renault_v2.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[512];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Data2: 227553"));
        TEST_ASSERT_NULL(strstr(text, "Key_2:"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_STRING("Renault V2", loaded.protocol);
        TEST_ASSERT_EQUAL_UINT32(82, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_TRUE(loaded.has_key_2);
        TEST_ASSERT_EQUAL_HEX32(capture.key_2, loaded.key_2);
        remove(path);
    }
}

void test_nice_one_o_code_file_roundtrip(void)
{
    const uint64_t frame = 0x1724A7D9A522FULL;
    const uint32_t tail = 0x899D6u;
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Nice FloR-S", .bit_count = 72,
        .key = (frame << 12) | (tail >> 8), .key_2 = tail & 0xFFu,
        .key_2_len = 1, .te = 500, .serial = 0x0123456,
        .button = 2, .counter = 0x1234, .installer_code = 0x5A3C,
        .has_installer_code = true, .counter_mode = 1,
        .nice_counter_replay = true,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_nice_one.sgh" : "/tmp/test_nice_one.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[768];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Data:"));
        TEST_ASSERT_NOT_NULL(strstr(text, "IC: 5A3C"));
        TEST_ASSERT_NOT_NULL(strstr(text, "CounterMode: Static"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_UINT32(72, loaded.bit_count);
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_HEX64(capture.key_2, loaded.key_2);
        TEST_ASSERT_TRUE(loaded.has_key_2);
        TEST_ASSERT_TRUE(loaded.has_installer_code);
        TEST_ASSERT_EQUAL_UINT16(0x5A3C, loaded.installer_code);
        TEST_ASSERT_EQUAL(FLIPPER_SUBGHZ_COUNTER_MODE_STATIC, loaded.counter_mode);
        TEST_ASSERT_TRUE(loaded.nice_counter_replay);
        remove(path);
    }
}

void test_nice_numeric_counter_mode_file_roundtrip(void)
{
    const uint64_t frame = 0x1724A7D9A522FULL;
    const uint32_t tail = 0x899D6u;
    for (uint8_t mode = 1; mode <= 2u; mode++) {
        const flipper_subghz_key_capture_t capture = {
            .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
            .protocol = "Nice FloR-S", .bit_count = 72,
            .key = (frame << 12) | (tail >> 8), .key_2 = tail & 0xFFu,
            .key_2_len = 1, .te = 500, .serial = 0x0123456,
            .button = 2, .counter = 0x1234, .installer_code = 0x5A3C,
            .has_installer_code = true, .counter_mode = mode,
        };
        for (uint8_t native = 0; native < 2u; native++) {
            const char *path = native ? "/tmp/test_nice_numeric.sgh" : "/tmp/test_nice_numeric.sub";
            TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
            char text[768];
            read_tmp(path, text, sizeof(text));
            char expected[32];
            snprintf(expected, sizeof(expected), "CounterMode: %u", mode);
            TEST_ASSERT_NOT_NULL(strstr(text, expected));
            TEST_ASSERT_NULL(strstr(text, "CounterMode: Static"));
            flipper_subghz_signal_t loaded;
            memset(&loaded, 0, sizeof(loaded));
            TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
            TEST_ASSERT_EQUAL_UINT8(mode, loaded.counter_mode);
            TEST_ASSERT_FALSE(loaded.nice_counter_replay);
            TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
            TEST_ASSERT_EQUAL_HEX64(capture.key_2, loaded.key_2);
            TEST_ASSERT_EQUAL_UINT16(capture.installer_code, loaded.installer_code);
            remove(path);
        }
    }
}

void test_porsche_counter_fields_roundtrip(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Porsche Cayenne", .bit_count = 64,
        .key = 0x0123456789ABCDEFULL, .serial = 0x123456,
        .button = 4, .counter = 0x1234,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/test_porsche.sgh" : "/tmp/test_porsche.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        char text[768];
        read_tmp(path, text, sizeof(text));
        TEST_ASSERT_NOT_NULL(strstr(text, "Cnt: 4660"));
        TEST_ASSERT_NOT_NULL(strstr(text, "Counter: 4660"));
        flipper_subghz_signal_t loaded;
        memset(&loaded, 0, sizeof(loaded));
        TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
        TEST_ASSERT_EQUAL_HEX64(capture.key, loaded.key);
        TEST_ASSERT_EQUAL_UINT32(capture.counter, loaded.counter);
        remove(path);
    }
}

static bool offline_multiword_result(const uint16_t *pulses, uint16_t count,
                                     SubGhzRawDecodeResult *out, void *ctx)
{
    (void)pulses;
    (void)ctx;
    TEST_ASSERT_GREATER_OR_EQUAL_UINT16(40, count);
    *out = (SubGhzRawDecodeResult){
        .protocol = JAROLIFT, .key = 0x0123456789ABCDEFULL,
        .key2 = 0xFEDCBA9876543210ULL, .bit_len = 72, .te = 400,
        .frequency = 433920000, .serial_number = 0x01234567,
        .rolling_code = 0x1234, .button_id = 3,
    };
    return true;
}

void test_offline_decode_save_roundtrip_preserves_key2(void)
{
    int16_t raw[42];
    for (size_t i = 0; i < 42; i++)
        raw[i] = (i & 1) ? -100 : 100;
    raw[41] = -5000;
    SubGhzRawDecodeResult result = {0};
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decode_raw_offline(
        raw, 42, 433920000, &result, 1, offline_multiword_result, NULL));

    SubGHz_Dec_Info_t info = {
        .protocol = result.protocol, .key = result.key, .key2 = result.key2,
        .bit_len = result.bit_len, .te = result.te,
        .serial_number = result.serial_number, .rolling_code = result.rolling_code,
        .button_id = result.button_id,
    };
    flipper_subghz_key_capture_t capture;
    subghz_saved_capture_from_info(&info, result.frequency, "Jarolift", &capture);
    const char *path = "/tmp/test_offline_multiword.sub";
    TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, false, &capture));
    flipper_subghz_signal_t loaded;
    memset(&loaded, 0, sizeof(loaded));
    TEST_ASSERT_TRUE(flipper_subghz_load(path, &loaded));
    TEST_ASSERT_TRUE(loaded.has_key_2);
    TEST_ASSERT_EQUAL_HEX64(result.key, loaded.key);
    TEST_ASSERT_EQUAL_HEX64(result.key2, loaded.key_2);
    remove(path);
}

void test_long_raw_fixture_preserves_every_sample(void)
{
	static const uint16_t captured[48] = {
		139, 374, 355, 138, 137, 346, 361, 132, 139, 362, 385, 104,
		143, 342, 387, 140, 105, 388, 359, 124, 129, 372, 377, 126,
		127, 344, 377, 126, 121, 396, 383, 104, 141, 342, 123, 374,
		127, 374, 127, 370, 127, 370, 127, 372, 383, 106, 371, 134,
	};
	char text[1024];
	strcpy(text,
	    "Filetype: Flipper SubGhz RAW File\nVersion: 1\n"
	    "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
	    "Protocol: RAW\nRAW_Data: ");
	size_t used = strlen(text);
	for (uint8_t frame = 0; frame < 2; frame++) {
		for (uint8_t i = 0; i < 48; i++) {
			int value = i % 2 == 0 ? captured[i] : -(int)captured[i];
			used += (size_t)snprintf(text + used, sizeof(text) - used,
			        "%d ", value);
		}
		used += (size_t)snprintf(text + used, sizeof(text) - used, "-10000 ");
	}
	const char *path = "/tmp/test_long_raw_fixture.sub";
	write_tmp(path, text);
	flipper_subghz_signal_t sig;
	TEST_ASSERT_TRUE(flipper_subghz_load(path, &sig));
	TEST_ASSERT_EQUAL_UINT16(98, sig.raw_count);
	for (uint8_t frame = 0; frame < 2; frame++) {
		for (uint8_t i = 0; i < 48; i++) {
			TEST_ASSERT_EQUAL_INT16(i % 2 == 0 ? captured[i] : -(int16_t)captured[i],
			        sig.raw_data[frame * 49 + i]);
		}
		TEST_ASSERT_EQUAL_INT16(-10000, sig.raw_data[frame * 49 + 48]);
	}
	remove(path);
}

int main(void)
{
	UNITY_BEGIN();
	RUN_TEST(test_long_raw_fixture_preserves_every_sample);

	/* Preset-to-modulation — case insensitive matching regression */
	RUN_TEST(test_preset_ook_standard);
	RUN_TEST(test_preset_ook_270);
	RUN_TEST(test_preset_ook_lowercase);
	RUN_TEST(test_preset_ook_uppercase);
	RUN_TEST(test_preset_fsk_2fsk);
	RUN_TEST(test_preset_fsk_2fsk_476);
	RUN_TEST(test_preset_fsk_gfsk);
	RUN_TEST(test_preset_fsk_lowercase);
	RUN_TEST(test_preset_msk);
	RUN_TEST(test_preset_ask);
	RUN_TEST(test_preset_ask_lowercase);
	RUN_TEST(test_preset_unknown);
	RUN_TEST(test_preset_null);
	RUN_TEST(test_preset_empty);

	/* Frequency-to-band mapping */
	RUN_TEST(test_freq_to_band_300mhz);
	RUN_TEST(test_freq_to_band_310mhz);
	RUN_TEST(test_freq_to_band_315mhz);
	RUN_TEST(test_freq_to_band_345mhz);
	RUN_TEST(test_freq_to_band_390mhz);
	RUN_TEST(test_freq_to_band_433mhz);
	RUN_TEST(test_freq_to_band_433_92mhz);
	RUN_TEST(test_freq_to_band_868mhz);
	RUN_TEST(test_freq_to_band_915mhz);
	RUN_TEST(test_freq_to_band_boundary_305);
	RUN_TEST(test_freq_to_band_boundary_306);
	RUN_TEST(test_freq_to_band_330mhz);

	/* M1 native .sgh format header detection — "Emulate sgh failure" regression */
	RUN_TEST(test_m1_native_noise_v09);
	RUN_TEST(test_m1_native_noise_v08);
	RUN_TEST(test_m1_native_packet_v08);
	RUN_TEST(test_m1_native_packet_v09);
	RUN_TEST(test_flipper_raw_not_m1);
	RUN_TEST(test_flipper_key_not_m1);
	RUN_TEST(test_flipper_raw_v2_not_m1);
	RUN_TEST(test_m1_native_null_filetype);
	RUN_TEST(test_m1_native_null_version);
	RUN_TEST(test_m1_native_both_null);
	RUN_TEST(test_m1_native_unknown_filetype);

	/* flipper_subghz_load() with actual files — is_m1_native flag and CRLF/LF */
	RUN_TEST(test_load_m1_native_noise_sets_flag);
	RUN_TEST(test_load_m1_native_noise_lf_only);
	RUN_TEST(test_load_m1_native_noise_long_data_line);
	RUN_TEST(test_load_flipper_raw_not_m1_native);
	RUN_TEST(test_gfsk_raw_preset_roundtrip);
	RUN_TEST(test_msk_raw_preset_roundtrip);
	RUN_TEST(test_repeat_field_load_and_save_roundtrip);
	RUN_TEST(test_load_flipper_key_packet_fields);
	RUN_TEST(test_load_m1_native_packet_not_noise);

	/* Issue #248 regression — corrupted Payload field (fw 0.9.0.122 save bug)
	 * Both files were Princeton signals from an Asia/APAC gate remote.
	 * 330 MHz is the Asia/APAC gate-remote band; 433.92 MHz is global ISM. */
	RUN_TEST(test_issue248_corrupted_payload_330mhz);
	RUN_TEST(test_issue248_corrupted_payload_433mhz);
	RUN_TEST(test_load_330mhz_princeton_valid_key);

	/* flipper_subghz_probe() — lightweight header probe */
	RUN_TEST(test_probe_m1_native_noise);
	RUN_TEST(test_probe_flipper_raw_not_m1);
	RUN_TEST(test_probe_nonexistent_file);

	/* flipper_subghz_emulate_path() — dispatch gate (no conversion for native NOISE)
	 * File-loading variants verify the end-to-end chain from disk to dispatch. */
	RUN_TEST(test_emulate_path_sgh_noise_is_direct);
	RUN_TEST(test_emulate_path_flipper_sub_raw_is_convert);
	RUN_TEST(test_emulate_path_native_packet_is_convert);
	RUN_TEST(test_emulate_path_flipper_key_is_convert);
	/* Pure-logic variants — no file I/O */
	RUN_TEST(test_emulate_path_direct_when_raw_and_native);
	RUN_TEST(test_emulate_path_convert_when_raw_not_native);
	RUN_TEST(test_emulate_path_convert_when_not_raw_native);
	RUN_TEST(test_emulate_path_convert_when_not_raw_not_native);

	/* Manufacture field load / save round-trip */
	RUN_TEST(test_load_flipper_key_manufacture_field);
	RUN_TEST(test_load_flipper_key_no_manufacture_empty);
	RUN_TEST(test_save_key_with_manufacture_roundtrip);
	RUN_TEST(test_save_key_with_manufacture_null_writes_no_line);

	/* CounterMode field load / save round-trip */
	RUN_TEST(test_load_flipper_key_counter_mode_missing_is_increment);
	RUN_TEST(test_load_flipper_key_counter_mode_static);
	RUN_TEST(test_load_flipper_key_counter_mode_increment_explicit);
	RUN_TEST(test_load_flipper_key_counter_mode_invalid_is_increment);
	RUN_TEST(test_save_key_full_static_roundtrip);
	RUN_TEST(test_save_key_full_increment_writes_no_line);
	RUN_TEST(test_save_key_with_manufacture_never_writes_counter_mode);

	/* CounterMode preservation when the SignalSettings scene
	 * re-saves a loaded file via save_key_full (apply_button / apply_counter). */
	RUN_TEST(test_resave_static_via_save_key_full_preserves_mode);
	RUN_TEST(test_resave_increment_via_save_key_full_omits_field);

	/* Key_2 field load / save round-trip (PSA brute-force captures) */
	RUN_TEST(test_load_flipper_key_psa_key2_field);
	RUN_TEST(test_load_flipper_key_psa_padded_key2_field);
	RUN_TEST(test_load_psa_type_rejects_direct_xor_for_tea_search);
	RUN_TEST(test_load_flipper_key_rejects_truncated_key2_field);
	RUN_TEST(test_load_flipper_key_without_key2_clears_flag);
	RUN_TEST(test_save_key_with_key2_roundtrip);
	RUN_TEST(test_save_key_plain_writes_no_key2_line);
	RUN_TEST(test_save_m1native_key_with_key2_roundtrip);
	RUN_TEST(test_cardin_s508_data_roundtrip);
	RUN_TEST(test_belkorn_data_roundtrip);
	RUN_TEST(test_save_vag_key_capture_preserves_native_fields);
	RUN_TEST(test_save_key_capture_reports_close_failure);
	RUN_TEST(test_save_kia_v6_key_capture_preserves_native_fields);
	RUN_TEST(test_save_decoded_key_capture_preserves_identity_fields);
	RUN_TEST(test_save_fiat_v2_capture_preserves_raw_frame);
	RUN_TEST(test_save_kia_v6_flipper_derives_identity_fields);
	RUN_TEST(test_save_ford_v1_capture_preserves_aux_fields);
	RUN_TEST(test_save_ford_v2_capture_preserves_tail_fields);
	RUN_TEST(test_save_ford_v3_capture_preserves_raw_fields);
	RUN_TEST(test_load_vag_legacy_key2_field_aliases);
	RUN_TEST(test_load_flipper_key_renault_key2_8byte_field);
	RUN_TEST(test_save_key_with_key2_three_bytes_roundtrip);
	RUN_TEST(test_multiword_capture_widths_roundtrip);
	RUN_TEST(test_bmw_fzv_nissan_v0_file_roundtrip);
	RUN_TEST(test_lexus_v0_raw_frame_roundtrip);
	RUN_TEST(test_honda_v2_v3_file_roundtrip);
	RUN_TEST(test_rojaflex_file_roundtrip);
	RUN_TEST(test_elero_raw_frame_roundtrip);
	RUN_TEST(test_somfy_iohc_raw_frame_roundtrip);
	RUN_TEST(test_opel_v0_v1_file_roundtrip);
	RUN_TEST(test_mic6sc2_variable_tail_roundtrip);
		RUN_TEST(test_honda_v5_file_roundtrips);
	RUN_TEST(test_vw1_file_roundtrip);
	RUN_TEST(test_opel_rolling_file_roundtrip);
	RUN_TEST(test_renault_v4_file_roundtrip);
	RUN_TEST(test_datsun_lada_file_roundtrip);
	RUN_TEST(test_renault_arf_file_roundtrip);
	RUN_TEST(test_suzuki_ts002_file_roundtrip);
	RUN_TEST(test_bmw_cas3_file_roundtrip);
	RUN_TEST(test_audi_v3_file_roundtrip);
	RUN_TEST(test_bmw_v3_file_roundtrip);
	RUN_TEST(test_bmw_v2_file_roundtrip);
	RUN_TEST(test_toyota_foxfw_file_roundtrip);
	RUN_TEST(test_mazda_v1_file_roundtrip);
	RUN_TEST(test_mazda_v2_file_roundtrip);
	RUN_TEST(test_mitsubishi_v1_file_roundtrip);
	RUN_TEST(test_honda_v10_file_roundtrip);
	RUN_TEST(test_continental_file_roundtrip);
	RUN_TEST(test_alps_foxfw_file_roundtrip);
	RUN_TEST(test_code_alarm_file_roundtrip);
	RUN_TEST(test_astrostart_foxfw_file_roundtrip);
	RUN_TEST(test_chrysler_car_file_roundtrip);
	RUN_TEST(test_compustar_foxfw_file_roundtrip);
	RUN_TEST(test_audiovox_foxfw_file_roundtrip);
	RUN_TEST(test_urmet_capture_history_file_and_replay_roundtrip);
	RUN_TEST(test_hitag2_rke_file_roundtrip);
	RUN_TEST(test_honda_v9_file_roundtrip);
	RUN_TEST(test_honda_v7_file_roundtrip);
	RUN_TEST(test_honda_v6_foxfw_file_roundtrip);
	RUN_TEST(test_ducato_v0_file_roundtrip);
	RUN_TEST(test_vag_polo_file_roundtrip);
	RUN_TEST(test_marelli_file_roundtrip_and_derived_fields);
	RUN_TEST(test_santa_fe_file_roundtrip);
	RUN_TEST(test_hyundai_kia_rio_file_roundtrip);
	RUN_TEST(test_renault_v2_data2_file_roundtrip);
	RUN_TEST(test_nice_one_o_code_file_roundtrip);
	RUN_TEST(test_nice_numeric_counter_mode_file_roundtrip);
	RUN_TEST(test_porsche_counter_fields_roundtrip);
	RUN_TEST(test_offline_decode_save_roundtrip_preserves_key2);

	/* PSA brute-force recovered-capture write-back */
	RUN_TEST(test_save_psa_recovered_writes_all_fields);
	RUN_TEST(test_save_psa_recovered_rejects_null);

	/* Renault V1 Hitag2 brute-force recovered-capture write-back */
	RUN_TEST(test_save_renault_v1_recovered_writes_all_fields);
	RUN_TEST(test_save_renault_v1_recovered_rejects_null);

	/* Kia V6 capture save with TX fields */
	RUN_TEST(test_save_kia_v6_writes_tx_fields);

	/* VAG capture save with TX fields */
	RUN_TEST(test_save_vag_writes_tx_fields);

	return UNITY_END();
}
