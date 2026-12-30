/* See COPYING.txt for license details. */

/**
 * test_ir_signal_record.c
 *
 * Unit tests for the pure-logic helpers in ir_signal_record.h / ir_signal_record.c:
 *   ir_map_flipper_protocol()  — Flipper protocol name → IRMP protocol ID
 *   ir_is_ir_file()            — ".ir" extension check
 *   ir_path_append()           — path component append with buffer-size guard
 *   ir_path_go_up()            — navigate one level up in a path
 *   ir_str_contains_icase()    — case-insensitive substring search
 *   ir_parse_int32_array()     — space-separated signed int32 string → array
 *
 * Build:
 *   cmake -B build-tests -S tests && cmake --build build-tests
 *   ctest --test-dir build-tests --output-on-failure
 */

#include "unity.h"
#include "ir_signal_record.h"
#include "m1_ir_universal.h"
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

void setUp(void)    {}
void tearDown(void) {}

/* =========================================================================
 * ir_map_flipper_protocol() — Flipper protocol name → IRMP protocol ID
 * =========================================================================*/

void test_protocol_nec(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_NEC_PROTOCOL, ir_map_flipper_protocol("NEC"));
}

void test_protocol_necext(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_NEC_PROTOCOL, ir_map_flipper_protocol("NECext"));
}

void test_protocol_samsung48(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_SAMSUNG48_PROTOCOL, ir_map_flipper_protocol("Samsung48"));
}

void test_protocol_samsung32(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_SAMSUNG32_PROTOCOL, ir_map_flipper_protocol("Samsung32"));
	TEST_ASSERT_EQUAL_UINT8(IRMP_SAMSUNG32_PROTOCOL, ir_map_flipper_protocol("Samsung"));
}

void test_protocol_rc5(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_RC5_PROTOCOL, ir_map_flipper_protocol("RC5"));
	TEST_ASSERT_EQUAL_UINT8(IRMP_RC5_PROTOCOL, ir_map_flipper_protocol("RC5X"));
}

void test_protocol_rc6(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_RC6_PROTOCOL, ir_map_flipper_protocol("RC6"));
}

void test_protocol_sony_variants(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_SIRCS_PROTOCOL, ir_map_flipper_protocol("Sony12"));
	TEST_ASSERT_EQUAL_UINT8(IRMP_SIRCS_PROTOCOL, ir_map_flipper_protocol("Sony15"));
	TEST_ASSERT_EQUAL_UINT8(IRMP_SIRCS_PROTOCOL, ir_map_flipper_protocol("Sony20"));
	TEST_ASSERT_EQUAL_UINT8(IRMP_SIRCS_PROTOCOL, ir_map_flipper_protocol("SIRC"));
	TEST_ASSERT_EQUAL_UINT8(IRMP_SIRCS_PROTOCOL, ir_map_flipper_protocol("SIRC15"));
	TEST_ASSERT_EQUAL_UINT8(IRMP_SIRCS_PROTOCOL, ir_map_flipper_protocol("SIRC20"));
}

void test_protocol_kaseikyo(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_KASEIKYO_PROTOCOL, ir_map_flipper_protocol("Kaseikyo"));
	TEST_ASSERT_EQUAL_UINT8(IRMP_KASEIKYO_PROTOCOL, ir_map_flipper_protocol("Panasonic"));
}

void test_protocol_nec42(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_NEC42_PROTOCOL, ir_map_flipper_protocol("NEC42"));
	TEST_ASSERT_EQUAL_UINT8(IRMP_NEC42_PROTOCOL, ir_map_flipper_protocol("NEC42ext"));
}

void test_protocol_nec16(void)
{
	/* NEC16 (IRMP protocol 27) was missing from the table. */
	TEST_ASSERT_EQUAL_UINT8(IRMP_NEC16_PROTOCOL, ir_map_flipper_protocol("NEC16"));
}

void test_protocol_denon(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_DENON_PROTOCOL, ir_map_flipper_protocol("Denon"));
	TEST_ASSERT_EQUAL_UINT8(IRMP_DENON_PROTOCOL, ir_map_flipper_protocol("Sharp"));
}

void test_protocol_jvc(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_JVC_PROTOCOL, ir_map_flipper_protocol("JVC"));
}

