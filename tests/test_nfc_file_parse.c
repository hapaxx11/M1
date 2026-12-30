/* See COPYING.txt for license details. */

/**
 * test_nfc_file_parse.c
 *
 * Unit tests for the pure-logic NFC file body parser in nfc_file_parse.h/.c:
 *   nfc_parse_hex_bytes()    — hex string → byte array
 *   nfc_parse_device_type()  — device-type string → tech/family/unit_size
 *   nfc_parse_body()         — "Page N:" / "Block N:" lines → dump buffer
 *
 * Uses an in-memory line reader (no FatFS dependency).
 *
 * Build with the host-side CMake:
 *   cmake -B build-tests -S tests && cmake --build build-tests
 *   ctest --test-dir build-tests --output-on-failure
 */

#include "unity.h"
#include "nfc_file_parse.h"
#include "nfc_dump_format.h"
#include <string.h>
#include <stdint.h>

void setUp(void)    {}
void tearDown(void) {}

/* =========================================================================
 * In-memory line reader for testing (no FatFS)
 * =========================================================================*/

typedef struct {
    const char *data;   /* Full input string */
    size_t      pos;    /* Current read position */
    size_t      len;    /* Total length */
} mem_reader_ctx_t;

static int mem_getline(void *ctx, char *buf, size_t bufsz)
{
    mem_reader_ctx_t *mr = (mem_reader_ctx_t *)ctx;
    if (mr->pos >= mr->len) return -1;  /* EOF */

    size_t w = 0;
    while (mr->pos < mr->len && w + 1 < bufsz) {
        char c = mr->data[mr->pos++];
        buf[w++] = c;
        if (c == '\n') break;
    }
    buf[w] = '\0';
    return (int)w;
}

static const nfc_line_reader_t s_mem_reader = { .getline = mem_getline };

/* =========================================================================
 * nfc_parse_hex_bytes tests
 * =========================================================================*/

void test_hex_spaced(void)
{
    uint8_t out[8];
    size_t  len = 0;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_hex_bytes("AA BB CC", out, sizeof(out), &len));
    TEST_ASSERT_EQUAL_size_t(3, len);
    TEST_ASSERT_EQUAL_HEX8(0xAA, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0xBB, out[1]);
    TEST_ASSERT_EQUAL_HEX8(0xCC, out[2]);
}

void test_hex_packed(void)
{
    uint8_t out[8];
    size_t  len = 0;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_hex_bytes("AABBCC", out, sizeof(out), &len));
    TEST_ASSERT_EQUAL_size_t(3, len);
    TEST_ASSERT_EQUAL_HEX8(0xAA, out[0]);
}

void test_hex_lowercase(void)
{
    uint8_t out[4];
    size_t  len = 0;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_hex_bytes("de ad", out, sizeof(out), &len));
    TEST_ASSERT_EQUAL_size_t(2, len);
    TEST_ASSERT_EQUAL_HEX8(0xDE, out[0]);
    TEST_ASSERT_EQUAL_HEX8(0xAD, out[1]);
}

void test_hex_odd_nibble(void)
{
    uint8_t out[4];
    size_t  len = 0;
    TEST_ASSERT_EQUAL_INT(1, nfc_parse_hex_bytes("ABC", out, sizeof(out), &len));
}

void test_hex_invalid_char(void)
{
    uint8_t out[4];
    size_t  len = 0;
    TEST_ASSERT_EQUAL_INT(2, nfc_parse_hex_bytes("GG", out, sizeof(out), &len));
}

void test_hex_buffer_full(void)
{
    uint8_t out[2];
    size_t  len = 0;
    TEST_ASSERT_EQUAL_INT(3, nfc_parse_hex_bytes("AA BB CC", out, 2, &len));
}

void test_hex_empty(void)
{
    uint8_t out[4];
    size_t  len = 99;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_hex_bytes("", out, sizeof(out), &len));
    TEST_ASSERT_EQUAL_size_t(0, len);
}

