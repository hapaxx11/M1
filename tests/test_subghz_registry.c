/* See COPYING.txt for license details. */

/*
 * test_subghz_registry.c
 *
 * Regression tests for subghz_protocol_registry.c — protocol lookup
 * and identification functions.
 *
 * Bug context:
 *   Before the registry, .sub file replay used a fragile strstr() chain
 *   to identify protocols by name.  This caused:
 *   1. Cham_Code (Chamberlain) fell through to "unsupported".
 *   2. Marantec24 (Static) was incorrectly caught by the rolling-code
 *      check via substring match on "Marantec" (which is Dynamic).
 *   3. All static protocols added in March 2026 (Clemsa, BETT, MegaCode,
 *      Centurion, Elro, Intertechno, Firefly, etc.) were missing from
 *      both strstr branches.
 *   The fix replaced strstr matching with registry-driven lookup via
 *   subghz_protocol_find_by_name(), which does exact string match.
 *
 * Build:
 *   cmake -B build-tests -S tests && cmake --build build-tests
 *   ctest --test-dir build-tests --output-on-failure
 */

#include "unity.h"
#include "subghz_protocol_registry.h"
#include "m1_sub_ghz_decenc.h"
#include "subghz_signal_format.h"
#include "subghz_freq_presets.h"
#include "subghz_raw_decoder.h"
#include <string.h>
#include <stdio.h>

void setUp(void) {}
void tearDown(void) {}

const uint8_t * const nice_flor_s_table_builtin = NULL;
const uint32_t nice_flor_s_table_builtin_len = 0;
const uint8_t * const alutech_at_4n_table_builtin = NULL;
const uint32_t alutech_at_4n_table_builtin_len = 0;

static SubGHz_protocol_t test_protocol_timing[1];
SubGHz_protocol_t *subghz_protocols_list_ptr = test_protocol_timing;

/* ===================================================================
 * subghz_protocol_find_by_name — exact match lookup
 * =================================================================== */

void test_find_princeton(void)
{
	int16_t idx = subghz_protocol_find_by_name("Princeton");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL_STRING("Princeton", proto->name);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
}

void test_find_keeloq(void)
{
	int16_t idx = subghz_protocol_find_by_name("KeeLoq");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL_STRING("KeeLoq", proto->name);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeDynamic, proto->type);
}

void test_find_came(void)
{
	int16_t idx = subghz_protocol_find_by_name("CAME");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
}

void test_find_nice_flo(void)
{
	int16_t idx = subghz_protocol_find_by_name("Nice FLO");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);
}

void test_find_holtek(void)
{
	int16_t idx = subghz_protocol_find_by_name("Holtek_HT12X");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);
}

void test_find_security_plus(void)
{
	int16_t idx = subghz_protocol_find_by_name("Security+ 2.0");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeDynamic, proto->type);
}

/* Bug regression: Marantec is Static.
 * With strstr, "Marantec24" matched "Marantec" and was incorrectly
 * treated as rolling-code/dynamic. The registry uses exact match so
 * "Marantec" (Static) and "Marantec24" (Static) are distinct entries. */
void test_find_marantec_exact(void)
{
	int16_t idx_m = subghz_protocol_find_by_name("Marantec");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx_m);

	const SubGhzProtocolDef *m = subghz_protocol_get((uint16_t)idx_m);
	TEST_ASSERT_NOT_NULL(m);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, m->type);
}

void test_find_weather_protocol(void)
{
	int16_t idx = subghz_protocol_find_by_name("Oregon v2");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeWeather, proto->type);
}

void test_security_plus_and_chamberlain_names_are_distinct(void)
{
	const int16_t security = subghz_protocol_find_by_name("Security+ 1.0");
	TEST_ASSERT_EQUAL_INT16(SECURITY_PLUS_10, security);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeDynamic,
		subghz_protocol_get(security)->type);
	TEST_ASSERT_EQUAL_PTR(subghz_decode_security_plus_10,
		subghz_protocol_get(security)->decode);

	const int16_t cham = subghz_protocol_find_by_name("Cham_Code");
	TEST_ASSERT_EQUAL_INT16(CHAMBERLAIN_7BIT, cham);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic,
		subghz_protocol_get(cham)->type);
	TEST_ASSERT_EQUAL_PTR(subghz_decode_chamberlain_7bit,
		subghz_protocol_get(cham)->decode);
}

/* ===================================================================
 * subghz_protocol_is_weather — weather-station classification
 *
 * Regression for the Weather Station monitor bug: it used a hard-coded
 * numeric range (protocol >= OREGON_V2 && protocol <= LACROSSE_TX) that
 * matched only 3 of the many weather protocols.  These tests assert the
 * registry-driven helper classifies every weather protocol correctly and
 * rejects non-weather protocols and out-of-range indices.
 * =================================================================== */

void test_is_weather_matches_registry_type(void)
{
	/* Every registry entry: is_weather() must agree with the type field. */
	for (uint16_t i = 0; i < subghz_protocol_registry_count; i++) {
		const SubGhzProtocolDef *proto = subghz_protocol_get(i);
		TEST_ASSERT_NOT_NULL(proto);
		bool expect = (proto->type == SubGhzProtocolTypeWeather);
		TEST_ASSERT_EQUAL(expect, subghz_protocol_is_weather(i));
	}
}

void test_is_weather_true_for_known_weather(void)
{
	/* A spread of weather protocols that were OUTSIDE the old broken
	 * OREGON_V2..LACROSSE_TX range and were therefore never displayed. */
	static const char *weather[] = {
		"Nexus-TH", "Acurite_606TX", "GT-WT02", "Auriol_AHFL",
		"Bresser 3ch", "TFA Dostmann", "Oregon v2",
	};
	for (unsigned k = 0; k < sizeof(weather) / sizeof(weather[0]); k++) {
		int16_t idx = subghz_protocol_find_by_name(weather[k]);
		if (idx < 0) continue; /* name variant not present in this build */
		TEST_ASSERT_TRUE_MESSAGE(subghz_protocol_is_weather((uint16_t)idx),
		                         weather[k]);
	}
}

void test_is_weather_false_for_non_weather(void)
{
	int16_t idx = subghz_protocol_find_by_name("Princeton");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);
	TEST_ASSERT_FALSE(subghz_protocol_is_weather((uint16_t)idx));
}

void test_is_weather_false_for_out_of_range(void)
{
	TEST_ASSERT_FALSE(subghz_protocol_is_weather(subghz_protocol_registry_count));
	TEST_ASSERT_FALSE(subghz_protocol_is_weather(0xFFFF));
}

void test_is_tpms_matches_registry_type(void)
{
	for (uint16_t i = 0; i < subghz_protocol_registry_count; i++) {
		const SubGhzProtocolDef *proto = subghz_protocol_get(i);
		TEST_ASSERT_NOT_NULL(proto);
		bool expect = (proto->type == SubGhzProtocolTypeTPMS);
		TEST_ASSERT_EQUAL(expect, subghz_protocol_is_tpms(i));
	}
}