void test_protocol_lg(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_LGAIR_PROTOCOL, ir_map_flipper_protocol("LG"));
}

void test_protocol_pioneer(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_PIONEER_PROTOCOL, ir_map_flipper_protocol("Pioneer"));
}

void test_protocol_apple(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_APPLE_PROTOCOL, ir_map_flipper_protocol("Apple"));
}

void test_protocol_bose(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_BOSE_PROTOCOL, ir_map_flipper_protocol("Bose"));
}

void test_protocol_nokia(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_NOKIA_PROTOCOL, ir_map_flipper_protocol("Nokia"));
}

void test_protocol_rca(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_RCA_PROTOCOL, ir_map_flipper_protocol("RCA"));
}

void test_protocol_rcmm(void)
{
	TEST_ASSERT_EQUAL_UINT8(IRMP_RCMM32_PROTOCOL, ir_map_flipper_protocol("RCMM"));
}

void test_protocol_unknown_returns_zero(void)
{
	TEST_ASSERT_EQUAL_UINT8(0, ir_map_flipper_protocol("UnknownProto"));
	TEST_ASSERT_EQUAL_UINT8(0, ir_map_flipper_protocol(""));
}

void test_protocol_null_returns_zero(void)
{
	TEST_ASSERT_EQUAL_UINT8(0, ir_map_flipper_protocol(NULL));
}

void test_protocol_case_sensitive(void)
{
	/* Protocol names are case-sensitive in Flipper files */
	TEST_ASSERT_EQUAL_UINT8(0, ir_map_flipper_protocol("nec"));
	TEST_ASSERT_EQUAL_UINT8(0, ir_map_flipper_protocol("rc5"));
	TEST_ASSERT_EQUAL_UINT8(0, ir_map_flipper_protocol("SAMSUNG"));
}

void test_cli_rx_parses_only_bounded_listener_forms(void)
{
	bool raw = true;
	TEST_ASSERT_TRUE(ir_cli_parse_rx("ir rx", &raw));
	TEST_ASSERT_FALSE(raw);
	TEST_ASSERT_TRUE(ir_cli_parse_rx("ir rx raw", &raw));
	TEST_ASSERT_TRUE(raw);
	TEST_ASSERT_FALSE(ir_cli_parse_rx("ir rx RAW", &raw));
	TEST_ASSERT_FALSE(ir_cli_parse_rx("ir rx raw extra", &raw));
	TEST_ASSERT_FALSE(ir_cli_parse_rx(NULL, &raw));
	TEST_ASSERT_FALSE(ir_cli_parse_rx("ir rx", NULL));
}

void test_cli_tx_parses_momentum_nec(void)
{
	IRMP_DATA data = {0};
	TEST_ASSERT_TRUE(ir_cli_parse_tx("ir tx NEC 07 02", &data));
	TEST_ASSERT_EQUAL_UINT8(IRMP_NEC_PROTOCOL, data.protocol);
	TEST_ASSERT_EQUAL_HEX16(0x0007, data.address);
	TEST_ASSERT_EQUAL_HEX16(0x0002, data.command);
	TEST_ASSERT_EQUAL_UINT8(0, data.flags);
}

void test_cli_tx_accepts_hex_prefix_and_max_values(void)
{
	IRMP_DATA data = {0};
	TEST_ASSERT_TRUE(ir_cli_parse_tx("ir tx Samsung32 0xFFFF 0xffff", &data));
	TEST_ASSERT_EQUAL_UINT8(IRMP_SAMSUNG32_PROTOCOL, data.protocol);
	TEST_ASSERT_EQUAL_HEX16(0xFFFF, data.address);
	TEST_ASSERT_EQUAL_HEX16(0xFFFF, data.command);
}

void test_cli_tx_rejects_unknown_and_wrong_case_protocol(void)
{
	IRMP_DATA data = {0};
	TEST_ASSERT_FALSE(ir_cli_parse_tx("ir tx Unknown 1 2", &data));
	TEST_ASSERT_FALSE(ir_cli_parse_tx("ir tx nec 1 2", &data));
}