void test_hex_whitespace_only(void)
{
    uint8_t out[4];
    size_t  len = 99;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_hex_bytes("   \t  \n", out, sizeof(out), &len));
    TEST_ASSERT_EQUAL_size_t(0, len);
}

void test_hex_null_input(void)
{
    uint8_t out[4];
    size_t  len = 0;
    TEST_ASSERT_EQUAL_INT(2, nfc_parse_hex_bytes(NULL, out, sizeof(out), &len));
}

/* =========================================================================
 * nfc_parse_device_type tests
 * =========================================================================*/

void test_devtype_classic(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("Classic", &fi));
    TEST_ASSERT_EQUAL_UINT8(0, fi.tech);
    TEST_ASSERT_EQUAL_UINT8(0, fi.family);      /* FAM_CLASSIC */
    TEST_ASSERT_EQUAL_UINT16(16, fi.unit_size);
}

void test_devtype_mifare_classic_1k(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("Mifare Classic 1K", &fi));
    TEST_ASSERT_EQUAL_UINT16(16, fi.unit_size);
}

void test_devtype_ultralight(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("Ultralight/NTAG", &fi));
    TEST_ASSERT_EQUAL_UINT8(1, fi.family);       /* FAM_ULTRALIGHT */
    TEST_ASSERT_EQUAL_UINT16(4, fi.unit_size);
}

void test_devtype_ntag215(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("NTAG215", &fi));
    TEST_ASSERT_EQUAL_UINT8(1, fi.family);
}

void test_devtype_ntag4xx_is_iso_dep_not_type2(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("NTAG4xx", &fi));
    TEST_ASSERT_EQUAL_UINT8(0, fi.tech);
    TEST_ASSERT_EQUAL_UINT8(9, fi.family);
    TEST_ASSERT_EQUAL_UINT16(4, fi.unit_size);
}

void test_devtype_mifare_ultralight(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("Mifare Ultralight", &fi));
    TEST_ASSERT_EQUAL_UINT8(1, fi.family);
}

void test_devtype_iso14443_3a(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("ISO14443-3A", &fi));
    TEST_ASSERT_EQUAL_UINT8(0, fi.tech);
}

void test_devtype_desfire(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("DESFire", &fi));
    TEST_ASSERT_EQUAL_UINT8(2, fi.family);       /* FAM_DESFIRE */
}

void test_devtype_picopass(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("PicoPass", &fi));
    TEST_ASSERT_EQUAL_UINT16(8, fi.unit_size);
}

void test_devtype_unknown(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(-1, nfc_parse_device_type("FooBar", &fi));
}

void test_devtype_null(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(-1, nfc_parse_device_type(NULL, &fi));
}

void test_devtype_type4_felica_and_st25tb_are_not_misclassified(void)
{
    nfc_family_info_t fi;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("ISO14443-4A", &fi));
    TEST_ASSERT_EQUAL_UINT8(0, fi.tech);
    TEST_ASSERT_EQUAL_UINT8(5, fi.family);
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("EMV", &fi));
    TEST_ASSERT_EQUAL_UINT8(0, fi.tech);
    TEST_ASSERT_EQUAL_UINT8(10, fi.family);
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("ISO14443-4B", &fi));
    TEST_ASSERT_EQUAL_UINT8(1, fi.tech);
    TEST_ASSERT_EQUAL_UINT8(5, fi.family);
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("ISO14443-3B", &fi));
    TEST_ASSERT_EQUAL_UINT8(1, fi.tech);
    TEST_ASSERT_EQUAL_UINT8(8, fi.family);
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("Mifare DESFire EV3", &fi));
    TEST_ASSERT_EQUAL_UINT8(2, fi.family);
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("FeliCa", &fi));
    TEST_ASSERT_EQUAL_UINT8(2, fi.tech);
    TEST_ASSERT_EQUAL_UINT8(6, fi.family);
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("ST25TB", &fi));
    TEST_ASSERT_EQUAL_UINT8(1, fi.tech);
    TEST_ASSERT_EQUAL_UINT8(7, fi.family);
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_device_type("SLIX2", &fi));
    TEST_ASSERT_EQUAL_UINT8(3, fi.tech);
    TEST_ASSERT_EQUAL_UINT8(4, fi.family);
}