void test_is_tpms_false_for_out_of_range(void)
{
	TEST_ASSERT_FALSE(subghz_protocol_is_tpms(subghz_protocol_registry_count));
	TEST_ASSERT_FALSE(subghz_protocol_is_tpms(0xFFFF));
}

void test_marelli_is_file_only(void)
{
	const int16_t idx = subghz_protocol_find_by_name("MARELLI");
	TEST_ASSERT_EQUAL_INT16(MARELLI, idx);
	const SubGhzProtocolDef *proto = subghz_protocol_get(idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_FALSE(proto->flags & SubGhzProtocolFlag_Decodable);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_Load | SubGhzProtocolFlag_Save |
	                      SubGhzProtocolFlag_Send, proto->flags);
	TEST_ASSERT_NULL(proto->decode);
}

void test_find_not_found(void)
{
	TEST_ASSERT_EQUAL_INT16(-1, subghz_protocol_find_by_name("NonExistentProtocol"));
}

void test_find_null(void)
{
	TEST_ASSERT_EQUAL_INT16(-1, subghz_protocol_find_by_name(NULL));
}

/* Case insensitivity: registry uses strcasecmp for Flipper .sub compatibility */
void test_find_case_insensitive(void)
{
	/* "princeton" should now match "Princeton" */
	int16_t idx = subghz_protocol_find_by_name("princeton");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL_STRING("Princeton", proto->name);
}

void test_find_case_insensitive_mixed(void)
{
	/* "FAAC SLH" / "faac slh" / "Faac SLH" should all match */
	int16_t idx1 = subghz_protocol_find_by_name("FAAC SLH");
	int16_t idx2 = subghz_protocol_find_by_name("faac slh");
	int16_t idx3 = subghz_protocol_find_by_name("Faac SLH");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx1);
	TEST_ASSERT_EQUAL_INT16(idx1, idx2);
	TEST_ASSERT_EQUAL_INT16(idx1, idx3);
}

void test_find_case_insensitive_keeloq(void)
{
	/* "keeloq" should match "KeeLoq" */
	int16_t idx = subghz_protocol_find_by_name("keeloq");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeDynamic,
		subghz_protocol_get((uint16_t)idx)->type);
}

/* ===================================================================
 * subghz_protocol_get — index-based access
 * =================================================================== */

void test_get_valid_index(void)
{
	const SubGhzProtocolDef *proto = subghz_protocol_get(0);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_NOT_NULL(proto->name);
}

void test_get_out_of_range(void)
{
	const SubGhzProtocolDef *proto = subghz_protocol_get(9999);
	TEST_ASSERT_NULL(proto);
}

/* ===================================================================
 * subghz_protocol_get_name — name-by-index access
 * =================================================================== */

void test_get_name_valid(void)
{
	const char *name = subghz_protocol_get_name(0);
	TEST_ASSERT_NOT_NULL(name);
	TEST_ASSERT_TRUE(strlen(name) > 0);
}

void test_get_name_out_of_range(void)
{
	TEST_ASSERT_NULL(subghz_protocol_get_name(9999));
}

/* ===================================================================
 * Registry consistency — every protocol must have a name and valid type
 * =================================================================== */

void test_registry_consistency(void)
{
	TEST_ASSERT_GREATER_THAN_UINT16(0, subghz_protocol_registry_count);

	for (uint16_t i = 0; i < subghz_protocol_registry_count; i++)
	{
		const SubGhzProtocolDef *proto = subghz_protocol_get(i);
		TEST_ASSERT_NOT_NULL_MESSAGE(proto, "Protocol entry is NULL");
		TEST_ASSERT_NOT_NULL_MESSAGE(proto->name, "Protocol name is NULL");
		TEST_ASSERT_TRUE_MESSAGE(strlen(proto->name) > 0, "Protocol name is empty");

		/* Type must be a valid enum value */
		TEST_ASSERT_TRUE_MESSAGE(
			proto->type == SubGhzProtocolTypeStatic ||
			proto->type == SubGhzProtocolTypeDynamic ||
			proto->type == SubGhzProtocolTypeRAW ||
			proto->type == SubGhzProtocolTypeWeather ||
			proto->type == SubGhzProtocolTypeTPMS,
			"Invalid protocol type");
	}
}

/* Verify no unintentional duplicate names in registry.
 * Known exceptions: Cham_Code has 3 DIP-width variants (7/8/9),
 * Scher-Khan has Magicar/Logicar, all sharing display names. */
void test_registry_no_unintentional_duplicates(void)
{
	/* Count name occurrences — only flag if count > 4 (Cham_Code max) */
	for (uint16_t i = 0; i < subghz_protocol_registry_count; i++)
	{
		const char *name_i = subghz_protocol_get_name(i);
		if (!name_i) continue;

		/* Skip known intentional duplicates */
		if (strcmp(name_i, "Cham_Code") == 0) continue;
		if (strcmp(name_i, "Scher-Khan") == 0) continue;

		for (uint16_t j = i + 1; j < subghz_protocol_registry_count; j++)
		{
			const char *name_j = subghz_protocol_get_name(j);
			if (name_j && strcmp(name_i, name_j) == 0)
			{
				char msg[128];
				snprintf(msg, sizeof(msg),
					"Unexpected duplicate protocol name: '%s' at indices %u and %u",
					name_i, (unsigned)i, (unsigned)j);
				TEST_FAIL_MESSAGE(msg);
			}
		}
	}
}

/* ===================================================================
 * Runner
 * =================================================================== */

/* ===================================================================
 * SubGhzProtocolFlag_300 — 300 MHz protocol flag regression
 *
 * Bug context (300 MHz implementation, PR #171 follow-up):
 *   SubGhzProtocolFlag_300 was missing from the flag enum entirely.
 *   LINEAR_10BIT and LINEAR_DELTA3 were tagged with F_STATIC_MULTI
 *   (which implied 315 + 433 + 868 MHz) rather than being correctly
 *   identified as 300 MHz-only protocols.  This caused the brute force
 *   to always init the radio at 433.92 MHz even when "Linear 300" was
 *   selected, producing no signal at the correct frequency.
 * =================================================================== */

void test_linear_has_flag_300(void)
{
	int16_t idx = subghz_protocol_find_by_name("Linear");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);

	/* Linear operates at 300 MHz — flag must be set */
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_300, proto->flags);
}

void test_linear_has_no_433_flag(void)
{
	int16_t idx = subghz_protocol_find_by_name("Linear");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);

	/* Linear is a 300 MHz protocol — it must NOT claim 433 MHz capability */
	TEST_ASSERT_BITS_LOW(SubGhzProtocolFlag_433, proto->flags);
}

void test_linear_delta3_has_flag_300(void)
{
	int16_t idx = subghz_protocol_find_by_name("LinearDelta3");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);

	/* LinearDelta3 operates at 300 MHz — flag must be set */
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_300, proto->flags);
}