void test_cli_tx_rejects_missing_and_trailing_arguments(void)
{
	IRMP_DATA data = {0};
	TEST_ASSERT_FALSE(ir_cli_parse_tx("ir tx NEC 1", &data));
	TEST_ASSERT_FALSE(ir_cli_parse_tx("ir tx NEC 1 2 repeat", &data));
	TEST_ASSERT_FALSE(ir_cli_parse_tx("ir tx NEC 1+2", &data));
	TEST_ASSERT_FALSE(ir_cli_parse_tx("mtest 40 2 1 2 0", &data));
}

void test_cli_tx_rejects_overflow_and_non_hex(void)
{
	IRMP_DATA data = {0};
	TEST_ASSERT_FALSE(ir_cli_parse_tx("ir tx NEC 10000 2", &data));
	TEST_ASSERT_FALSE(ir_cli_parse_tx("ir tx NEC 1 10000", &data));
	TEST_ASSERT_FALSE(ir_cli_parse_tx("ir tx NEC xyz 2", &data));
}

void test_cli_tx_rejects_null_and_does_not_write_on_failure(void)
{
	IRMP_DATA data = { .protocol = 2, .address = 3, .command = 4, .flags = 5 };
	TEST_ASSERT_FALSE(ir_cli_parse_tx(NULL, &data));
	TEST_ASSERT_FALSE(ir_cli_parse_tx("ir tx NEC 1 2", NULL));
	TEST_ASSERT_FALSE(ir_cli_parse_tx("ir tx NEC nope 2", &data));
	TEST_ASSERT_EQUAL_UINT8(2, data.protocol);
	TEST_ASSERT_EQUAL_HEX16(3, data.address);
	TEST_ASSERT_EQUAL_HEX16(4, data.command);
	TEST_ASSERT_EQUAL_UINT8(5, data.flags);
}

void test_cli_raw_tx_parses_momentum_signal(void)
{
	uint32_t frequency = 0;
	uint8_t duty = 0;
	uint16_t count = 0;
	int32_t samples[6] = {0};

	TEST_ASSERT_TRUE(ir_cli_parse_raw_tx(
		"ir tx RAW F:38000 DC:33 9000 4500 560 1690 560 560",
		&frequency, &duty, samples, 6, &count));
	TEST_ASSERT_EQUAL_UINT32(38000, frequency);
	TEST_ASSERT_EQUAL_UINT8(33, duty);
	TEST_ASSERT_EQUAL_UINT16(6, count);
	TEST_ASSERT_EQUAL_INT32_ARRAY(
		((int32_t[]){9000, 4500, 560, 1690, 560, 560}), samples, 6);
}

void test_cli_raw_tx_accepts_512_samples_and_timing_limit(void)
{
	char command[4096];
	int32_t samples[512];
	uint32_t frequency;
	uint8_t duty;
	uint16_t count;
	int offset = snprintf(command, sizeof(command), "ir tx RAW F:10000 DC:100 ");

	for (uint16_t i = 0; i < 512; i++)
		offset += snprintf(command + offset, sizeof(command) - (size_t)offset,
		                   "%u ", (unsigned int)(i + 1));
	TEST_ASSERT_TRUE(ir_cli_parse_raw_tx(command, &frequency, &duty,
	                                     samples, 512, &count));
	TEST_ASSERT_EQUAL_UINT32(10000, frequency);
	TEST_ASSERT_EQUAL_UINT8(100, duty);
	TEST_ASSERT_EQUAL_UINT16(512, count);
	TEST_ASSERT_EQUAL_INT32(1, samples[0]);
	TEST_ASSERT_EQUAL_INT32(512, samples[511]);

	TEST_ASSERT_TRUE(ir_cli_parse_raw_tx(
		"ir tx RAW F:1000000 DC:1 2147483647", &frequency, &duty,
		samples, 512, &count));
	TEST_ASSERT_EQUAL_UINT32(1000000, frequency);
	TEST_ASSERT_EQUAL_INT32(2147483647, samples[0]);
}