void test_block_size_accepts_full_nfcv_range_and_rejects_invalid_values(void)
{
    uint16_t size = 0;
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_block_size("8", &size));
    TEST_ASSERT_EQUAL_UINT16(8, size);
    TEST_ASSERT_EQUAL_INT(0, nfc_parse_block_size("32", &size));
    TEST_ASSERT_EQUAL_UINT16(32, size);
    TEST_ASSERT_EQUAL_INT(-1, nfc_parse_block_size("0", &size));
    TEST_ASSERT_EQUAL_INT(-1, nfc_parse_block_size("33", &size));
    TEST_ASSERT_EQUAL_INT(-1, nfc_parse_block_size("8x", &size));
    TEST_ASSERT_EQUAL_INT(-1, nfc_parse_block_size(NULL, &size));
}

/* =========================================================================
 * nfc_parse_body tests
 * =========================================================================*/

void test_body_pages(void)
{
    const char *input =
        "Page 0: 04 A2 BC DE\n"
        "Page 1: 11 22 33 44\n"
        "Page 2: AA BB CC DD\n";

    mem_reader_ctx_t mr = { .data = input, .pos = 0, .len = strlen(input) };
    uint8_t dump[64] = {0};
    uint8_t valid[8] = {0};
    nfc_parse_body_meta_t meta;

    nfc_parse_result_t rc = nfc_parse_body(&s_mem_reader, &mr, 4,
                                            dump, sizeof(dump),
                                            valid, sizeof(valid), &meta);
    TEST_ASSERT_EQUAL_INT(NFC_PARSE_OK, rc);
    TEST_ASSERT_EQUAL_UINT32(2, meta.max_seen_unit);
    TEST_ASSERT_EQUAL_HEX8(0x04, dump[0]);
    TEST_ASSERT_EQUAL_HEX8(0xA2, dump[1]);
    TEST_ASSERT_EQUAL_HEX8(0x11, dump[4]);
    TEST_ASSERT_EQUAL_HEX8(0xAA, dump[8]);
    /* valid bits: pages 0,1,2 marked */
    TEST_ASSERT_EQUAL_HEX8(0x07, valid[0]);
}

void test_body_blocks(void)
{
    const char *input =
        "Block 0: 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F 10\n"
        "Block 1: 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D 1E 1F 20\n";

    mem_reader_ctx_t mr = { .data = input, .pos = 0, .len = strlen(input) };
    uint8_t dump[256] = {0};
    uint8_t valid[32] = {0};
    nfc_parse_body_meta_t meta;

    nfc_parse_result_t rc = nfc_parse_body(&s_mem_reader, &mr, 16,
                                            dump, sizeof(dump),
                                            valid, sizeof(valid), &meta);
    TEST_ASSERT_EQUAL_INT(NFC_PARSE_OK, rc);
    TEST_ASSERT_EQUAL_UINT32(1, meta.max_seen_unit);
    TEST_ASSERT_EQUAL_HEX8(0x01, dump[0]);
    TEST_ASSERT_EQUAL_HEX8(0x10, dump[15]);
    TEST_ASSERT_EQUAL_HEX8(0x11, dump[16]);
}

void test_body_skip_comments_and_blanks(void)
{
    const char *input =
        "# This is a comment\n"
        "\n"
        "Page 0: FF EE DD CC\n"
        "# Another comment\n"
        "Page 1: 11 22 33 44\n";

    mem_reader_ctx_t mr = { .data = input, .pos = 0, .len = strlen(input) };
    uint8_t dump[32] = {0};
    nfc_parse_body_meta_t meta;

    nfc_parse_result_t rc = nfc_parse_body(&s_mem_reader, &mr, 4,
                                            dump, sizeof(dump),
                                            NULL, 0, &meta);
    TEST_ASSERT_EQUAL_INT(NFC_PARSE_OK, rc);
    TEST_ASSERT_EQUAL_UINT32(1, meta.max_seen_unit);
    TEST_ASSERT_EQUAL_HEX8(0xFF, dump[0]);
    TEST_ASSERT_EQUAL_HEX8(0x11, dump[4]);
}