void test_princeton_has_flag_300(void)
{
	int16_t idx = subghz_protocol_find_by_name("Princeton");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);

	/* Princeton is multi-band including 300 MHz */
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_300, proto->flags);
	/* and still includes 433 MHz */
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_433, proto->flags);
}

void test_came_has_no_flag_300(void)
{
	int16_t idx = subghz_protocol_find_by_name("CAME");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);

	/* CAME is 433/868 MHz only — no 300 MHz or 315 MHz operation */
	TEST_ASSERT_BITS_LOW(SubGhzProtocolFlag_300, proto->flags);
	TEST_ASSERT_BITS_LOW(SubGhzProtocolFlag_315, proto->flags);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_433, proto->flags);
}

/* ===================================================================
 * Specific Momentum-phase protocol presence
 *
 * Verify that protocols added across Momentum porting phases are
 * registered and correctly categorised.
 * =================================================================== */

void test_find_magellan(void)
{
	int16_t idx = subghz_protocol_find_by_name("Magellan");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
	/* Magellan exists in both NA (319.5 MHz, within the 315-band) and
	 * EU (433 MHz) variants — both band flags are required.
	 * Regression: previously flagged 433-only, causing M1 to omit
	 * it from the 315-band picker and miss 319.5 MHz NA signals. */
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_433, proto->flags);
	TEST_ASSERT_BITS_HIGH_MESSAGE(SubGhzProtocolFlag_315, proto->flags,
		"Magellan must have Flag_315: NA sensors operate at 319.5 MHz (315-band)");
}

void test_find_marantec24(void)
{
	int16_t idx = subghz_protocol_find_by_name("Marantec24");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	/* Marantec24 is Static — must NOT be misidentified via substring match on "Marantec" */
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
}

void test_find_clemsa(void)
{
	int16_t idx = subghz_protocol_find_by_name("Clemsa");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
}

void test_find_centurion(void)
{
	int16_t idx = subghz_protocol_find_by_name("Centurion");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
}

void test_hitag2_rke_supports_verified_key_tx(void)
{
	const int16_t idx = subghz_protocol_find_by_name("Hitag2");
	TEST_ASSERT_EQUAL_INT16(HITAG2_RKE, idx);
	const SubGhzProtocolDef *proto = subghz_protocol_get(idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
	                      SubGhzProtocolFlag_Send, proto->flags);
	TEST_ASSERT_BITS_LOW(SubGhzProtocolFlag_PwmKeyReplay, proto->flags);
}

void test_fiat_v2_is_decode_save_only(void)
{
	int16_t idx = subghz_protocol_find_by_name("Fiat V2");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
		proto->flags);
	TEST_ASSERT_BITS_LOW(SubGhzProtocolFlag_PwmKeyReplay | SubGhzProtocolFlag_Send,
		proto->flags);
}

void test_honda_registry_metadata(void)
{
	static const struct {
		const char *name;
		uint32_t modulation;
		uint16_t min_bits;
	} expected[] = {
		{ "Honda Static", SubGhzProtocolFlag_FM, 64 },
		{ "Honda V1", SubGhzProtocolFlag_AM, 68 },
		{ "Honda V2", SubGhzProtocolFlag_FM, 81 },
	};

	for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
		int16_t idx = subghz_protocol_find_by_name(expected[i].name);
		TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);
		const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
		TEST_ASSERT_NOT_NULL(proto);
		TEST_ASSERT_EQUAL(SubGhzProtocolTypeDynamic, proto->type);
		TEST_ASSERT_EQUAL_UINT16(expected[i].min_bits,
			proto->timing.min_count_bit_for_found);
		TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
		                      SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
		                      expected[i].modulation, proto->flags);
		TEST_ASSERT_BITS_LOW(SubGhzProtocolFlag_PwmKeyReplay |
		                     SubGhzProtocolFlag_Send, proto->flags);
	}
}

void test_ford_registry_metadata(void)
{
	static const struct {
		const char *name;
		uint32_t modulation;
		uint16_t min_bits;
	} expected[] = {
		{ "Ford V0", SubGhzProtocolFlag_AM, 64 },
		{ "Ford V1", SubGhzProtocolFlag_FM, 136 },
		{ "Ford V2", SubGhzProtocolFlag_FM, 104 },
		{ "Ford V3", SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM, 104 },
	};

	for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
		int16_t idx = subghz_protocol_find_by_name(expected[i].name);
		TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);
		const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
		TEST_ASSERT_NOT_NULL(proto);
		TEST_ASSERT_EQUAL(SubGhzProtocolTypeDynamic, proto->type);
		TEST_ASSERT_EQUAL_UINT16(expected[i].min_bits,
			proto->timing.min_count_bit_for_found);
		TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
		                      SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
		                      expected[i].modulation, proto->flags);
		TEST_ASSERT_BITS_LOW(SubGhzProtocolFlag_PwmKeyReplay |
		                     SubGhzProtocolFlag_Send, proto->flags);
	}
}

void test_automotive_dual_band_and_modulation_metadata(void)
{
	static const struct {
		const char *name;
		uint32_t flags;
	} expected[] = {
		{ "Mazda V0", SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
		              SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM },
		{ "Kia V2", SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
		            SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM },
		{ "PSA", SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
		         SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM },
	};

	for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
		int16_t idx = subghz_protocol_find_by_name(expected[i].name);
		TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);
		const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
		TEST_ASSERT_NOT_NULL(proto);
		TEST_ASSERT_BITS_HIGH(expected[i].flags, proto->flags);
	}
}

void test_find_bett(void)
{
	int16_t idx = subghz_protocol_find_by_name("BETT");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
}

void test_find_legrand(void)
{
	int16_t idx = subghz_protocol_find_by_name("Legrand");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
}

void test_find_linear_delta3(void)
{
	int16_t idx = subghz_protocol_find_by_name("LinearDelta3");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_300, proto->flags);
}

void test_find_came_twee(void)
{
	int16_t idx = subghz_protocol_find_by_name("CAME TWEE");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	/* CAME TWEE is rolling/dynamic */
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeDynamic, proto->type);
}

void test_find_nice_flor_s(void)
{
	int16_t idx = subghz_protocol_find_by_name("Nice FloR-S");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeDynamic, proto->type);
}

void test_find_elplast(void)
{
	int16_t idx = subghz_protocol_find_by_name("Elplast");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
}

void test_find_keyfinder(void)
{
	int16_t idx = subghz_protocol_find_by_name("KeyFinder");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
}

void test_find_acurite_606tx(void)
{
	int16_t idx = subghz_protocol_find_by_name("Acurite_606TX");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeWeather, proto->type);
}

void test_find_acurite_5n1(void)
{
	int16_t idx = subghz_protocol_find_by_name("Acurite_5n1");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeWeather, proto->type);
	TEST_ASSERT_EQUAL_UINT16(64, proto->timing.min_count_bit_for_found);
}