void test_cli_raw_tx_rejects_invalid_arguments_without_output_writes(void)
{
	int32_t samples[4] = {11, 22, 33, 44};
	uint32_t frequency = 123;
	uint8_t duty = 45;
	uint16_t count = 6;
	const char *invalid[] = {
		"ir tx raw F:38000 DC:33 9000 4500",
		"ir tx RAW F:9999 DC:33 9000 4500",
		"ir tx RAW F:1000001 DC:33 9000 4500",
		"ir tx RAW F:38000 DC:0 9000 4500",
		"ir tx RAW F:38000 DC:101 9000 4500",
		"ir tx RAW F:38000 DC:33",
		"ir tx RAW F:38000 DC:33 0",
		"ir tx RAW F:38000 DC:33 -1",
		"ir tx RAW F:38000 DC:33 2147483648",
		"ir tx RAW F:38000 DC:33 9000 nope",
		"ir tx RAW F:38000 DC:33 1 2 3 4 5",
		"ir tx NEC 07 02",
	};

	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		TEST_ASSERT_FALSE_MESSAGE(ir_cli_parse_raw_tx(
			invalid[i], &frequency, &duty, samples, 4, &count), invalid[i]);
	}
	TEST_ASSERT_FALSE(ir_cli_parse_raw_tx(NULL, &frequency, &duty, samples, 4, &count));
	TEST_ASSERT_FALSE(ir_cli_parse_raw_tx("ir tx RAW F:38000 DC:33 1", NULL,
	                                      &duty, samples, 4, &count));
	TEST_ASSERT_FALSE(ir_cli_parse_raw_tx("ir tx RAW F:38000 DC:33 1", &frequency,
	                                      NULL, samples, 4, &count));
	TEST_ASSERT_FALSE(ir_cli_parse_raw_tx("ir tx RAW F:38000 DC:33 1", &frequency,
	                                      &duty, NULL, 4, &count));
	TEST_ASSERT_FALSE(ir_cli_parse_raw_tx("ir tx RAW F:38000 DC:33 1", &frequency,
	                                      &duty, samples, 0, &count));
	TEST_ASSERT_FALSE(ir_cli_parse_raw_tx("ir tx RAW F:38000 DC:33 1", &frequency,
	                                      &duty, samples, 4, NULL));
	TEST_ASSERT_EQUAL_UINT32(123, frequency);
	TEST_ASSERT_EQUAL_UINT8(45, duty);
	TEST_ASSERT_EQUAL_UINT16(6, count);
	TEST_ASSERT_EQUAL_INT32_ARRAY(((int32_t[]){11, 22, 33, 44}), samples, 4);
}