void test_body_sparse_pages(void)
{
    const char *input =
        "Page 0: 01 02 03 04\n"
        "Page 5: AA BB CC DD\n";

    mem_reader_ctx_t mr = { .data = input, .pos = 0, .len = strlen(input) };
    uint8_t dump[64] = {0};
    uint8_t valid[8] = {0};
    nfc_parse_body_meta_t meta;

    nfc_parse_result_t rc = nfc_parse_body(&s_mem_reader, &mr, 4,
                                            dump, sizeof(dump),
                                            valid, sizeof(valid), &meta);
    TEST_ASSERT_EQUAL_INT(NFC_PARSE_OK, rc);
    TEST_ASSERT_EQUAL_UINT32(5, meta.max_seen_unit);
    TEST_ASSERT_EQUAL_UINT32(2, meta.units_seen);
    /* Pages 1-4 should be zero */
    TEST_ASSERT_EQUAL_HEX8(0x00, dump[4]);
    /* Page 5 should have data */
    TEST_ASSERT_EQUAL_HEX8(0xAA, dump[20]);
    /* Valid bits: only 0 and 5 */
    TEST_ASSERT_EQUAL_HEX8(0x21, valid[0]);
}

void test_body_empty_input(void)
{
    const char *input = "";
    mem_reader_ctx_t mr = { .data = input, .pos = 0, .len = 0 };
    uint8_t dump[16] = {0};
    nfc_parse_body_meta_t meta;

    nfc_parse_result_t rc = nfc_parse_body(&s_mem_reader, &mr, 4,
                                            dump, sizeof(dump),
                                            NULL, 0, &meta);
    TEST_ASSERT_EQUAL_INT(NFC_PARSE_OK, rc);
    TEST_ASSERT_EQUAL_UINT32(0, meta.max_seen_unit);
    TEST_ASSERT_EQUAL_UINT32(0, meta.units_seen);
}

void test_body_null_buffer(void)
{
    nfc_parse_body_meta_t meta;
    nfc_parse_result_t rc = nfc_parse_body(&s_mem_reader, NULL, 4,
                                            NULL, 0,
                                            NULL, 0, &meta);
    TEST_ASSERT_EQUAL_INT(NFC_PARSE_ERR_NO_BUFFER, rc);
}

void test_body_no_newline_at_end(void)
{
    const char *input = "Page 0: 01 02 03 04";  /* no trailing \n */
    mem_reader_ctx_t mr = { .data = input, .pos = 0, .len = strlen(input) };
    uint8_t dump[16] = {0};
    nfc_parse_body_meta_t meta;

    nfc_parse_result_t rc = nfc_parse_body(&s_mem_reader, &mr, 4,
                                            dump, sizeof(dump),
                                            NULL, 0, &meta);
    TEST_ASSERT_EQUAL_INT(NFC_PARSE_OK, rc);
    TEST_ASSERT_EQUAL_HEX8(0x01, dump[0]);
}