void test_find_firecracker(void)
{
	/* FireCracker (CM17A) — X10 home-automation RF, 40-bit packet */
	int16_t idx = subghz_protocol_find_by_name("FireCracker");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);

	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
	TEST_ASSERT_EQUAL_UINT16(40, proto->timing.min_count_bit_for_found);
	/* CM17A/X10 uses a dedicated constant-short-HIGH encoder. */
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_AM,        proto->flags);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_Decodable, proto->flags);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
	                      proto->flags);
	/* Frequency: 315 and/or 433 MHz */
	uint32_t freq_flags = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433;
	TEST_ASSERT_TRUE_MESSAGE((proto->flags & freq_flags) != 0,
		"FireCracker must have at least one of 315/433 MHz flags");
}

void test_find_allstar_firefly(void)
{
	int16_t idx = subghz_protocol_find_by_name("Allstar Firefly");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, idx);
	const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
	TEST_ASSERT_NOT_NULL(proto);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeStatic, proto->type);
	TEST_ASSERT_EQUAL_UINT16(18, proto->timing.min_count_bit_for_found);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_315, proto->flags);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_Send, proto->flags);
}

/* ===================================================================
 * Protocol flag consistency rules
 *
 * Verify invariants that must hold across the entire registry:
 *  1. All Static AM protocols must have the Send flag (can be replayed).
 *  2. All Static AM protocols must have the Save flag.
 *  3. All Weather and TPMS protocols must NOT have the Send flag
 *     (sensor-only, cannot be replayed as commands).
 *  4. All Dynamic (rolling-code) protocols must NOT have the Send flag.
 *  5. All decodable protocols must have min_count_bit_for_found > 0.
 *  6. All AM protocols must declare at least one frequency band.
 * =================================================================== */

void test_static_protocols_have_send_flag(void)
{
	for (uint16_t i = 0; i < subghz_protocol_registry_count; i++)
	{
		const SubGhzProtocolDef *proto = subghz_protocol_get(i);
		if (!proto) continue;
		if (proto->type != SubGhzProtocolTypeStatic) continue;
		/* FM-only protocols (e.g. POCSAG, PCSG) are receive-only — skip */
		if (!(proto->flags & SubGhzProtocolFlag_AM)) continue;
		/* CM17A/X10 constant-short-HIGH PWM is incompatible with the generic
		 * OOK PWM encoder; FireCracker is decode/save-only until a dedicated
		 * TX encoder is added. */
		if (proto->name && strcmp(proto->name, "FireCracker") == 0) continue;

		char msg[128];
		snprintf(msg, sizeof(msg),
			"Static AM protocol '%s' is missing SubGhzProtocolFlag_Send",
			proto->name ? proto->name : "<null>");
		TEST_ASSERT_BITS_HIGH_MESSAGE(SubGhzProtocolFlag_Send, proto->flags, msg);
	}
}

void test_weather_protocols_have_no_send_flag(void)
{
	for (uint16_t i = 0; i < subghz_protocol_registry_count; i++)
	{
		const SubGhzProtocolDef *proto = subghz_protocol_get(i);
		if (!proto) continue;
		if (proto->type != SubGhzProtocolTypeWeather &&
		    proto->type != SubGhzProtocolTypeTPMS) continue;

		char msg[128];
		snprintf(msg, sizeof(msg),
			"Weather/TPMS protocol '%s' incorrectly has SubGhzProtocolFlag_Send",
			proto->name ? proto->name : "<null>");
		TEST_ASSERT_BITS_LOW_MESSAGE(SubGhzProtocolFlag_Send, proto->flags, msg);
	}
}

void test_dynamic_protocols_have_no_send_flag(void)
{
	for (uint16_t i = 0; i < subghz_protocol_registry_count; i++)
	{
		const SubGhzProtocolDef *proto = subghz_protocol_get(i);
		if (!proto) continue;
		if (proto->type != SubGhzProtocolTypeDynamic) continue;
		if (!proto->decode && (proto->flags & SubGhzProtocolFlag_Load)) continue;
		if (strcmp(proto->name, "Honda V6") == 0) continue;
		/* Dedicated verified-key fresh-frame encoders. */
		if (strcmp(proto->name, "Hitag2") == 0) continue;
		if (strcmp(proto->name, "Microchip-HCS361") == 0) continue;
		if (strcmp(proto->name, "Microchip-HCS362") == 0) continue;
		if (strcmp(proto->name, "CodeAlarm-FRDPC2002") == 0) continue;
		if (strcmp(proto->name, "MIC6SC2-CarRemote") == 0) continue;
		if (strcmp(proto->name, "Siemens-5WY72XX") == 0) continue;
		if (strcmp(proto->name, "Alps-FWB1U545") == 0) continue;
		if (strcmp(proto->name, "Cardin S508") == 0) continue;
		if (strcmp(proto->name, "Renault 1-Button") == 0) continue;
		if (strcmp(proto->name, "Kia Mobis") == 0) continue;
		if (strcmp(proto->name, "Kia Denso") == 0) continue;
		if (strcmp(proto->name, "Kia Forte") == 0) continue;
		if (strcmp(proto->name, "Honda V5") == 0) continue;
		if (strcmp(proto->name, "Honda-KR5V2X1X") == 0) continue;
		if (strcmp(proto->name, "Opel-Mokka") == 0) continue;
		if (strcmp(proto->name, "Continental-KR5V2X") == 0) continue;
		if (strcmp(proto->name, "Renault V2") == 0) continue;
		if (strcmp(proto->name, "Honda V7") == 0) continue;
		if (strcmp(proto->name, "Nidec RKE") == 0) continue;
		if (strcmp(proto->name, "VAG Polo") == 0) continue;
		if (strcmp(proto->name, "Honda V4") == 0) continue;
		if (strcmp(proto->name, "Fiat Ducato V0") == 0) continue;
		if (strcmp(proto->name, "BMW V2") == 0) continue;
		if (strcmp(proto->name, "GM RFA") == 0) continue;
		if (strcmp(proto->name, "Isuzu Rolling") == 0) continue;
		if (strcmp(proto->name, "Chevrolet V0") == 0) continue;
		if (strcmp(proto->name, "Subaru V2") == 0) continue;
		if (strcmp(proto->name, "Toyota (FoxFW)") == 0) continue;
		if (strcmp(proto->name, "Renault/xHorse V4") == 0) continue;
		if (strcmp(proto->name, "Honda V10") == 0) continue;
		if (strcmp(proto->name, "Honda V9") == 0) continue;
		if (strcmp(proto->name, "LDV V0") == 0) continue;
		if (strcmp(proto->name, "Volvo S40") == 0) continue;
		if (strcmp(proto->name, "BMW FZV") == 0) continue;
		if (strcmp(proto->name, "Nissan V0") == 0) continue;
		if (strcmp(proto->name, "Lexus UX") == 0) continue;
		if (strcmp(proto->name, "Lexus V0") == 0) continue;
		if (strcmp(proto->name, "HondaV2&V3") == 0) continue;
		if (strcmp(proto->name, "Elero") == 0) continue;
		if (strcmp(proto->name, "Somfy-IOHC") == 0) continue;
		if (strcmp(proto->name, "Opel V1") == 0) continue;
		if (strcmp(proto->name, "Opel V0") == 0) continue;
		if (strcmp(proto->name, "JLR V2") == 0) continue;

		char msg[128];
		snprintf(msg, sizeof(msg),
			"Dynamic protocol '%s' incorrectly has SubGhzProtocolFlag_Send",
			proto->name ? proto->name : "<null>");
		TEST_ASSERT_BITS_LOW_MESSAGE(SubGhzProtocolFlag_Send, proto->flags, msg);
	}
}