void test_cli_universal_paths_are_exact_and_bounded_to_available_assets(void)
{
	TEST_ASSERT_TRUE(ir_cli_universal_is_list("ir universal list tv"));
	TEST_ASSERT_FALSE(ir_cli_universal_is_list("ir universal tv Shared"));
	TEST_ASSERT_FALSE(ir_cli_universal_is_list("ir universal lister tv"));
	TEST_ASSERT_FALSE(ir_cli_universal_is_list(NULL));
	TEST_ASSERT_TRUE(ir_cli_universal_remote("tv"));
	TEST_ASSERT_TRUE(ir_cli_universal_remote("audio"));
	TEST_ASSERT_TRUE(ir_cli_universal_remote("projector"));
	TEST_ASSERT_TRUE(ir_cli_universal_remote("fan"));
	TEST_ASSERT_FALSE(ir_cli_universal_remote("ac"));
	TEST_ASSERT_FALSE(ir_cli_universal_remote("led"));
	TEST_ASSERT_FALSE(ir_cli_universal_remote("TV"));
	TEST_ASSERT_FALSE(ir_cli_universal_remote("tv.ir"));
	TEST_ASSERT_FALSE(ir_cli_universal_remote(""));
	TEST_ASSERT_FALSE(ir_cli_universal_remote(NULL));
	TEST_ASSERT_TRUE(ir_cli_universal_signal("Samsung_2"));
	TEST_ASSERT_TRUE(ir_cli_universal_signal("Brand-1"));
	TEST_ASSERT_FALSE(ir_cli_universal_signal(""));
	TEST_ASSERT_FALSE(ir_cli_universal_signal("../secret"));
	TEST_ASSERT_FALSE(ir_cli_universal_signal("two words"));
	TEST_ASSERT_FALSE(ir_cli_universal_signal("slash/name"));
	TEST_ASSERT_FALSE(ir_cli_universal_signal(NULL));

	bool list = false;
	char parsed_remote[16];
	char parsed_signal[32];
	TEST_ASSERT_TRUE(ir_cli_parse_universal("ir universal list tv", &list,
		parsed_remote, sizeof(parsed_remote), parsed_signal, sizeof(parsed_signal)));
	TEST_ASSERT_TRUE(list);
	TEST_ASSERT_EQUAL_STRING("tv", parsed_remote);
	TEST_ASSERT_TRUE(ir_cli_parse_universal("ir universal tv Samsung_2", &list,
		parsed_remote, sizeof(parsed_remote), parsed_signal, sizeof(parsed_signal)));
	TEST_ASSERT_FALSE(list);
	TEST_ASSERT_EQUAL_STRING("tv", parsed_remote);
	TEST_ASSERT_EQUAL_STRING("Samsung_2", parsed_signal);
	TEST_ASSERT_FALSE(ir_cli_parse_universal("ir universal list ac", &list,
		parsed_remote, sizeof(parsed_remote), parsed_signal, sizeof(parsed_signal)));
	TEST_ASSERT_FALSE(ir_cli_parse_universal("ir universal tv ../bad", &list,
		parsed_remote, sizeof(parsed_remote), parsed_signal, sizeof(parsed_signal)));
	TEST_ASSERT_FALSE(ir_cli_parse_universal("ir universal tv", &list,
		parsed_remote, sizeof(parsed_remote), parsed_signal, sizeof(parsed_signal)));
	TEST_ASSERT_FALSE(ir_cli_parse_universal("ir universal tv Brand extra", &list,
		parsed_remote, sizeof(parsed_remote), parsed_signal, sizeof(parsed_signal)));

	ir_universal_cmd_t command = {.valid = true, .is_raw = false};
	TEST_ASSERT_TRUE(m1_ir_file_tx_poll_parsed(&command));
	command.is_raw = true;
	TEST_ASSERT_FALSE(m1_ir_file_tx_poll_parsed(&command));
	command.is_raw = false;
	command.valid = false;
	TEST_ASSERT_FALSE(m1_ir_file_tx_poll_parsed(&command));
	TEST_ASSERT_FALSE(m1_ir_file_tx_poll_parsed(NULL));
}

/* =========================================================================
 * ir_is_ir_file() — ".ir" extension check
 * =========================================================================*/

void test_is_ir_file_typical(void)
{
	TEST_ASSERT_TRUE(ir_is_ir_file("Samsung_TV.ir"));
	TEST_ASSERT_TRUE(ir_is_ir_file("tv.ir"));
	TEST_ASSERT_TRUE(ir_is_ir_file("0:/IR/TV/Samsung_K6500.ir"));
}

void test_is_ir_file_no_extension(void)
{
	TEST_ASSERT_FALSE(ir_is_ir_file("Samsung_TV"));
}

void test_is_ir_file_wrong_extension(void)
{
	TEST_ASSERT_FALSE(ir_is_ir_file("Samsung_TV.sub"));
	TEST_ASSERT_FALSE(ir_is_ir_file("Samsung_TV.txt"));
	TEST_ASSERT_FALSE(ir_is_ir_file("Samsung_TV.IR")); /* case-sensitive */
}

void test_is_ir_file_short_name(void)
{
	/* fname must be at least 4 chars to contain ".ir\0" */
	TEST_ASSERT_FALSE(ir_is_ir_file(".ir"));  /* len == 3, not >= 4 */
	TEST_ASSERT_TRUE(ir_is_ir_file("a.ir"));  /* len == 4, ok */
}

void test_is_ir_file_null(void)
{
	TEST_ASSERT_FALSE(ir_is_ir_file(NULL));
}

/* =========================================================================
 * ir_path_append() — path component append with buffer-size guard
 * =========================================================================*/

void test_path_append_basic(void)
{
	char buf[64];
	strcpy(buf, "0:/IR");
	ir_path_append(buf, "TV", sizeof(buf));
	TEST_ASSERT_EQUAL_STRING("0:/IR/TV", buf);
}

void test_path_append_trailing_slash(void)
{
	char buf[64];
	strcpy(buf, "0:/IR/");
	ir_path_append(buf, "TV", sizeof(buf));
	TEST_ASSERT_EQUAL_STRING("0:/IR/TV", buf);
}