void test_body_unknown_bytes_preserve_data_and_validity(void)
{
    const char *input =
        "Block 0: 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F 10\n"
        "Block 1: AA BB ?? ?? 05 06 07 08 09 0A 0B 0C 0D 0E 0F 10\n"
        "Block 2: 01 02\n";
    mem_reader_ctx_t mr = { .data = input, .pos = 0, .len = strlen(input) };
    uint8_t dump[48] = {0};
    uint8_t valid[3] = {0};
    uint8_t byte_valid[6] = {0};
    nfc_parse_body_meta_t meta;
    TEST_ASSERT_EQUAL_INT(NFC_PARSE_OK,
                          nfc_parse_body_with_validity(&s_mem_reader, &mr, 16,
                                         dump, sizeof(dump), valid, sizeof(valid),
                                         byte_valid, sizeof(byte_valid), &meta));
    TEST_ASSERT_EQUAL_HEX8(0x01, valid[0]);
    TEST_ASSERT_EQUAL_HEX8(0xAA, dump[16]);
    TEST_ASSERT_EQUAL_HEX8(0xBB, dump[17]);
    TEST_ASSERT_EQUAL_HEX8(0x00, dump[18]);
    TEST_ASSERT_EQUAL_HEX8(0xF3, byte_valid[2]);
    TEST_ASSERT_EQUAL_HEX8(0xFF, byte_valid[3]);
    TEST_ASSERT_EQUAL_HEX8(0x03, byte_valid[4]);
    TEST_ASSERT_EQUAL_UINT32(2, meta.max_seen_unit);

    nfc_dump_meta_t dump_meta = {
        .unit_size = 16,
        .unit_count = 3,
        .data = dump,
        .valid_bits = valid,
        .valid_bits_bytes = sizeof(valid),
        .byte_valid_bits = byte_valid,
    };
    char line[128];
    TEST_ASSERT_TRUE(nfc_dump_format_block(&dump_meta, 1, line, sizeof(line)));
    TEST_ASSERT_EQUAL_STRING(
        "Block 1: AA BB ?? ?? 05 06 07 08 09 0A 0B 0C 0D 0E 0F 10\r\n", line);
}

void test_dump_format_supports_32_byte_blocks(void)
{
    uint8_t data[32];
    for (uint8_t i = 0; i < sizeof(data); i++) data[i] = i + 1;
    nfc_dump_meta_t dump = {
        .unit_size = sizeof(data),
        .unit_count = 1,
        .data = data,
    };
    char line[128];
    TEST_ASSERT_TRUE(nfc_dump_format_block(&dump, 0, line, sizeof(line)));
    TEST_ASSERT_EQUAL_STRING(
        "Block 0: 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F 10"
        " 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D 1E 1F 20\r\n", line);
}

void test_dump_format_bounds_checks_small_block_unit_bitmap(void)
{
    uint8_t data[4096] = {0};
    uint8_t valid[128] = {0};
    uint8_t byte_valid[512];
    memset(byte_valid, 0xFF, sizeof(byte_valid));
    data[4095] = 0xA5;
    nfc_dump_meta_t dump = {
        .unit_size = 1,
        .unit_count = sizeof(data),
        .data = data,
        .valid_bits = valid,
        .valid_bits_bytes = sizeof(valid),
        .byte_valid_bits = byte_valid,
    };
    char line[32];
    TEST_ASSERT_TRUE(nfc_dump_format_block(&dump, 4095, line, sizeof(line)));
    TEST_ASSERT_EQUAL_STRING("Block 4095: A5\r\n", line);

    dump.byte_valid_bits = NULL;
    TEST_ASSERT_TRUE(nfc_dump_format_block(&dump, 4095, line, sizeof(line)));
    TEST_ASSERT_EQUAL_STRING("Block 4095: ??\r\n", line);
}

void test_nfcb_metadata_uses_momentum_byte_layout(void)
{
    uint8_t application[4] = {0};
    uint8_t protocol[3] = {0};
    const uint8_t expected_application[] = {0x12, 0x34, 0x56, 0x01};
    const uint8_t expected_protocol[] = {0x77, 0x81, 0xA2};
    TEST_ASSERT_TRUE(nfc_nfcb_parse_metadata("12 34 56 01", "77 81 A2",
                                             application, protocol));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_application, application, sizeof(application));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_protocol, protocol, sizeof(protocol));
    TEST_ASSERT_EQUAL_HEX8(0x01, protocol[1] & 0x0F);
    TEST_ASSERT_EQUAL_HEX8(0x08, protocol[1] >> 4);
    TEST_ASSERT_EQUAL_HEX8(0x0A, protocol[2] >> 4);
    TEST_ASSERT_EQUAL_HEX8(0x02, protocol[2] & 0x03);
}