void test_decodable_protocols_have_nonzero_min_bits(void)
{
	for (uint16_t i = 0; i < subghz_protocol_registry_count; i++)
	{
		const SubGhzProtocolDef *proto = subghz_protocol_get(i);
		if (!proto) continue;
		if (!(proto->flags & SubGhzProtocolFlag_Decodable)) continue;
		if (!proto->decode) continue; /* no decoder → skip */

		char msg[128];
		snprintf(msg, sizeof(msg),
			"Decodable protocol '%s' has min_count_bit_for_found == 0",
			proto->name ? proto->name : "<null>");
		TEST_ASSERT_GREATER_THAN_UINT16_MESSAGE(0,
			proto->timing.min_count_bit_for_found, msg);
	}
}

void test_static_protocols_have_save_flag(void)
{
	for (uint16_t i = 0; i < subghz_protocol_registry_count; i++)
	{
		const SubGhzProtocolDef *proto = subghz_protocol_get(i);
		if (!proto) continue;
		if (proto->type != SubGhzProtocolTypeStatic) continue;
		/* FM-only protocols (e.g. POCSAG, PCSG) are receive-only — skip */
		if (!(proto->flags & SubGhzProtocolFlag_AM)) continue;

		char msg[128];
		snprintf(msg, sizeof(msg),
			"Static AM protocol '%s' is missing Save flag",
			proto->name ? proto->name : "<null>");
		TEST_ASSERT_BITS_HIGH_MESSAGE(SubGhzProtocolFlag_Save, proto->flags, msg);
	}
}

void test_am_protocols_have_frequency_flags(void)
{
	/* All AM protocols must specify at least one frequency band */
	const uint32_t any_freq = SubGhzProtocolFlag_300 | SubGhzProtocolFlag_315 |
	                           SubGhzProtocolFlag_433 | SubGhzProtocolFlag_868;
	for (uint16_t i = 0; i < subghz_protocol_registry_count; i++)
	{
		const SubGhzProtocolDef *proto = subghz_protocol_get(i);
		if (!proto) continue;
		if (!(proto->flags & SubGhzProtocolFlag_AM)) continue;

		char msg[128];
		snprintf(msg, sizeof(msg),
			"AM protocol '%s' has no frequency band flag (300/315/433/868)",
			proto->name ? proto->name : "<null>");
		TEST_ASSERT_TRUE_MESSAGE((proto->flags & any_freq) != 0, msg);
	}
}

/* ===================================================================
 * Protocol frequency-to-preset coverage check
 *
 * Root cause of the Magellan/319.5 MHz bug: a protocol's nominal
 * operating frequency was not in the freq preset table, so the user
 * had no way to tune the M1 radio to that channel.
 *
 * The test below checks a curated table of known protocol↔frequency
 * mappings and verifies that every frequency in the table is present
 * in subghz_freq_presets[].  Adding a new protocol that operates at
 * an exotic frequency without adding the preset will fail here.
 * =================================================================== */

/* Helper: search for hz in the preset table, return index or -1 */
static int registry_test_find_preset(uint32_t hz)
{
	for (uint32_t i = 0; i < SUBGHZ_FREQ_PRESET_COUNT; i++)
	{
		if (subghz_freq_presets[i].freq_hz == hz)
			return (int)i;
	}
	return -1;
}

typedef struct {
	const char *protocol_name;
	uint32_t    freq_hz;
	const char *note;
} ProtoFreqEntry;

/* Well-known protocol→frequency pairs.  If a protocol's nominal
 * frequency is not in the preset table, M1 cannot receive or emulate
 * Flipper .sub files for that protocol.
 *
 * Add entries here when porting new protocols. */