void test_path_append_empty_base(void)
{
	char buf[64];
	buf[0] = '\0';
	ir_path_append(buf, "0:/IR", sizeof(buf));
	TEST_ASSERT_EQUAL_STRING("0:/IR", buf);
}

void test_path_append_null_safe(void)
{
	char buf[64];
	strcpy(buf, "0:/IR");
	ir_path_append(NULL, "TV", sizeof(buf));  /* must not crash */
	ir_path_append(buf, NULL, sizeof(buf));   /* must not crash */
	ir_path_append(buf, "TV", 0);             /* must not crash */
	/* buf unchanged when item is NULL */
	TEST_ASSERT_EQUAL_STRING("0:/IR", buf);
}

void test_path_append_buffer_boundary(void)
{
	/* Buffer exactly big enough for "ab/cd\0" (7 bytes) */
	char buf[7];
	strcpy(buf, "ab");
	ir_path_append(buf, "cd", sizeof(buf));
	TEST_ASSERT_EQUAL_STRING("ab/cd", buf);
	TEST_ASSERT_EQUAL_UINT8('\0', buf[6]);
}

void test_path_append_does_not_overflow(void)
{
	char buf[8];
	memset(buf, 0xAB, sizeof(buf));
	strcpy(buf, "0:/IR");
	/* "Samsung_TV_UHD" won't fully fit — must not go past buf[7] */
	ir_path_append(buf, "Samsung_TV_UHD", sizeof(buf));
	TEST_ASSERT_EQUAL_UINT8('\0', buf[7]);
}

/* =========================================================================
 * ir_path_go_up() — navigate one level up in a path
 * =========================================================================*/

void test_path_go_up_simple(void)
{
	char buf[64];
	strcpy(buf, "0:/IR/TV");
	ir_path_go_up(buf);
	TEST_ASSERT_EQUAL_STRING("0:/IR", buf);
}

void test_path_go_up_trailing_slash(void)
{
	char buf[64];
	strcpy(buf, "0:/IR/TV/");
	ir_path_go_up(buf);
	TEST_ASSERT_EQUAL_STRING("0:/IR", buf);
}

void test_path_go_up_three_levels(void)
{
	char buf[64];
	strcpy(buf, "0:/IR/TV/Samsung");
	ir_path_go_up(buf);
	TEST_ASSERT_EQUAL_STRING("0:/IR/TV", buf);
	ir_path_go_up(buf);
	TEST_ASSERT_EQUAL_STRING("0:/IR", buf);
}