void test_nfcb_metadata_rejects_missing_truncated_and_excess_data(void)
{
    uint8_t application[4];
    uint8_t protocol[3];
    TEST_ASSERT_FALSE(nfc_nfcb_parse_metadata(NULL, "77 81 A2", application, protocol));
    TEST_ASSERT_FALSE(nfc_nfcb_parse_metadata("12 34 56", "77 81 A2", application, protocol));
    TEST_ASSERT_FALSE(nfc_nfcb_parse_metadata("12 34 56 01", "77 81", application, protocol));
    TEST_ASSERT_FALSE(nfc_nfcb_parse_metadata("12 34 56 01 02", "77 81 A2",
                                              application, protocol));
    TEST_ASSERT_FALSE(nfc_nfcb_parse_metadata("12 34 56 01", "77 81 A2 00",
                                              application, protocol));
}

void test_uid_reverse_supports_momentum_and_wire_orders(void)
{
    uint8_t uid[8] = {0xE0, 0x04, 0x01, 0x08, 4, 3, 2, 1};
    const uint8_t expected[8] = {1, 2, 3, 4, 0x08, 0x01, 0x04, 0xE0};
    TEST_ASSERT_TRUE(nfc_uid_reverse(uid, sizeof(uid)));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, uid, sizeof(uid));
    TEST_ASSERT_TRUE(nfc_uid_reverse(uid, sizeof(uid)));
    TEST_ASSERT_EQUAL_HEX8(0xE0, uid[0]);
    TEST_ASSERT_FALSE(nfc_uid_reverse(NULL, 8));
    TEST_ASSERT_FALSE(nfc_uid_reverse(uid, 0));
}

/* =========================================================================
 * main
 * =========================================================================*/

int main(void)
{
    UNITY_BEGIN();

    /* hex parsing */
    RUN_TEST(test_hex_spaced);
    RUN_TEST(test_hex_packed);
    RUN_TEST(test_hex_lowercase);
    RUN_TEST(test_hex_odd_nibble);
    RUN_TEST(test_hex_invalid_char);
    RUN_TEST(test_hex_buffer_full);
    RUN_TEST(test_hex_empty);
    RUN_TEST(test_hex_whitespace_only);
    RUN_TEST(test_hex_null_input);

    /* device type */
    RUN_TEST(test_devtype_classic);
    RUN_TEST(test_devtype_mifare_classic_1k);
    RUN_TEST(test_devtype_ultralight);
    RUN_TEST(test_devtype_ntag215);
    RUN_TEST(test_devtype_ntag4xx_is_iso_dep_not_type2);
    RUN_TEST(test_devtype_mifare_ultralight);
    RUN_TEST(test_devtype_iso14443_3a);
    RUN_TEST(test_devtype_desfire);
    RUN_TEST(test_devtype_picopass);
    RUN_TEST(test_devtype_type4_felica_and_st25tb_are_not_misclassified);
    RUN_TEST(test_devtype_unknown);
    RUN_TEST(test_devtype_null);
    RUN_TEST(test_block_size_accepts_full_nfcv_range_and_rejects_invalid_values);
    RUN_TEST(test_nfcb_metadata_uses_momentum_byte_layout);
    RUN_TEST(test_nfcb_metadata_rejects_missing_truncated_and_excess_data);
    RUN_TEST(test_uid_reverse_supports_momentum_and_wire_orders);

    /* body parsing */
    RUN_TEST(test_body_pages);
    RUN_TEST(test_body_blocks);
    RUN_TEST(test_body_skip_comments_and_blanks);
    RUN_TEST(test_body_sparse_pages);
    RUN_TEST(test_body_empty_input);
    RUN_TEST(test_body_null_buffer);
    RUN_TEST(test_body_no_newline_at_end);
    RUN_TEST(test_body_unknown_bytes_preserve_data_and_validity);
    RUN_TEST(test_dump_format_supports_32_byte_blocks);
    RUN_TEST(test_dump_format_bounds_checks_small_block_unit_bitmap);

    return UNITY_END();
}