static const ProtoFreqEntry known_proto_freqs[] = {
	/* NA 315-band garage/gate */
	{ "Princeton",       315000000UL, "NA garage remotes" },
	{ "CAME",            433920000UL, "EU gate" },
	{ "Nice FLO",        433920000UL, "EU gate" },
	{ "KeeLoq",          433920000UL, "EU KeeLoq remotes" },
	/* Magellan/GE/Interlogix NA security sensors */
	{ "Allstar Firefly", 318000000UL, "Allstar 318ALD31K gate remote" },
	{ "Magellan",        319500000UL, "NA security sensor (319.5 MHz)" },
	{ "Magellan",        433920000UL, "EU security sensor" },
	/* 868 MHz EU ISM */
	{ "Somfy Telis",     433420000UL, "Somfy EU roller shutters" },
	/* 300-band */
	{ "Linear",          300000000UL, "Linear 300 MHz" },
	/* Nord ICE EU gate/garage */
	{ "Nord ICE",        433920000UL, "EU gate/garage remote" },
	{ "PPA",             433920000UL, "PPA gate/garage remote" },
	{ "Freezer",         433920000UL, "Freezer gate remote" },
	{ "Faac TM",         433920000UL, "Faac TM EU gate remote" },
	{ "Faac TM",         868350000UL, "Faac TM 868 MHz gate remote" },
	{ "Proteco",         433920000UL, "Proteco gate remote" },
	{ "Doorbell32",      433920000UL, "Doorbell32 fixed-code remote" },
	{ "KeyFinder2",      433920000UL, "KeyFinder2 remote" },
	{ "HT680",           433920000UL, "Holtek HT680 remote" },
	{ "Prastel",         433920000UL, "Prastel rolling-code gate" },
	{ "Telcoma/Cardin EDGE", 433920000UL, "Telcoma/Cardin EDGE remote" },
	{ "Cardin S508",     868350000UL, "Cardin S508 rolling-code gate" },
	{ "BelKorn",         433920000UL, "BelKorn rolling-code gate" },
	{ "Urmet",           433920000UL, "Urmet PPM-USART remote" },
	{ "Elero",           869400000UL, "Elero FSK PCM blind remote" },
	{ "Somfy-IOHC",      868350000UL, "Somfy io-homecontrol remote" },
	{ "RojaFlex-Remote", 433920000UL, "RojaFlex FSK shutter remote" },
	{ "Microchip-HCS361", 315000000UL, "HCS361 KeeLoq remote" },
	{ "Microchip-HCS362", 315000000UL, "HCS362 KeeLoq remote" },
	{ "Cham_Tristate",   315000000UL, "Chamberlain NA tri-state remote" },
	{ "Cham_Tristate",   390000000UL, "Chamberlain 390 MHz tri-state remote" },
	{ "Cham_Tristate",   433920000UL, "Chamberlain EU tri-state remote" },
	/* ProtoPirate Honda automotive remotes */
	{ "Honda Static",    315000000UL, "Honda NA remote" },
	{ "Honda Static",    433920000UL, "Honda EU remote" },
	{ "Honda V1",        315000000UL, "Honda V1 NA remote" },
	{ "Honda V1",        433920000UL, "Honda V1 EU remote" },
	{ "Honda V2",        315000000UL, "Honda V2 NA remote" },
	{ "Honda V2",        433920000UL, "Honda V2 EU remote" },
	/* ProtoPirate Ford automotive remotes */
	{ "Ford V0",         315000000UL, "Ford V0 NA remote" },
	{ "Ford V0",         433920000UL, "Ford V0 EU remote" },
	{ "Ford V1",         315000000UL, "Ford V1 NA remote" },
	{ "Ford V1",         433920000UL, "Ford V1 EU remote" },
	{ "JLR V2",          315000000UL, "JLR V2 NA remote" },
	{ "JLR V2",          433920000UL, "JLR V2 EU remote" },
	{ "Ford V2",         315000000UL, "Ford V2 NA remote" },
	{ "Ford V2",         433920000UL, "Ford V2 EU remote" },
	{ "Ford V2",         434250000UL, "Ford V2 EU 434.25 MHz remote" },
	{ "Ford V3",         315000000UL, "Ford V3 US remote" },
	{ "Ford V3",         434250000UL, "Ford V3 EU remote" },
	{ "PSA",             315000000UL, "PSA NA remote" },
	{ "Renault V2",      315000000UL, "Renault V2 NA remote" },
	{ "Renault V2",      433920000UL, "Renault V2 EU remote" },
	{ "Hyundai/Kia RIO", 433920000UL, "Hyundai/Kia RIO reference remote" },
	{ "SantaFe 13-16",   433920000UL, "SantaFe reference remote" },
	{ "MARELLI",         433920000UL, "MARELLI saved-key replay" },
	{ "VAG Polo",        315000000UL, "VW Atlas NA remote" },
	{ "VAG Polo",        433920000UL, "VW Polo EU remote" },
	{ "Fiat Ducato V0",  315000000UL, "Ducato NA reference" },
	{ "Fiat Ducato V0",  433920000UL, "Ducato EU remote" },
	{ "Honda V6",        313850000UL, "Honda V6 NA remote" },
	{ "Honda V6",        433920000UL, "Honda V6 EU remote" },
	{ "Honda V4",        315000000UL, "Honda V4 NA remote" },
	{ "Honda V4",        433920000UL, "Honda V4 EU remote" },
	{ "Honda V7",        315000000UL, "Honda V7 NA remote" },
	{ "Honda V7",        433920000UL, "Honda V7 EU remote" },
	{ "Honda V9",        315000000UL, "Honda V9 NA remote" },
	{ "Honda V9",        433920000UL, "Honda V9 EU remote" },
	{ "HondaV2&V3",     433920000UL, "Honda V2/V3 FSK remote" },
	{ "Continental-KR5V2X", 313850000UL, "Continental KR5V2X remote" },
	{ "Continental-KR5V2X", 433920000UL, "Continental capture compatibility" },
	{ "Honda V10",       315000000UL, "Honda V10 NA remote" },
	{ "Honda V10",       433920000UL, "Honda V10 EU remote" },
	{ "Mitsubishi V1",   315000000UL, "Mitsubishi V1 NA remote" },
	{ "Mitsubishi V1",   433920000UL, "Mitsubishi V1 EU remote" },
	{ "Mazda V2",        315000000UL, "Mazda V2 NA remote" },
	{ "Mazda V2",        433920000UL, "Mazda V2 EU remote" },
	{ "Renault V1 (ARF)", 315000000UL, "Renault ARF NA remote" },
	{ "Renault V1 (ARF)", 433920000UL, "Renault ARF EU remote" },
	{ "Renault V1 (ARF)", 868350000UL, "Renault ARF 868 remote" },
	{ "Datsun Lada",     433920000UL, "Datsun Lada remote" },
	{ "Renault/xHorse V4", 315000000UL, "xHorse NA remote" },
	{ "Renault/xHorse V4", 433920000UL, "xHorse EU remote" },
	{ "Opel Rolling",    433889000UL, "Opel Rolling reference" },
	{ "Volvo S40",       433920000UL, "Volvo S40 reference" },
	{ "Lexus UX",        433657070UL, "Lexus UX reference" },
	{ "PSA 2-Button",    433889000UL, "PSA two-button reference" },
	{ "VW-1",            433920000UL, "VW-1 reference" },
	{ "LDV V0",          315000000UL, "LDV NA remote" },
	{ "LDV V0",          433920000UL, "LDV EU remote" },
	{ "Lexus V0",        315000000UL, "Lexus V0 NA remote" },
	{ "Lexus V0",        433920000UL, "Lexus V0 EU remote" },
	{ "Mazda V1",        315000000UL, "Mazda V1 NA remote" },
	{ "Mazda V1",        433920000UL, "Mazda V1 EU remote" },
	{ "BMW FZV",         315000000UL, "BMW FZV NA remote" },
	{ "BMW FZV",         433920000UL, "BMW FZV EU remote" },
	{ "Nissan V0",       315000000UL, "Nissan V0 NA remote" },
	{ "Nissan V0",       433920000UL, "Nissan V0 EU remote" },
	{ "Toyota (FoxFW)",  315000000UL, "Toyota FoxFW NA remote" },
	{ "Toyota (FoxFW)",  433920000UL, "Toyota FoxFW EU remote" },
	{ "BMW V2",          315000000UL, "BMW V2 NA remote" },
	{ "BMW V2",          433920000UL, "BMW V2 EU remote" },
	{ "BMW/Mini V3",     315000000UL, "BMW V3 NA remote" },
	{ "BMW/Mini V3",     433920000UL, "BMW V3 EU remote" },
	{ "Audi V3",         315000000UL, "Audi V3 NA remote" },
	{ "Audi V3",         433920000UL, "Audi V3 EU remote" },
	{ "BMW CAS3",        315000000UL, "BMW CAS3 NA remote" },
	{ "BMW CAS3",        433920000UL, "BMW CAS3 EU remote" },
	{ "BMW CAS3",        868350000UL, "BMW CAS3 868 remote" },
	{ "Suzuki TS002",    433920000UL, "Suzuki TS002 reference" },
};

void test_known_protocol_freqs_have_presets(void)
{
	uint32_t entry_count = (uint32_t)(
		sizeof(known_proto_freqs) / sizeof(known_proto_freqs[0]));

	for (uint32_t i = 0; i < entry_count; i++)
	{
		const ProtoFreqEntry *e = &known_proto_freqs[i];

		/* Only check protocols that are actually registered */
		if (subghz_protocol_find_by_name(e->protocol_name) < 0)
			continue;

		char msg[160];
		snprintf(msg, sizeof(msg),
			"Protocol '%s' (%s) requires freq %lu Hz which is NOT in the "
			"preset table — users cannot tune to this frequency",
			e->protocol_name, e->note, (unsigned long)e->freq_hz);

		int preset_idx = registry_test_find_preset(e->freq_hz);
		TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, preset_idx, msg);
	}
}