void test_path_go_up_no_slash_clears(void)
{
	char buf[64];
	strcpy(buf, "rootonly");
	ir_path_go_up(buf);
	TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_path_go_up_empty(void)
{
	char buf[64];
	buf[0] = '\0';
	ir_path_go_up(buf);
	TEST_ASSERT_EQUAL_STRING("", buf);
}

void test_path_go_up_null_safe(void)
{
	ir_path_go_up(NULL);  /* must not crash */
}

/* =========================================================================
 * ir_str_contains_icase() — case-insensitive substring search
 * (full coverage is in test_ir_search.c; these cases cover the API contract)
 * =========================================================================*/

void test_str_icase_basic_match(void)
{
	TEST_ASSERT_TRUE(ir_str_contains_icase("Sony_KD75.ir", "Sony"));
}

void test_str_icase_case_fold(void)
{
	TEST_ASSERT_TRUE(ir_str_contains_icase("SAMSUNG_TV.ir", "samsung"));
}

void test_str_icase_no_match(void)
{
	TEST_ASSERT_FALSE(ir_str_contains_icase("LG_Soundbar.ir", "Sony"));
}

void test_str_icase_null_needle(void)
{
	TEST_ASSERT_TRUE(ir_str_contains_icase("anything", NULL));
}

void test_str_icase_null_haystack(void)
{
	TEST_ASSERT_FALSE(ir_str_contains_icase(NULL, "Sony"));
}

void test_str_icase_both_null(void)
{
	TEST_ASSERT_TRUE(ir_str_contains_icase(NULL, NULL));
}

/* =========================================================================
 * ir_parse_int32_array()
 * =========================================================================*/

void test_int32_array_null_str(void)
{
	int32_t out[4];
	TEST_ASSERT_EQUAL_UINT16(0, ir_parse_int32_array(NULL, out, 4));
}

void test_int32_array_null_out(void)
{
	TEST_ASSERT_EQUAL_UINT16(0, ir_parse_int32_array("1 2 3", NULL, 4));
}

void test_int32_array_zero_max(void)
{
	int32_t out[4];
	TEST_ASSERT_EQUAL_UINT16(0, ir_parse_int32_array("1 2 3", out, 0));
}

void test_int32_array_empty_str(void)
{
	int32_t out[4] = { 0 };
	TEST_ASSERT_EQUAL_UINT16(0, ir_parse_int32_array("", out, 4));
}

void test_int32_array_single_value(void)
{
	int32_t out[4] = { 0 };
	uint16_t n = ir_parse_int32_array("42", out, 4);
	TEST_ASSERT_EQUAL_UINT16(1, n);
	TEST_ASSERT_EQUAL_INT32(42, out[0]);
}

void test_int32_array_multi_value(void)
{
	int32_t out[6] = { 0 };
	uint16_t n = ir_parse_int32_array("9024 4512 579 552 579 552", out, 6);
	TEST_ASSERT_EQUAL_UINT16(6, n);
	TEST_ASSERT_EQUAL_INT32(9024, out[0]);
	TEST_ASSERT_EQUAL_INT32(4512, out[1]);
	TEST_ASSERT_EQUAL_INT32(579,  out[2]);
	TEST_ASSERT_EQUAL_INT32(552,  out[3]);
}

void test_int32_array_negative_values(void)
{
	int32_t out[4] = { 0 };
	uint16_t n = ir_parse_int32_array("500 -300 400 -200", out, 4);
	TEST_ASSERT_EQUAL_UINT16(4, n);
	TEST_ASSERT_EQUAL_INT32(500,  out[0]);
	TEST_ASSERT_EQUAL_INT32(-300, out[1]);
	TEST_ASSERT_EQUAL_INT32(400,  out[2]);
	TEST_ASSERT_EQUAL_INT32(-200, out[3]);
}

void test_int32_array_max_count_clamped(void)
{
	int32_t out[3] = { 0 };
	uint16_t n = ir_parse_int32_array("1 2 3 4 5", out, 3);
	TEST_ASSERT_EQUAL_UINT16(3, n);
	TEST_ASSERT_EQUAL_INT32(1, out[0]);
	TEST_ASSERT_EQUAL_INT32(2, out[1]);
	TEST_ASSERT_EQUAL_INT32(3, out[2]);
}

void test_cli_decode_parses_input_and_optional_output(void)
{
	ir_cli_decode_request_t request;
	TEST_ASSERT_TRUE(ir_cli_parse_decode("ir decode 0:/IR/input.ir", &request));
	TEST_ASSERT_EQUAL_STRING("0:/IR/input.ir", request.input);
	TEST_ASSERT_EQUAL_CHAR('\0', request.output[0]);
	TEST_ASSERT_TRUE(ir_cli_parse_decode(
		"ir decode 0:/IR/input.ir 0:/IR/output.ir", &request));
	TEST_ASSERT_EQUAL_STRING("0:/IR/output.ir", request.output);
}

void test_cli_decode_rejects_invalid_and_identical_paths(void)
{
	ir_cli_decode_request_t request;
	const char *invalid[] = {
		NULL, "ir decode", "ir decode  ", "ir decode 0:/IR/a.ir 0:/IR/a.ir",
		"ir decode 0:/IR/a.ir 0:/IR/b.ir extra", "ir decoder 0:/IR/a.ir",
	};
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
		TEST_ASSERT_FALSE(ir_cli_parse_decode(invalid[i], &request));
	TEST_ASSERT_FALSE(ir_cli_parse_decode("ir decode 0:/IR/a.ir", NULL));

	char command[300];
	memset(command, 0, sizeof(command));
	memcpy(command, "ir decode ", 10U);
	memset(command + 10U, 'A', IR_CLI_DECODE_PATH_MAX);
	TEST_ASSERT_FALSE(ir_cli_parse_decode(command, &request));
}

/* =========================================================================
 * Runner
 * =========================================================================*/

int main(void)
{
	UNITY_BEGIN();

	/* ir_map_flipper_protocol */
	RUN_TEST(test_protocol_nec);
	RUN_TEST(test_protocol_necext);
	RUN_TEST(test_protocol_samsung48);
	RUN_TEST(test_protocol_samsung32);
	RUN_TEST(test_protocol_rc5);
	RUN_TEST(test_protocol_rc6);
	RUN_TEST(test_protocol_sony_variants);
	RUN_TEST(test_protocol_kaseikyo);
	RUN_TEST(test_protocol_nec42);
	RUN_TEST(test_protocol_nec16);
	RUN_TEST(test_protocol_denon);
	RUN_TEST(test_protocol_jvc);
	RUN_TEST(test_protocol_lg);
	RUN_TEST(test_protocol_pioneer);
	RUN_TEST(test_protocol_apple);
	RUN_TEST(test_protocol_bose);
	RUN_TEST(test_protocol_nokia);
	RUN_TEST(test_protocol_rca);
	RUN_TEST(test_protocol_rcmm);
	RUN_TEST(test_protocol_unknown_returns_zero);
	RUN_TEST(test_protocol_null_returns_zero);
	RUN_TEST(test_protocol_case_sensitive);
	RUN_TEST(test_cli_rx_parses_only_bounded_listener_forms);
	RUN_TEST(test_cli_tx_parses_momentum_nec);
	RUN_TEST(test_cli_tx_accepts_hex_prefix_and_max_values);
	RUN_TEST(test_cli_tx_rejects_unknown_and_wrong_case_protocol);
	RUN_TEST(test_cli_tx_rejects_missing_and_trailing_arguments);
	RUN_TEST(test_cli_tx_rejects_overflow_and_non_hex);
	RUN_TEST(test_cli_tx_rejects_null_and_does_not_write_on_failure);
	RUN_TEST(test_cli_raw_tx_parses_momentum_signal);
	RUN_TEST(test_cli_raw_tx_accepts_512_samples_and_timing_limit);
	RUN_TEST(test_cli_raw_tx_rejects_invalid_arguments_without_output_writes);
	RUN_TEST(test_cli_universal_paths_are_exact_and_bounded_to_available_assets);
	RUN_TEST(test_cli_decode_parses_input_and_optional_output);
	RUN_TEST(test_cli_decode_rejects_invalid_and_identical_paths);

	/* ir_is_ir_file */
	RUN_TEST(test_is_ir_file_typical);
	RUN_TEST(test_is_ir_file_no_extension);
	RUN_TEST(test_is_ir_file_wrong_extension);
	RUN_TEST(test_is_ir_file_short_name);
	RUN_TEST(test_is_ir_file_null);

	/* ir_path_append */
	RUN_TEST(test_path_append_basic);
	RUN_TEST(test_path_append_trailing_slash);
	RUN_TEST(test_path_append_empty_base);
	RUN_TEST(test_path_append_null_safe);
	RUN_TEST(test_path_append_buffer_boundary);
	RUN_TEST(test_path_append_does_not_overflow);

	/* ir_path_go_up */
	RUN_TEST(test_path_go_up_simple);
	RUN_TEST(test_path_go_up_trailing_slash);
	RUN_TEST(test_path_go_up_three_levels);
	RUN_TEST(test_path_go_up_no_slash_clears);
	RUN_TEST(test_path_go_up_empty);
	RUN_TEST(test_path_go_up_null_safe);

	/* ir_str_contains_icase */
	RUN_TEST(test_str_icase_basic_match);
	RUN_TEST(test_str_icase_case_fold);
	RUN_TEST(test_str_icase_no_match);
	RUN_TEST(test_str_icase_null_needle);
	RUN_TEST(test_str_icase_null_haystack);
	RUN_TEST(test_str_icase_both_null);

	/* ir_parse_int32_array */
	RUN_TEST(test_int32_array_null_str);
	RUN_TEST(test_int32_array_null_out);
	RUN_TEST(test_int32_array_zero_max);
	RUN_TEST(test_int32_array_empty_str);
	RUN_TEST(test_int32_array_single_value);
	RUN_TEST(test_int32_array_multi_value);
	RUN_TEST(test_int32_array_negative_values);
	RUN_TEST(test_int32_array_max_count_clamped);

	return UNITY_END();
}