void test_flipper_and_legacy_protocol_name_aliases(void)
{
	static const char *const pairs[][2] = {
		{ "Acurite 592TXR", "Acurite_592TXR" },
		{ "Ditec GOL4", "DITEC_GOL4" },
		{ "Faac SLH", "FAAC SLH" },
		{ "Ambient_Weather", "Ambient Weather" },
		{ "ThermoPRO-TX4", "ThermoPro TX-4" },
		{ "Oregon-v1", "Oregon_V1" },
		{ "TX8300", "TX_8300" },
		{ "EMOS E601x", "Emos_E601x" },
		{ "Auriol HG06061", "Auriol_HG0601A" },
		{ "inFactory-TH", "Infactory" },
		{ "TX141THBv2", "LaCrosse_TX141THBv2" },
		{ "Oregon2", "Oregon v2" },
	};
	for (uint32_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++)
	{
		int16_t canonical = subghz_protocol_find_by_name(pairs[i][0]);
		int16_t legacy = subghz_protocol_find_by_name(pairs[i][1]);
		TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, canonical);
		TEST_ASSERT_EQUAL_INT16(canonical, legacy);
	}
	TEST_ASSERT_EQUAL_INT16(HONEYWELL,
		subghz_protocol_find_by_name("Honeywell Sec"));
}

void test_protocol_timing_regressions(void)
{
    static const struct {
        uint16_t protocol;
        uint16_t te_short;
        uint16_t te_long;
        uint16_t te_delta;
        uint16_t bits;
    } expected[] = {
        {BETT, 340, 2000, 150, 18},
        {CLEMSA, 385, 2695, 150, 18},
        {CAME_ATOMO, 600, 1200, 250, 62},
        {CAME_TWEE, 500, 1000, 250, 54},
        {DOITRAND, 400, 1100, 150, 37},
        {DOOYA, 366, 733, 120, 40},
        {MASTERCODE, 1072, 2145, 150, 36},
        {MEGACODE, 1000, 1000, 200, 24},
        {HONEYWELL, 143, 280, 51, 64},
        {AMBIENT_WEATHER, 500, 1000, 120, 48},
        {GT_WT03, 285, 570, 120, 41},
        {NEXUS_TH, 490, 1980, 150, 36},
        {SOLIGHT_TE44, 490, 3000, 150, 36},
        {LACROSSE_TX141THBV2, 208, 417, 120, 40},
        {BRESSER_5IN1, 124, 124, 60, 208},
        {BRESSER_6IN1, 124, 124, 60, 144},
        {ALUTECH_AT4N, 400, 800, 140, 72},
        {LINEAR_10BIT, 500, 1500, 350, 10},
        {KEELOQ, 400, 800, 180, 64},
        {HORMANN, 500, 1000, 200, 44},
        {MARANTEC, 1000, 2000, 200, 49},
        {STAR_LINE, 250, 500, 120, 64},
        {SMC5326, 300, 900, 200, 25},
        {POWER_SMART, 225, 450, 100, 64},
        {IDO, 450, 1450, 150, 48},
        {INFACTORY, 500, 2000, 150, 40},
        {DICKERT_MAHS, 400, 800, 100, 36},
        {HOLLARM, 200, 1000, 200, 42},
        {HOLTEK_BASE, 430, 870, 100, 40},
        {INTERTECHNO_V3, 275, 1375, 150, 32},
        {KIA_SEED, 250, 500, 100, 61},
        {LEGRAND, 375, 1125, 150, 18},
        {LINEAR_DELTA3, 500, 2000, 150, 8},
        {MARANTEC24, 800, 1600, 200, 24},
        {NERO_SKETCH, 330, 660, 150, 40},
        {PHOENIX_V2, 427, 853, 100, 52},
        {SECURITY_PLUS_20, 250, 500, 110, 62},
        {OREGON_V2, 500, 1000, 200, 32},
        {ACURITE, 200, 400, 90, 56},
        {LACROSSE_TX, 550, 1300, 120, 40},
        {FAAC_SLH, 255, 595, 100, 64},
        {SOMFY_TELIS, 640, 1280, 250, 56},
    };

    for (uint8_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++)
    {
        const SubGhzProtocolDef *proto = subghz_protocol_get(expected[i].protocol);
        TEST_ASSERT_NOT_NULL(proto);
        TEST_ASSERT_EQUAL_UINT16(expected[i].te_short, proto->timing.te_short);
        TEST_ASSERT_EQUAL_UINT16(expected[i].te_long, proto->timing.te_long);
        TEST_ASSERT_EQUAL_UINT16(expected[i].te_delta, proto->timing.te_delta);
        TEST_ASSERT_EQUAL_UINT16(expected[i].bits, proto->timing.min_count_bit_for_found);
    }
}

void test_protocol_info_renderers_wired(void)
{
	TEST_ASSERT_EQUAL_PTR(subghz_signal_format_nice_flor_s_info,
		subghz_protocol_get_string_fn(NICE_FLOR_S));
	TEST_ASSERT_EQUAL_PTR(subghz_signal_format_came_atomo_info,
		subghz_protocol_get_string_fn(CAME_ATOMO));
	TEST_ASSERT_EQUAL_PTR(subghz_signal_format_alutech_at_4n_info,
		subghz_protocol_get_string_fn(ALUTECH_AT4N));
	TEST_ASSERT_EQUAL_PTR(subghz_signal_format_phoenix_v2_info,
		subghz_protocol_get_string_fn(PHOENIX_V2));
	TEST_ASSERT_NULL(subghz_protocol_get_string_fn(PRINCETON));
	TEST_ASSERT_NULL(subghz_protocol_get_string_fn(subghz_protocol_registry_count));
}

void test_bmw_fzv_precedes_nissan_v0(void)
{
	const int16_t bmw = subghz_protocol_find_by_name("BMW FZV");
	const int16_t nissan = subghz_protocol_find_by_name("Nissan V0");
	TEST_ASSERT_GREATER_OR_EQUAL_INT(0, bmw);
	TEST_ASSERT_LESS_THAN_INT(nissan, bmw);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
		subghz_protocol_get((uint16_t)bmw)->flags);
	TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
		subghz_protocol_get((uint16_t)nissan)->flags);
}

void test_exact_replay_registry_metadata(void)
{
	const char *names[] = {"Lexus UX", "Lexus V0", "HondaV2&V3", "RojaFlex-Remote", "Elero", "Somfy-IOHC", "Opel V1", "Opel V0", "JLR V2"};
	for (uint8_t i = 0; i < 9u; i++) {
		const int16_t idx = subghz_protocol_find_by_name(names[i]);
		TEST_ASSERT_GREATER_OR_EQUAL_INT(0, idx);
		const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)idx);
		TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
		                      SubGhzProtocolFlag_Send, proto->flags);
		TEST_ASSERT_BITS_LOW(SubGhzProtocolFlag_PwmKeyReplay, proto->flags);
	}
}

static void test_protocol_descriptor_is_compact(void)
{
	const size_t unpacked = 2u * sizeof(void *) + sizeof(SubGhzBlockConst) + sizeof(uint16_t);
	const size_t aligned = (unpacked + sizeof(void *) - 1u) & ~(sizeof(void *) - 1u);
	TEST_ASSERT_EQUAL_UINT32(aligned, sizeof(SubGhzProtocolDef));
#if defined(__arm__)
	TEST_ASSERT_EQUAL_UINT32(20u, sizeof(SubGhzProtocolDef));
#endif
	SubGhzProtocolDef compact = {
		.flags = SubGhzProtocolFlag_PwmKeyReplay,
		.type = SubGhzProtocolTypeTPMS,
		.filter = SubGhzProtocolFilter_Industrial,
	};
	TEST_ASSERT_EQUAL_UINT32(SubGhzProtocolFlag_PwmKeyReplay, compact.flags);
	TEST_ASSERT_EQUAL(SubGhzProtocolTypeTPMS, compact.type);
	TEST_ASSERT_EQUAL(SubGhzProtocolFilter_Industrial, compact.filter);
}

void test_princeton_offline_through_real_registry(void)
{
	static const uint16_t captured[48] = {
		139, 374, 355, 138, 137, 346, 361, 132, 139, 362, 385, 104,
		143, 342, 387, 140, 105, 388, 359, 124, 129, 372, 377, 126,
		127, 344, 377, 126, 121, 396, 383, 104, 141, 342, 123, 374,
		127, 374, 127, 370, 127, 370, 127, 372, 383, 106, 371, 134,
	};
	int16_t samples[49];
	for (uint8_t i = 0; i < 48; i++)
		samples[i] = i % 2 == 0 ? captured[i] : -(int16_t)captured[i];
	samples[48] = -10000;
	SubGhzRawDecodeResult results[4];
	const int16_t princeton = subghz_protocol_find_by_name("Princeton");
	TEST_ASSERT_GREATER_OR_EQUAL_INT16(0, princeton);
	subghz_protocols_list[princeton].te_tolerance = 30;
	subghz_protocols_list[princeton].data_bits = 24;
	uint8_t count = subghz_decode_raw_offline(samples, 49, 433920000,
	        results, 4, subghz_registry_decode_try_fn, NULL);
	TEST_ASSERT_GREATER_THAN_UINT8(0, count);
	TEST_ASSERT_EQUAL_HEX32(0x555503, results[0].key);
	TEST_ASSERT_EQUAL_STRING("Princeton",
	        subghz_protocol_get_name(results[0].protocol));
}

int main(void)
{
	UNITY_BEGIN();
	RUN_TEST(test_princeton_offline_through_real_registry);

	/* Protocol lookup by name */
	RUN_TEST(test_find_princeton);
	RUN_TEST(test_find_keeloq);
	RUN_TEST(test_find_came);
	RUN_TEST(test_find_nice_flo);
	RUN_TEST(test_find_holtek);
	RUN_TEST(test_find_security_plus);
	RUN_TEST(test_security_plus_and_chamberlain_names_are_distinct);
	RUN_TEST(test_find_marantec_exact);
	RUN_TEST(test_find_weather_protocol);
	RUN_TEST(test_is_weather_matches_registry_type);
	RUN_TEST(test_is_weather_true_for_known_weather);
	RUN_TEST(test_is_weather_false_for_non_weather);
	RUN_TEST(test_is_weather_false_for_out_of_range);
	RUN_TEST(test_is_tpms_matches_registry_type);
	RUN_TEST(test_is_tpms_false_for_out_of_range);
	RUN_TEST(test_marelli_is_file_only);
	RUN_TEST(test_find_not_found);
	RUN_TEST(test_find_null);
	RUN_TEST(test_find_case_insensitive);
	RUN_TEST(test_find_case_insensitive_mixed);
	RUN_TEST(test_find_case_insensitive_keeloq);

	/* Index-based access */
	RUN_TEST(test_get_valid_index);
	RUN_TEST(test_get_out_of_range);

	/* Name-by-index access */
	RUN_TEST(test_get_name_valid);
	RUN_TEST(test_get_name_out_of_range);

	/* Registry consistency */
	RUN_TEST(test_registry_consistency);
	RUN_TEST(test_registry_no_unintentional_duplicates);

	/* SubGhzProtocolFlag_300 — 300 MHz flag regression */
	RUN_TEST(test_linear_has_flag_300);
	RUN_TEST(test_linear_has_no_433_flag);
	RUN_TEST(test_linear_delta3_has_flag_300);
	RUN_TEST(test_princeton_has_flag_300);
	RUN_TEST(test_came_has_no_flag_300);

	/* Momentum-phase protocol presence */
	RUN_TEST(test_find_magellan);
	RUN_TEST(test_find_marantec24);
	RUN_TEST(test_find_clemsa);
	RUN_TEST(test_find_centurion);
	RUN_TEST(test_hitag2_rke_supports_verified_key_tx);
	RUN_TEST(test_fiat_v2_is_decode_save_only);
	RUN_TEST(test_honda_registry_metadata);
	RUN_TEST(test_ford_registry_metadata);
	RUN_TEST(test_automotive_dual_band_and_modulation_metadata);
	RUN_TEST(test_find_bett);
	RUN_TEST(test_find_legrand);
	RUN_TEST(test_find_linear_delta3);
	RUN_TEST(test_find_came_twee);
	RUN_TEST(test_find_nice_flor_s);
	RUN_TEST(test_find_elplast);
	RUN_TEST(test_find_keyfinder);
	RUN_TEST(test_find_acurite_606tx);
	RUN_TEST(test_find_acurite_5n1);
	RUN_TEST(test_find_firecracker);
	RUN_TEST(test_find_allstar_firefly);

	/* Protocol flag consistency rules */
	RUN_TEST(test_static_protocols_have_send_flag);
	RUN_TEST(test_weather_protocols_have_no_send_flag);
	RUN_TEST(test_dynamic_protocols_have_no_send_flag);
	RUN_TEST(test_decodable_protocols_have_nonzero_min_bits);
	RUN_TEST(test_static_protocols_have_save_flag);
	RUN_TEST(test_am_protocols_have_frequency_flags);

	/* Protocol-to-freq-preset coverage — prevents "missing frequency" bugs */
	RUN_TEST(test_known_protocol_freqs_have_presets);
	RUN_TEST(test_bmw_fzv_precedes_nissan_v0);
	RUN_TEST(test_exact_replay_registry_metadata);
	RUN_TEST(test_flipper_and_legacy_protocol_name_aliases);
	RUN_TEST(test_protocol_info_renderers_wired);
	RUN_TEST(test_protocol_timing_regressions);
	RUN_TEST(test_protocol_descriptor_is_compact);

	return UNITY_END();
}
