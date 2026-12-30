/* See COPYING.txt for license details. */

#include "unity.h"
#include "nfc_supported.h"
#include "nfc_st25tb.h"
#include "nfc_mosgortrans.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static void set_bits(uint8_t *data, uint8_t offset, uint8_t count, uint32_t value)
{
    for (uint8_t i = 0; i < count; i++) {
        uint8_t bit = offset + i;
        if ((value >> i) & 1U) data[bit >> 3] |= 1U << (bit & 7U);
        else data[bit >> 3] &= ~(1U << (bit & 7U));
    }
}

static void put_bits(uint8_t *data, uint16_t offset, uint8_t count, uint32_t value)
{
    for (uint8_t i = 0U; i < count; i++) {
        uint16_t bit = offset + i;
        if ((value >> i) & 1U) data[bit >> 3] |= 1U << (bit & 7U);
        else data[bit >> 3] &= ~(1U << (bit & 7U));
    }
}

static void put_bits64(uint8_t *data, uint16_t offset, uint8_t count, uint64_t value)
{
    for (uint8_t i = 0U; i < count; i++) {
        uint16_t bit = offset + i;
        if ((value >> i) & 1U) data[bit >> 3] |= 1U << (bit & 7U);
        else data[bit >> 3] &= ~(1U << (bit & 7U));
    }
}

static void make_bip_datetime(uint8_t *block, uint16_t year, uint8_t month, uint8_t day,
                              uint8_t hour, uint8_t minute, uint8_t second)
{
    put_bits(block, 6, 5, day);
    put_bits(block, 11, 4, month);
    put_bits(block, 15, 5, year - 2000U);
    put_bits(block, 20, 5, hour);
    put_bits(block, 25, 6, minute);
    put_bits(block, 31, 6, second);
}

static void store32(uint8_t *data, uint8_t block, uint32_t value)
{
    uint8_t *p = &data[(size_t)block * 4U];
    p[0] = value;
    p[1] = value >> 8;
    p[2] = value >> 16;
    p[3] = value >> 24;
}

static void make_mykey(uint8_t *data, uint8_t *valid)
{
    memset(data, 0, 128U * 4U);
    memset(valid, 0xFF, 16);
    for (uint8_t block = 0; block < 5U; block++) store32(data, block, UINT32_MAX);
    store32(data, 5, 0x7F000000UL);
    store32(data, 6, 1);
    store32(data, 7, 0x78563412UL);
    store32(data, 8, 0x00261231UL);
    store32(data, 0x12, 0x12000000UL);
    store32(data, 0x18, 0);
    store32(data, 0x19, 1);
    for (uint8_t block = 0x34; block < 0x3C; block++) store32(data, block, UINT32_MAX);
    store32(data, 0x3C, 0x78563412UL ^ 0x10000000UL);
}

static uint32_t mykey_transaction(uint8_t day, uint8_t month, uint16_t year, uint16_t credit)
{
    uint32_t value = ((uint32_t)day << 27) | ((uint32_t)month << 23) |
                     ((uint32_t)(year - 2000U) << 16) | credit;
    return (value >> 24) | ((value >> 8) & 0xFF00U) |
           ((value << 8) & 0xFF0000U) | (value << 24);
}

static void store16_at(uint8_t *data, size_t offset, uint16_t value)
{
    data[offset] = value;
    data[offset + 1U] = value >> 8;
}

static void store32_at(uint8_t *data, size_t offset, uint32_t value)
{
    for (uint8_t i = 0U; i < 4U; i++) data[offset + i] = value >> (i * 8U);
}

static void store32be_at(uint8_t *data, size_t offset, uint32_t value)
{
    for (uint8_t i = 0U; i < 4U; i++) data[offset + 3U - i] = value >> (i * 8U);
}

static void store24be_at(uint8_t *data, size_t offset, uint32_t value)
{
    data[offset] = value >> 16;
    data[offset + 1U] = value >> 8;
    data[offset + 2U] = value;
}

static void make_csc(uint8_t *data, uint8_t *valid)
{
    memset(data, 0, 64U * 16U);
    memset(valid, 0xFF, 8);
    store16_at(data, 4U * 16U, 1234);
    store16_at(data, 4U * 16U + 2U, 2);
    memcpy(&data[8U * 16U], &data[4U * 16U], 4);
    store16_at(data, 2U * 16U + 5U, 2);
    store16_at(data, 2U * 16U + 9U, 500);
    store16_at(data, 9U * 16U, 7);
    data[13U * 16U] = 1;
    uint8_t checksum = 0;
    for (uint8_t i = 0; i < 15U; i++) checksum ^= data[2U * 16U + i];
    data[2U * 16U + 15U] = checksum;
}

static void store48be_at(uint8_t *data, size_t offset, uint64_t value)
{
    for (uint8_t i = 0; i < 6U; i++) data[offset + 5U - i] = value >> (i * 8U);
}

static void make_hworld(uint8_t *data, uint8_t *valid)
{
    memset(data, 0, 64U * 16U);
    memset(valid, 0xFF, 8);
    store48be_at(data, 7U * 16U, 0x543071543071ULL);
    store48be_at(data, 7U * 16U + 10U, 0x5F01015F0101ULL);
    const uint8_t access[15] = {0, 0, 26, 12, 31, 23, 59, 27, 1, 2, 6, 30, 0, 8, 5};
    memcpy(&data[5U * 16U], access, sizeof(access));
}

static void make_metromoney(uint8_t *data, uint8_t *valid)
{
    memset(data, 0, 64U * 16U);
    memset(valid, 0xFF, 8);
    store48be_at(data, 7U * 16U, 0x9C616585E26DULL);
    store16_at(data, 5U * 16U, 1337);
}

static void make_washcity(uint8_t *data, uint8_t *valid)
{
    memset(data, 0, 64U * 16U);
    memset(valid, 0xFF, 8);
    store48be_at(data, 7U * 16U, 0xC78A3D0E1BCDULL);
    data[4U * 16U + 2U] = 0x04;
    data[4U * 16U + 3U] = 0xD2;
}

static void make_microel(uint8_t *data, uint8_t *valid)
{
    memset(data, 0, 64U * 16U);
    memset(valid, 0xFF, 8);
    memcpy(&data[7U * 16U], "\x0B\x98\xAD\x7F\x21\xF3", 6);
    store16_at(data, 4U * 16U + 5U, 1234);
    store16_at(data, 5U * 16U + 5U, 1000);
}

static void make_mizip(uint8_t *data, uint8_t *valid)
{
    memset(data, 0, 64U * 16U);
    memset(valid, 0xFF, 8);
    memcpy(&data[3U * 16U + 10U], "\xB4\xC1\x32\x43\x9E\xEF", 6);
    store16_at(data, 8U * 16U + 1U, 1234);
    store16_at(data, 9U * 16U + 1U, 1000);
}

static void make_aime(uint8_t *data, uint8_t *valid)
{
    static const uint8_t code[10] = {0x30, 0x12, 0x34, 0x56, 0x78,
                                     0x90, 0x12, 0x34, 0x56, 0x78};
    memset(data, 0, 64U * 16U);
    memset(valid, 0xFF, 8);
    store48be_at(data, 3U * 16U, 0x574343467632ULL);
    memcpy(&data[16], "SBSD", 4);
    memcpy(&data[16U + 13U], "\xDE\xAD\x01", 3);
    memcpy(&data[2U * 16U + 6U], code, sizeof(code));
}

static void make_banapass(uint8_t *data, uint8_t *valid)
{
    static const uint8_t code[10] = {0x30, 0x12, 0x34, 0x56, 0x78,
                                     0x90, 0x12, 0x34, 0x56, 0x78};
    memset(data, 0, 64U * 16U);
    memset(valid, 0xFF, 8);
    store48be_at(data, 3U * 16U, 0x6090D00632F5ULL);
    store48be_at(data, 3U * 16U + 10U, 0x574343467632ULL);
    memcpy(&data[16U + 2U], "NBGIC!", 6);
    for (uint8_t i = 0; i < 8U; i++) data[16U + 8U + i] = i + 1U;
    memcpy(&data[2U * 16U + 6U], code, sizeof(code));
}

static uint16_t packed_date(uint16_t year, uint8_t month, uint8_t day)
{
    return ((year - 2000U) << 9) | ((uint16_t)month << 5) | day;
}

static void store16be_at(uint8_t *data, size_t offset, uint16_t value)
{
    data[offset] = value >> 8;
    data[offset + 1U] = value;
}

void test_trt_ticket_balance_and_sale_date(void)
{
    uint8_t pages[60] = {0};
    uint8_t valid[8];
    memset(valid, 0xFF, sizeof(valid));
    pages[12U * 4U] = 0x02;
    uint32_t full = (25UL << 20) | (12UL << 16) | (31UL << 11) | (23UL << 6) | 59UL;
    set_bits(&pages[9U * 4U], 0, 27, full);
    set_bits(&pages[11U * 4U], 3, 20, full & 0xFFFFFU);
    set_bits(&pages[8U * 4U + 2U], 0, 16, 1234);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse(pages, sizeof(pages), valid, sizeof(valid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_TRT, result.type);
    TEST_ASSERT_EQUAL_UINT16(1234, result.balance);
    TEST_ASSERT_EQUAL_UINT16(2025, result.sale_year);
    TEST_ASSERT_EQUAL_UINT8(12, result.sale_month);
    TEST_ASSERT_EQUAL_UINT8(31, result.sale_day);
    TEST_ASSERT_EQUAL_UINT8(23, result.sale_hour);
    TEST_ASSERT_EQUAL_UINT8(59, result.sale_minute);

    set_bits(&pages[11U * 4U], 3, 20, (full & 0xFFFFFU) ^ 1U);
    TEST_ASSERT_FALSE(nfc_supported_parse(pages, sizeof(pages), valid, sizeof(valid), &result));
    set_bits(&pages[11U * 4U], 3, 20, full & 0xFFFFFU);
    valid[11 >> 3] &= ~(1U << 3);
    TEST_ASSERT_FALSE(nfc_supported_parse(pages, sizeof(pages), valid, sizeof(valid), &result));
}

void test_sonicare_head_and_usage_time(void)
{
    uint8_t pages[148] = {0};
    uint8_t valid[19];
    memset(valid, 0xFF, sizeof(valid));
    memcpy(&pages[5U * 4U + 3U], "philips.com/nfcbrushheadtap",
           sizeof("philips.com/nfcbrushheadtap") - 1U);
    pages[34U * 4U] = 0x30;
    pages[36U * 4U] = 0xAC;
    pages[36U * 4U + 1U] = 0x0D;

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse(pages, sizeof(pages), valid, sizeof(valid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_SONICARE, result.type);
    TEST_ASSERT_EQUAL(NFC_SONICARE_HEAD_WHITE, result.head_type);
    TEST_ASSERT_EQUAL_UINT32(3500, result.seconds_brushed);
    pages[34U * 4U] = 0x31;
    TEST_ASSERT_TRUE(nfc_supported_parse(pages, sizeof(pages), valid, sizeof(valid), &result));
    TEST_ASSERT_EQUAL(NFC_SONICARE_HEAD_UNKNOWN, result.head_type);
    valid[36 >> 3] &= ~(1U << 4);
    TEST_ASSERT_FALSE(nfc_supported_parse(pages, sizeof(pages), valid, sizeof(valid), &result));
}

void test_mykey_production_credit_and_history(void)
{
    uint8_t data[128U * 4U];
    uint8_t valid[16];
    const uint8_t otp[4] = {0xFE, 0xFF, 0xFF, 0xFF};
    make_mykey(data, valid);
    store32(data, 0x35, mykey_transaction(31, 12, 2025, 1234));
    store32(data, 0x34, mykey_transaction(1, 1, 2024, 50));

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_st25tb(NFC_ST25TB_TYPE_04K, data, sizeof(data),
                                                valid, sizeof(valid), otp, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_MYKEY, result.type);
    TEST_ASSERT_EQUAL_HEX32(0x12345678, result.serial);
    TEST_ASSERT_EQUAL_UINT16(2026, result.production_year);
    TEST_ASSERT_EQUAL_UINT8(12, result.production_month);
    TEST_ASSERT_EQUAL_UINT8(31, result.production_day);
    TEST_ASSERT_EQUAL_UINT32(18, result.operation_count);
    TEST_ASSERT_TRUE(result.lock_id);
    TEST_ASSERT_FALSE(result.blank);
    TEST_ASSERT_FALSE(result.bricked);
    TEST_ASSERT_EQUAL_UINT8(2, result.history_count);
    TEST_ASSERT_EQUAL_UINT16(2025, result.history[0].year);
    TEST_ASSERT_EQUAL_UINT8(12, result.history[0].month);
    TEST_ASSERT_EQUAL_UINT8(31, result.history[0].day);
    TEST_ASSERT_EQUAL_UINT16(1234, result.history[0].credit);
    TEST_ASSERT_EQUAL_UINT16(2024, result.history[1].year);
    TEST_ASSERT_EQUAL_UINT16(50, result.history[1].credit);

    store32(data, 0x3C, UINT32_MAX);
    TEST_ASSERT_TRUE(nfc_supported_parse_st25tb(NFC_ST25TB_TYPE_X4K, data, sizeof(data),
                                                valid, sizeof(valid), otp, &result));
    TEST_ASSERT_EQUAL_UINT8(0, result.history_count);
}

void test_mykey_blank_bricked_and_invalid_data(void)
{
    uint8_t data[128U * 4U];
    uint8_t valid[16];
    const uint8_t otp[4] = {0xFE, 0xFF, 0xFF, 0xFF};
    nfc_supported_result_t result;
    make_mykey(data, valid);
    store32(data, 0x18, 0x480FCD8FUL);
    store32(data, 0x19, 0x070082C0UL);
    valid[0x35 >> 3] &= ~(1U << (0x35 & 7U));
    TEST_ASSERT_TRUE(nfc_supported_parse_st25tb(NFC_ST25TB_TYPE_04K, data, sizeof(data),
                                                valid, sizeof(valid), otp, &result));
    TEST_ASSERT_TRUE(result.blank);
    TEST_ASSERT_EQUAL_UINT8(0, result.history_count);

    store32(data, 6, 0);
    valid[0x18 >> 3] &= ~(1U << (0x18 & 7U));
    valid[0x19 >> 3] &= ~(1U << (0x19 & 7U));
    TEST_ASSERT_TRUE(nfc_supported_parse_st25tb(NFC_ST25TB_TYPE_04K, data, sizeof(data),
                                                valid, sizeof(valid), otp, &result));
    TEST_ASSERT_TRUE(result.bricked);

    make_mykey(data, valid);
    TEST_ASSERT_FALSE(nfc_supported_parse_st25tb(NFC_ST25TB_TYPE_02K, data, sizeof(data),
                                                 valid, sizeof(valid), otp, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_st25tb(NFC_ST25TB_TYPE_04K, data, 60,
                                                 valid, sizeof(valid), otp, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_st25tb(NFC_ST25TB_TYPE_04K, data, sizeof(data),
                                                 valid, sizeof(valid), NULL, &result));
    store32(data, 0, 0);
    TEST_ASSERT_FALSE(nfc_supported_parse_st25tb(NFC_ST25TB_TYPE_04K, data, sizeof(data),
                                                 valid, sizeof(valid), otp, &result));
    store32(data, 0, UINT32_MAX);
    store32(data, 8, 0x0026123AUL);
    TEST_ASSERT_FALSE(nfc_supported_parse_st25tb(NFC_ST25TB_TYPE_04K, data, sizeof(data),
                                                 valid, sizeof(valid), otp, &result));
    store32(data, 8, 0x00261231UL);
    valid[0x35 >> 3] &= ~(1U << (0x35 & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_st25tb(NFC_ST25TB_TYPE_04K, data, sizeof(data),
                                                 valid, sizeof(valid), otp, &result));
}

void test_csc_balance_topup_and_checksum(void)
{
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    make_csc(data, valid);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_CSC, result.type);
    TEST_ASSERT_EQUAL_HEX32(0x04030201, result.card_uid);
    TEST_ASSERT_EQUAL_UINT16(1234, result.balance);
    TEST_ASSERT_EQUAL_UINT16(500, result.refill_balance);
    TEST_ASSERT_EQUAL_UINT16(2, result.refill_times);
    TEST_ASSERT_EQUAL_UINT16(7, result.card_lives);
    TEST_ASSERT_FALSE(result.new_card);

    data[2U * 16U + 15U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    make_csc(data, valid);
    data[8U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_csc_new_card_and_invalid_inputs(void)
{
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    nfc_supported_result_t result;
    make_csc(data, valid);
    store16_at(data, 2U * 16U + 5U, 1);
    memset(&data[13U * 16U], 0, 16);
    data[2U * 16U + 15U] ^= 1U;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_TRUE(result.new_card);
    TEST_ASSERT_EQUAL_UINT16(1234, result.balance);

    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, 63U * 16U, valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, 3, &result));
    valid[13 >> 3] &= ~(1U << 5);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_hworld_standard_vip_and_invalid_keys(void)
{
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    make_hworld(data, valid);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_HWORLD, result.type);
    TEST_ASSERT_FALSE(result.vip);
    TEST_ASSERT_EQUAL_UINT8(8, result.room_floor);
    TEST_ASSERT_EQUAL_UINT8(5, result.room_number);
    TEST_ASSERT_EQUAL_UINT16(2026, result.check_in.year);
    TEST_ASSERT_EQUAL_UINT8(12, result.check_in.month);
    TEST_ASSERT_EQUAL_UINT8(31, result.check_in.day);
    TEST_ASSERT_EQUAL_UINT8(23, result.check_in.hour);
    TEST_ASSERT_EQUAL_UINT8(59, result.check_in.minute);
    TEST_ASSERT_EQUAL_UINT16(2027, result.expires.year);
    TEST_ASSERT_EQUAL_UINT8(1, result.expires.month);
    TEST_ASSERT_EQUAL_UINT8(2, result.expires.day);
    TEST_ASSERT_EQUAL_UINT8(6, result.expires.hour);
    TEST_ASSERT_EQUAL_UINT8(30, result.expires.minute);

    store48be_at(data, 23U * 16U + 10U, 0x200510241234ULL);
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_TRUE(result.vip);
    data[7U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    make_hworld(data, valid);
    valid[23 >> 3] &= ~(1U << 7);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_metromoney_balance_card_number_and_invalid_data(void)
{
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    make_metromoney(data, valid);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_METROMONEY, result.type);
    TEST_ASSERT_EQUAL_UINT32(1237, result.balance);
    TEST_ASSERT_EQUAL_HEX32(0x04030201, result.card_uid);

    data[7U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    make_metromoney(data, valid);
    store16_at(data, 5U * 16U, 99);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    make_metromoney(data, valid);
    valid[5 >> 3] &= ~(1U << 5);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_washcity_balance_and_invalid_data(void)
{
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    const uint8_t uid[7] = {4, 1, 2, 3, 4, 5, 6};
    make_washcity(data, valid);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_WASHCITY, result.type);
    TEST_ASSERT_EQUAL_UINT32(1234, result.balance);

    data[7U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    make_washcity(data, valid);
    valid[4 >> 3] &= ~(1U << 4);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_microel_credit_and_uid_derived_keys(void)
{
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    uint8_t uid[4] = {1, 2, 3, 4};
    make_microel(data, valid);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_MICROEL, result.type);
    TEST_ASSERT_EQUAL_UINT32(1234, result.balance);
    TEST_ASSERT_EQUAL_UINT16(1000, result.previous_balance);

    uid[0] = 0x20;
    uid[1] = uid[2] = uid[3] = 0;
    memcpy(&data[7U * 16U], "\x61\xF2\xC7\x15\x4B\x99", 6);
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    data[7U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, 3, &result));
}

void test_mizip_credit_selector_capacities_and_invalid_data(void)
{
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    make_mizip(data, valid);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_MIZIP, result.type);
    TEST_ASSERT_EQUAL_UINT32(1234, result.balance);
    TEST_ASSERT_EQUAL_UINT16(1000, result.previous_balance);

    data[10U * 16U] = 0x55;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL_UINT32(1000, result.balance);
    TEST_ASSERT_EQUAL_UINT16(1234, result.previous_balance);
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, 20U * 16U, valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));

    data[3U * 16U + 10U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    make_mizip(data, valid);
    valid[10 >> 3] &= ~(1U << 2);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_hi_uid_key_and_validity(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    const uint8_t uid[7] = {4, 1, 2, 3, 4, 5, 6};
    memset(valid, 0xFF, sizeof(valid));
    memcpy(&data[3U * 16U + 10U], "\x30\x87\x1C\xF6\x0C\xF1", 6);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_HI, result.type);

    data[3U * 16U + 10U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    data[3U * 16U + 10U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, 4, &result));
    valid[0] &= ~(1U << 3);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_hid_credentials_and_invalid_data(void)
{
    static const struct {
        uint8_t bits;
        uint64_t payload;
    } cases[] = {{26, 0x123456}, {35, 0x456789ABULL}, {63, 0x123456789ABCDEF0ULL}};
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    nfc_supported_result_t result;

    for (uint8_t test = 0; test < sizeof(cases) / sizeof(cases[0]); test++) {
        memset(data, 0, sizeof(data));
        memset(valid, 0xFF, sizeof(valid));
        store48be_at(data, 7U * 16U, 0x484944204953ULL);
        uint64_t packed = cases[test].payload | (1ULL << cases[test].bits);
        for (uint8_t i = 0; i < 8U; i++)
            data[5U * 16U + 8U + i] = packed >> ((7U - i) * 8U);
        TEST_ASSERT_TRUE(nfc_supported_parse_classic(
            data, sizeof(data), valid, sizeof(valid), uid, sizeof(uid), &result));
        TEST_ASSERT_EQUAL(NFC_SUPPORTED_HID, result.type);
        TEST_ASSERT_EQUAL_UINT8(cases[test].bits, result.credential_bits);
        TEST_ASSERT_EQUAL_UINT64(cases[test].payload, result.card_number);
    }

    data[7U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), uid, sizeof(uid), &result));
    data[7U * 16U] ^= 1U;
    memset(&data[5U * 16U + 8U], 0, 8);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), uid, sizeof(uid), &result));
    data[5U * 16U + 8U + 3] = 0x04;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), uid, sizeof(uid), &result));
    valid[5 >> 3] &= ~(1U << 5);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), uid, sizeof(uid), &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, 63U * 16U, valid, sizeof(valid), uid, sizeof(uid), &result));
}

void test_aime_access_code_checksum_and_invalid_data(void)
{
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    make_aime(data, valid);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_AIME, result.type);
    TEST_ASSERT_EQUAL_HEX8(0x30, result.access_code[0]);
    TEST_ASSERT_EQUAL_HEX8(0x78, result.access_code[9]);
    TEST_ASSERT_EQUAL_HEX8(0xDE, result.checksum[0]);
    TEST_ASSERT_EQUAL_HEX8(0xAD, result.checksum[1]);
    TEST_ASSERT_EQUAL_HEX8(0x01, result.checksum[2]);

    data[2U * 16U + 6U] = 0x3A;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    make_aime(data, valid);
    data[16] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    make_aime(data, valid);
    data[3U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_two_cities_plantain_troika_and_invalid_data(void)
{
    uint8_t data[256U * 16U] = {0};
    uint8_t valid[32];
    const uint8_t uid[7] = {4, 0x31, 0x16, 0x8A, 0x23, 0x5C, 0x80};
    memset(valid, 0xFF, sizeof(valid));
    memcpy(data, uid, sizeof(uid));
    store48be_at(data, 19U * 16U, 0xE56AC127DD45ULL);
    store16_at(data, 16U * 16U, 6200);
    data[32U * 16U + 2U] = 0x12;
    data[32U * 16U + 3U] = 0x34;
    data[32U * 16U + 4U] = 0x56;
    data[32U * 16U + 5U] = 0x70;
    data[33U * 16U + 5U] = 0x09;
    data[33U * 16U + 6U] = 0xC4;

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_TWO_CITIES, result.type);
    TEST_ASSERT_EQUAL_UINT64(36130104729284868ULL, result.card_number);
    TEST_ASSERT_EQUAL_UINT32(62, result.balance);
    TEST_ASSERT_EQUAL_HEX32(0x01234567, result.troika_number);
    TEST_ASSERT_EQUAL_UINT32(100, result.troika_balance);

    data[19U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    data[19U * 16U] ^= 1U;
    valid[33 >> 3] &= ~(1U << 1);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, 64U * 16U, valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_banapass_access_blank_and_invalid_key(void)
{
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    make_banapass(data, valid);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_BANAPASS, result.type);
    TEST_ASSERT_EQUAL_UINT8(2, result.value_mode);
    TEST_ASSERT_TRUE(result.access_bcd_valid);
    TEST_ASSERT_TRUE(result.access_preamble_valid);
    TEST_ASSERT_EQUAL_MEMORY("NBGIC!", result.magic, 6);
    TEST_ASSERT_EQUAL_HEX8(8, result.checksum[7]);

    data[2U * 16U + 6U] = 0x2A;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_FALSE(result.access_bcd_valid);
    TEST_ASSERT_FALSE(result.access_preamble_valid);
    memset(&data[2U * 16U], 0, 16);
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_TRUE(result.blank);
    data[3U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_banapass_value_block_validation(void)
{
    uint8_t data[64U * 16U];
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    make_banapass(data, valid);
    store48be_at(data, 3U * 16U + 10U, 0x019761AA8082ULL);
    uint8_t *block = &data[2U * 16U];
    store16_at(block, 0, 0x5678);
    store16_at(block, 2, 0x1234);
    store16_at(block, 4, 0xA987);
    store16_at(block, 6, 0xEDCB);
    store16_at(block, 8, 0x5678);
    store16_at(block, 10, 0x1234);
    block[12] = block[14] = 0x42;
    block[13] = block[15] = 0xBD;

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL_UINT8(1, result.value_mode);
    TEST_ASSERT_TRUE(result.value_valid);
    TEST_ASSERT_EQUAL_HEX32(0x12345678, result.balance);
    block[4] ^= 1U;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_FALSE(result.value_valid);
}

void test_umarsh_fields_dates_and_invalid_data(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    memset(valid, 0xFF, sizeof(valid));
    memcpy(&data[32U * 16U], "\x12\x34\x56\x78\xED\xCB\xA9\x87", 8);
    uint8_t *ticket = &data[33U * 16U];
    store16be_at(ticket, 1, packed_date(2026, 12, 31));
    ticket[7] = 7;
    memcpy(ticket + 8, "\xA0\x34\x56\x78\x0A", 5);
    uint8_t *activity = &data[34U * 16U];
    store16be_at(activity, 0, packed_date(2027, 1, 2));
    memcpy(activity + 3, "\x01\x02\x03", 3);
    store16be_at(activity, 6, packed_date(2025, 6, 15));
    store16be_at(activity, 8, 123);
    activity[10] = 45;

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_UMARSH, result.type);
    TEST_ASSERT_EQUAL_HEX32(0x20345678, result.card_uid);
    TEST_ASSERT_EQUAL_HEX8(0x5A, result.region_number);
    TEST_ASSERT_EQUAL_UINT8(7, result.refill_counter);
    TEST_ASSERT_EQUAL_HEX32(0x010203, result.terminal_number);
    TEST_ASSERT_EQUAL_UINT32(12345, result.balance);
    TEST_ASSERT_EQUAL_UINT16(2026, result.expires.year);
    TEST_ASSERT_EQUAL_UINT8(12, result.expires.month);
    TEST_ASSERT_EQUAL_UINT8(31, result.expires.day);
    TEST_ASSERT_EQUAL_UINT16(2027, result.valid_to.year);
    TEST_ASSERT_EQUAL_UINT16(2025, result.last_refill.year);
    TEST_ASSERT_EQUAL_UINT8(15, result.last_refill.day);

    data[32U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    data[32U * 16U] ^= 1U;
    memset(ticket + 8, 0, 4);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    valid[4] &= ~(1U << 2);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_myki_card_number_luhn_and_invalid_files(void)
{
    uint8_t data[8] = {0};
    store16_at(data, 0, 308425U & 0xFFFFU);
    store16_at(data, 2, 308425U >> 16);
    store16_at(data, 4, 10000001UL & 0xFFFFU);
    store16_at(data, 6, 10000001UL >> 16);
    nfc_supported_desfire_file_t file = {
        .data = data, .data_length = sizeof(data), .declared_size = 8, .file_type = 0,
    };
    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_myki(&file, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_MYKI, result.type);
    TEST_ASSERT_EQUAL_UINT64(308425100000015ULL, result.card_number);

    file.file_type = 1;
    TEST_ASSERT_FALSE(nfc_supported_parse_myki(&file, &result));
    file.file_type = 0;
    file.declared_size = 7;
    TEST_ASSERT_FALSE(nfc_supported_parse_myki(&file, &result));
    file.declared_size = 8;
    store16_at(data, 0, 1);
    TEST_ASSERT_FALSE(nfc_supported_parse_myki(&file, &result));
    store16_at(data, 0, 308425U & 0xFFFFU);
    memset(data + 4, 0, 4);
    TEST_ASSERT_FALSE(nfc_supported_parse_myki(&file, &result));
}

void test_itso_card_expiry_and_invalid_files(void)
{
    uint8_t data[32] = {0};
    memcpy(data, "\x00\x00\x00\x12\x34\x63\x35\x97", 8);
    memcpy(data + 8, "\x81\x23\x45\x67\x89\x01\xCD\xEF", 8);
    nfc_supported_desfire_file_t file = {
        .data = data, .data_length = sizeof(data), .declared_size = 32, .file_type = 0,
    };
    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_itso(&file, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_ITSO, result.type);
    TEST_ASSERT_EQUAL_STRING("633597812345678901", result.card_text);
    TEST_ASSERT_EQUAL_UINT16(2141, result.expires.year);
    TEST_ASSERT_EQUAL_UINT8(5, result.expires.month);
    TEST_ASSERT_EQUAL_UINT8(5, result.expires.day);

    data[5] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_itso(&file, &result));
    data[5] ^= 1U;
    file.data_length = 31;
    TEST_ASSERT_FALSE(nfc_supported_parse_itso(&file, &result));
    file.data_length = 32;
    file.file_type = 1;
    TEST_ASSERT_FALSE(nfc_supported_parse_itso(&file, &result));
}

void test_opal_packed_fields_dates_and_invalid_data(void)
{
    uint8_t data[16] = {0};
    nfc_supported_desfire_file_t file = {
        .data = data, .data_length = sizeof(data), .declared_size = sizeof(data),
        .file_type = 0,
    };
    set_bits(data, 0, 32, 123456789UL);
    set_bits(data, 32, 4, 6);
    set_bits(data, 36, 1, 1);
    set_bits(data, 37, 16, 0x1234);
    set_bits(data, 53, 21, 12345);
    set_bits(data, 74, 15, 366);
    set_bits(data, 89, 11, 1234);
    set_bits(data, 100, 3, 4);
    set_bits(data, 103, 4, 6);
    set_bits(data, 107, 1, 1);
    set_bits(data, 108, 4, 9);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_opal(&file, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_OPAL, result.type);
    TEST_ASSERT_EQUAL_UINT32(123456789UL, result.card_number);
    TEST_ASSERT_EQUAL_UINT8(6, result.check_digit);
    TEST_ASSERT_TRUE(result.blocked);
    TEST_ASSERT_EQUAL_UINT32(0x1234, result.operation_count);
    TEST_ASSERT_EQUAL_INT32(12345, result.balance_cents);
    TEST_ASSERT_EQUAL_UINT16(1981, result.expires.year);
    TEST_ASSERT_EQUAL_UINT8(1, result.expires.month);
    TEST_ASSERT_EQUAL_UINT8(1, result.expires.day);
    TEST_ASSERT_EQUAL_UINT8(20, result.expires.hour);
    TEST_ASSERT_EQUAL_UINT8(34, result.expires.minute);
    TEST_ASSERT_EQUAL_UINT8(4, result.transport_mode);
    TEST_ASSERT_EQUAL_UINT8(6, result.transport_usage);
    TEST_ASSERT_TRUE(result.auto_topup);
    TEST_ASSERT_EQUAL_UINT8(9, result.weekly_journeys);
    TEST_ASSERT_EQUAL_STRING("Manly Ferry", nfc_supported_opal_mode(0, 6));
    TEST_ASSERT_EQUAL_STRING("Tap on: transfer from other mode",
                             nfc_supported_opal_usage(6));
    TEST_ASSERT_EQUAL_STRING("Rail / Metro", nfc_supported_opal_mode(0, 0));
    TEST_ASSERT_EQUAL_STRING("Ferry / Light Rail", nfc_supported_opal_mode(1, 0));
    TEST_ASSERT_EQUAL_STRING("Bus", nfc_supported_opal_mode(2, 0));
    TEST_ASSERT_EQUAL_STRING("Unknown mode", nfc_supported_opal_mode(7, 0));
    const char *usages[] = {
        "New / Unused", "Tap on: new journey", "Tap on: transfer from same mode",
        "Tap on: transfer from other mode", "Tap off: distance fare",
        "Tap off: flat fare", "Automated tap off: failed to tap off",
        "Tap off: end of trip without start", "Tap off: reversal", "Tap on: rejected",
    };
    for (uint8_t i = 0; i < 4U; i++)
        TEST_ASSERT_EQUAL_STRING(usages[i], nfc_supported_opal_usage(i));
    for (uint8_t i = 7U; i <= 12U; i++)
        TEST_ASSERT_EQUAL_STRING(usages[i - 3U], nfc_supported_opal_usage(i));
    TEST_ASSERT_EQUAL_STRING("Unknown usage", nfc_supported_opal_usage(13));

    set_bits(data, 53, 21, (1UL << 21) - 1U);
    set_bits(data, 74, 15, 0);
    set_bits(data, 89, 11, 0);
    TEST_ASSERT_TRUE(nfc_supported_parse_opal(&file, &result));
    TEST_ASSERT_EQUAL_INT32(-1, result.balance_cents);
    TEST_ASSERT_EQUAL_UINT16(1980, result.expires.year);
    TEST_ASSERT_EQUAL_UINT8(1, result.expires.day);

    set_bits(data, 32, 4, 10);
    TEST_ASSERT_FALSE(nfc_supported_parse_opal(&file, &result));
    set_bits(data, 32, 4, 0);
    file.declared_size = 15;
    TEST_ASSERT_FALSE(nfc_supported_parse_opal(&file, &result));
    file.declared_size = 16;
    file.data_length = 15;
    TEST_ASSERT_FALSE(nfc_supported_parse_opal(&file, &result));
    file.data_length = 16;
    file.file_type = 1;
    TEST_ASSERT_FALSE(nfc_supported_parse_opal(&file, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_opal(NULL, &result));
}

void test_all_in_one_layouts_serial_and_invalid_data(void)
{
    uint8_t data[40] = {0};
    uint8_t valid[2];
    memset(valid, 0xFF, sizeof(valid));
    data[4U * 4U] = 0x45;
    data[4U * 4U + 1U] = 0xD9;
    data[4U * 4U + 2U] = 2;
    data[4U * 4U + 3U] = 0x34;
    data[5U * 4U] = 0x12;
    data[5U * 4U + 1U] = 0x34;
    data[5U * 4U + 2U] = 0x1A;
    data[8U * 4U] = 3;

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse(data, sizeof(data), valid, sizeof(valid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_ALL_IN_ONE, result.type);
    TEST_ASSERT_EQUAL_HEX32(0x23412341, result.card_uid);
    TEST_ASSERT_EQUAL_UINT16(3, result.card_lives);

    data[5U * 4U + 2U] = 0x1D;
    data[9U * 4U + 1U] = 2;
    TEST_ASSERT_TRUE(nfc_supported_parse(data, sizeof(data), valid, sizeof(valid), &result));
    TEST_ASSERT_EQUAL_UINT16(2, result.card_lives);
    data[5U * 4U + 2U] = 0x12;
    TEST_ASSERT_TRUE(nfc_supported_parse(data, sizeof(data), valid, sizeof(valid), &result));
    TEST_ASSERT_EQUAL_UINT16(137, result.card_lives);
    data[4U * 4U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse(data, sizeof(data), valid, sizeof(valid), &result));
    data[4U * 4U] ^= 1U;
    data[5U * 4U + 2U] = 0x1A;
    valid[1] &= ~(1U << 0);
    TEST_ASSERT_FALSE(nfc_supported_parse(data, sizeof(data), valid, sizeof(valid), &result));
}

void test_smartrider_fields_sorted_trips_and_invalid_data(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    memset(valid, 0xFF, sizeof(valid));
    memcpy(&data[3U * 16U], "\x20\x31\xD1\xE5\x7A\x3B", 6);
    store16_at(data, 14U * 16U + 7U, 1234);
    store16_at(data, 14U, 250);
    store16_at(data, 4U * 16U + 20U, 500);
    store16_at(data, 4U * 16U + 22U, 1000);
    data[5U * 16U + 8U] = 2;
    memcpy(&data[16U + 6U], "\x00\x01\x02\x03\x04", 5);

    store32_at(data, 40U * 16U + 3U, 59UL * 86400UL);
    data[40U * 16U + 7U] = 0x10;
    memcpy(&data[40U * 16U + 8U], "BUS1", 4);
    store16_at(data, 40U * 16U + 13U, 150);
    memcpy(&data[41U * 16U + 8U], "TRN2", 4);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_SMARTRIDER, result.type);
    TEST_ASSERT_EQUAL_UINT32(1234, result.balance);
    TEST_ASSERT_EQUAL_UINT16(250, result.purchase_cost);
    TEST_ASSERT_EQUAL_UINT16(500, result.auto_load_threshold);
    TEST_ASSERT_EQUAL_UINT16(1000, result.auto_load_value);
    TEST_ASSERT_EQUAL_STRING("0001020304", result.card_text);
    TEST_ASSERT_EQUAL_STRING("Student", nfc_supported_smartrider_concession(result.concession));
    TEST_ASSERT_EQUAL_STRING("Unknown", nfc_supported_smartrider_concession(3));
    TEST_ASSERT_EQUAL_STRING("Unknown", nfc_supported_smartrider_concession(17));
    TEST_ASSERT_EQUAL_UINT8(10, result.smartrider_trip_count);
    TEST_ASSERT_EQUAL_UINT32(59UL * 86400UL, result.smartrider_trips[0].timestamp);
    TEST_ASSERT_EQUAL_UINT16(2000, result.smartrider_trips[0].year);
    TEST_ASSERT_EQUAL_UINT8(2, result.smartrider_trips[0].month);
    TEST_ASSERT_EQUAL_UINT8(29, result.smartrider_trips[0].day);
    TEST_ASSERT_EQUAL_UINT16(150, result.smartrider_trips[0].cost);
    TEST_ASSERT_TRUE(result.smartrider_trips[0].tap_on);
    TEST_ASSERT_EQUAL_STRING("BUS1", result.smartrider_trips[0].route);
    TEST_ASSERT_EQUAL_STRING("TRN2", result.smartrider_trips[1].route);
    TEST_ASSERT_EQUAL_UINT16(2000, result.smartrider_trips[1].year);
    TEST_ASSERT_EQUAL_UINT8(1, result.smartrider_trips[1].day);

    data[3U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[3U * 16U] ^= 1U;
    valid[14U >> 3] &= ~(1U << (14U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data) - 16U, valid, sizeof(valid), data, 4U, &result));
}

void test_bip_fields_sorted_history_and_invalid_data(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    memset(valid, 0xFF, sizeof(valid));
    memcpy(&data[3U * 16U], "\x3A\x42\xF3\x3A\xF4\x29", 6);
    memcpy(&data[3U * 16U + 10U], "\x1F\xC2\x35\xAC\x13\x09", 6);
    memcpy(&data[16U + 4U], "\x78\x56\x34\x12", 4);
    store16_at(data, 33U * 16U, 1234);
    store16_at(data, 33U * 16U + 2U, 3);
    make_bip_datetime(&data[21U * 16U], 2026, 12, 31, 23, 59, 58);
    make_bip_datetime(&data[40U * 16U], 2025, 1, 1, 0, 0, 0);
    store16_at(data, 40U * 16U + 9U, 10U << 2U);
    make_bip_datetime(&data[41U * 16U], 2026, 2, 29, 12, 30, 15);
    store16_at(data, 41U * 16U + 9U, 20U << 2U);
    make_bip_datetime(&data[44U * 16U], 2026, 3, 1, 8, 15, 30);
    store16_at(data, 44U * 16U + 10U, 7U << 2U);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_BIP, result.type);
    TEST_ASSERT_EQUAL_UINT32(0x12345678, result.card_number);
    TEST_ASSERT_EQUAL_UINT32(1234, result.balance);
    TEST_ASSERT_EQUAL_UINT16(3, result.bip_flags);
    TEST_ASSERT_EQUAL_UINT16(2026, result.bip_trip_window.year);
    TEST_ASSERT_EQUAL_UINT8(12, result.bip_trip_window.month);
    TEST_ASSERT_EQUAL_UINT8(31, result.bip_trip_window.day);
    TEST_ASSERT_EQUAL_UINT8(23, result.bip_trip_window.hour);
    TEST_ASSERT_EQUAL_UINT8(59, result.bip_trip_window.minute);
    TEST_ASSERT_EQUAL_UINT8(58, result.bip_trip_window.second);
    TEST_ASSERT_EQUAL_UINT8(2, result.bip_top_up_count);
    TEST_ASSERT_EQUAL_UINT16(20, result.bip_top_ups[0].amount);
    TEST_ASSERT_EQUAL_UINT8(2, result.bip_top_ups[0].datetime.month);
    TEST_ASSERT_EQUAL_UINT8(29, result.bip_top_ups[0].datetime.day);
    TEST_ASSERT_EQUAL_UINT8(15, result.bip_top_ups[0].datetime.second);
    TEST_ASSERT_EQUAL_UINT16(10, result.bip_top_ups[1].amount);
    TEST_ASSERT_EQUAL_UINT8(1, result.bip_charge_count);
    TEST_ASSERT_EQUAL_UINT16(7, result.bip_charges[0].amount);
    TEST_ASSERT_EQUAL_UINT8(30, result.bip_charges[0].datetime.second);

    data[3U * 16U + 10U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[3U * 16U + 10U] ^= 1U;
    valid[33U >> 3] &= ~(1U << (33U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data) - 16U, valid, sizeof(valid), data, 4U, &result));
}

void test_charliecard_fields_rotated_history_and_invalid_data(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    memset(valid, 0xFF, sizeof(valid));
    memcpy(data, "\x12\x34\x56\x78", 4);
    memcpy(&data[15U * 16U], "\x5E\xC3\x9B\x02\x2F\x2B", 6);
    memcpy(&data[15U * 16U + 10U], "\xF6\x62\x24\x8E\x7E\x89", 6);
    store16be_at(data, 5U * 16U, 4);
    store16be_at(data, 6U * 16U, 9);
    store24be_at(data, 8U * 16U + 6U, 60);
    store24be_at(data, 9U * 16U + 1U, ((367U & 3U) << 22U) | 100U);
    data[9U * 16U] = 367U >> 2U;
    store16be_at(data, 9U * 16U + 5U, 2468);

    for (uint8_t i = 0; i < 10U; i++) {
        uint8_t block = (6U + i / 6U) * 4U + (i / 2U) % 3U;
        uint8_t *record = &data[(size_t)block * 16U + (i & 1U) * 7U];
        store24be_at(record, 0, i == 3U ? 5000U : 1000U + i);
        store16be_at(record, 3U, ((100U + i) << 3U) | (i & 1U));
        store16be_at(record, 5U, 100U + i * 10U);
    }

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_CHARLIECARD, result.type);
    TEST_ASSERT_EQUAL_UINT32(0x12345678, result.card_number);
    TEST_ASSERT_EQUAL_UINT32(1234, result.balance);
    TEST_ASSERT_EQUAL_UINT16(367, result.charlie_type);
    TEST_ASSERT_EQUAL_UINT32(3, result.operation_count);
    TEST_ASSERT_EQUAL_UINT16(2003, result.check_in.year);
    TEST_ASSERT_EQUAL_UINT8(1, result.check_in.hour);
    TEST_ASSERT_EQUAL_UINT16(2003, result.expires.year);
    TEST_ASSERT_EQUAL_UINT8(13, result.expires.hour);
    TEST_ASSERT_EQUAL_UINT8(20, result.expires.minute);
    TEST_ASSERT_EQUAL_UINT16(103, result.charlie_transactions[0].gate);
    TEST_ASSERT_EQUAL_UINT16(65, result.charlie_transactions[0].amount);
    TEST_ASSERT_TRUE(result.charlie_transactions[0].fare);
    TEST_ASSERT_EQUAL_UINT8(4, result.charlie_transactions[0].datetime.day);
    TEST_ASSERT_EQUAL_UINT8(11, result.charlie_transactions[0].datetime.hour);
    TEST_ASSERT_EQUAL_UINT8(20, result.charlie_transactions[0].datetime.minute);
    TEST_ASSERT_EQUAL_UINT16(102, result.charlie_transactions[1].gate);
    TEST_ASSERT_FALSE(result.charlie_transactions[1].fare);
    TEST_ASSERT_EQUAL_UINT16(104, result.charlie_transactions[9].gate);

    data[9U * 16U + 1U] &= 0xE0U;
    data[9U * 16U + 2U] = 0;
    data[9U * 16U + 3U] = 0;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL_UINT16(0, result.expires.year);

    data[15U * 16U + 10U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[15U * 16U + 10U] ^= 1U;
    valid[26U >> 3U] &= ~(1U << (26U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    valid[26U >> 3U] |= 1U << (26U & 7U);
    valid[9U >> 3U] &= ~(1U << (9U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data) - 16U, valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 3U, &result));
}

void test_kazan_tariffs_dates_counter_and_invalid_data(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    memset(valid, 0xFF, sizeof(valid));
    memcpy(data, "\x12\x34\x56\x78", 4);
    memcpy(&data[35U * 16U], "\x20\x58\xEA\xEE\x84\x46", 6);
    memcpy(&data[35U * 16U + 10U], "\xCB\x9B\x23\x81\x5F\x87", 6);
    memcpy(&data[32U * 16U + 6U], "\x6D\x1A\x0C\x1F\x1B\x01\x01", 7);
    memcpy(&data[34U * 16U + 1U], "\x1A\x0B\x1E\x17\x3B", 5);
    store32_at(data, 36U * 16U, 123);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_KAZAN, result.type);
    TEST_ASSERT_EQUAL_UINT32(0x78563412, result.card_number);
    TEST_ASSERT_EQUAL_UINT8(0x6D, result.tariff);
    TEST_ASSERT_EQUAL_STRING("Tram 60m/10 trips", nfc_supported_kazan_tariff(result.tariff));
    TEST_ASSERT_EQUAL_UINT32(123, result.operation_count);
    TEST_ASSERT_EQUAL_UINT16(2026, result.check_in.year);
    TEST_ASSERT_EQUAL_UINT8(12, result.check_in.month);
    TEST_ASSERT_EQUAL_UINT8(31, result.check_in.day);
    TEST_ASSERT_EQUAL_UINT16(2027, result.expires.year);
    TEST_ASSERT_EQUAL_UINT8(1, result.expires.month);
    TEST_ASSERT_TRUE(result.value_valid);
    TEST_ASSERT_EQUAL_UINT8(30, result.last_refill.day);
    TEST_ASSERT_EQUAL_UINT8(23, result.last_refill.hour);
    TEST_ASSERT_EQUAL_UINT8(59, result.last_refill.minute);
    TEST_ASSERT_EQUAL_STRING("Social adult", nfc_supported_kazan_tariff(0x51));
    TEST_ASSERT_EQUAL_STRING("Ground 1 month", nfc_supported_kazan_tariff(0x67));
    TEST_ASSERT_EQUAL_STRING("Metro trips", nfc_supported_kazan_tariff(0x0F));
    TEST_ASSERT_EQUAL_STRING("Purse", nfc_supported_kazan_tariff(0x53));
    TEST_ASSERT_EQUAL_STRING("Token", nfc_supported_kazan_tariff(0x01));
    TEST_ASSERT_EQUAL_STRING("Unknown", nfc_supported_kazan_tariff(0));

    data[34U * 16U + 3U] = 32;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_FALSE(result.value_valid);
    data[34U * 16U + 3U] = 30;

    memcpy(&data[35U * 16U], "\xE9\x54\x02\x4E\xE7\x54", 6);
    memcpy(&data[35U * 16U + 10U], "\x0C\xD4\x64\xCD\xC1\x00", 6);
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[35U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[35U * 16U] ^= 1U;
    valid[34U >> 3U] &= ~(1U << (34U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    valid[34U >> 3U] |= 1U << (34U & 7U);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data) - 16U, valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 3U, &result));
}

void test_gallagher_credential_integrity_and_capacities(void)
{
    uint8_t data[256U * 16U] = {0};
    uint8_t valid[32];
    memset(valid, 0xFF, sizeof(valid));
    memset(&data[60U * 16U + 8U], 0xFF, 8);
    memcpy(&data[61U * 16U], "www.cardax.com  ", 16);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, 64U * 16U, valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_GALLAGHER, result.type);
    TEST_ASSERT_EQUAL_UINT8(7, result.region_number);
    TEST_ASSERT_EQUAL_UINT16(0xF2F2, result.facility);
    TEST_ASSERT_EQUAL_UINT32(0x2F7979, result.card_number);
    TEST_ASSERT_EQUAL_UINT8(15, result.check_digit);
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_GALLAGHER, result.type);

    data[60U * 16U + 8U] = 0xFE;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, 64U * 16U, valid, sizeof(valid), data, 4U, &result));
    data[60U * 16U + 8U] = 0xFF;
    data[61U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, 64U * 16U, valid, sizeof(valid), data, 4U, &result));
    data[61U * 16U] ^= 1U;
    valid[60U >> 3U] &= ~(1U << (60U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, 64U * 16U, valid, sizeof(valid), data, 4U, &result));
    valid[60U >> 3U] |= 1U << (60U & 7U);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, 64U * 16U - 16U, valid, sizeof(valid), data, 4U, &result));
}

void test_zolotaya_fields_bcd_timestamps_and_invalid_data(void)
{
    static const uint8_t signature[24] = {
        0xE2, 0x87, 0x80, 0x8E, 0x20, 0x87, 0xAE, 0xAB,
        0xAE, 0xF2, 0xA0, 0xEF, 0x20, 0x8A, 0xAE, 0xE0,
        0xAE, 0xAD, 0xA0, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    memset(valid, 0xFF, sizeof(valid));
    memcpy(&data[60U * 16U], signature, 16);
    memcpy(&data[61U * 16U], signature + 16, 8);
    data[61U * 16U + 10U] = 0x12;
    memcpy(&data[62U * 16U + 4U], "\x12\x34\x01\x23\x45\x67\x89\x01\x23\x45", 10);
    data[16U * 16U + 7U] = 0xAB;
    data[16U * 16U + 8U] = 0x12;
    data[16U * 16U + 9U] = 0x34;
    data[16U * 16U + 10U] = 0x56;
    store16_at(data, 17U * 16U + 1U, 0x1234);
    store32_at(data, 17U * 16U + 3U, 1700000000UL);
    store32_at(data, 17U * 16U + 7U, 123456);
    store16_at(data, 17U * 16U + 11U, 42);
    data[18U * 16U + 1U] = 'V';
    memcpy(&data[18U * 16U + 2U], "\x12\x34\x56", 3);
    store32_at(data, 18U * 16U + 6U, 1700000100UL);
    data[18U * 16U + 10U] = 7;
    store32_at(data, 18U * 16U + 11U, 50000);
    store32_at(data, 24U * 16U, 12345);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_ZOLOTAYA_KORONA, result.type);
    TEST_ASSERT_EQUAL_STRING("1234012345678901234", result.zk_card_text);
    TEST_ASSERT_EQUAL_UINT8(12, result.region_number);
    TEST_ASSERT_EQUAL_UINT32(12345, result.balance);
    TEST_ASSERT_EQUAL_UINT32(50000, result.zk_previous_balance);
    TEST_ASSERT_EQUAL_UINT8(11, result.zk_status);
    TEST_ASSERT_EQUAL_UINT16(0x1234, result.zk_sequence);
    TEST_ASSERT_EQUAL_UINT8(0x56, result.zk_discount);
    TEST_ASSERT_EQUAL_UINT16(0x1234, result.zk_refill_machine);
    TEST_ASSERT_EQUAL_UINT32(123456, result.zk_refill_amount);
    TEST_ASSERT_EQUAL_UINT16(42, result.zk_refill_counter);
    TEST_ASSERT_EQUAL_UINT16(2023, result.last_refill.year);
    TEST_ASSERT_EQUAL_UINT8(11, result.last_refill.month);
    TEST_ASSERT_EQUAL_UINT8(14, result.last_refill.day);
    TEST_ASSERT_EQUAL_UINT8(22, result.last_refill.hour);
    TEST_ASSERT_EQUAL_UINT8(13, result.last_refill.minute);
    TEST_ASSERT_EQUAL_UINT8(20, result.last_refill.second);
    TEST_ASSERT_EQUAL_UINT32(123456, result.zk_validator);
    TEST_ASSERT_EQUAL_UINT8('V', result.zk_validator_letter);
    TEST_ASSERT_EQUAL_UINT8(7, result.zk_track);
    TEST_ASSERT_EQUAL_UINT8(15, result.zk_last_trip.minute);
    TEST_ASSERT_EQUAL_UINT8(0, result.zk_last_trip.second);

    data[61U * 16U + 10U] = 0xFA;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[61U * 16U + 10U] = 0x12;
    data[60U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[60U * 16U] ^= 1U;
    valid[17U >> 3U] &= ~(1U << (17U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    valid[17U >> 3U] |= 1U << (17U & 7U);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data) - 16U, valid, sizeof(valid), data, 4U, &result));
}

void test_zolotaya_online_card_tariffs_and_invalid_data(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    memset(valid, 0xFF, sizeof(valid));
    memcpy(&data[60U * 16U + 3U], "\x96\x43\x01\x23\x45\x67\x89\x01\x23\x45", 10);
    data[60U * 16U + 1U] = 0x04;
    data[60U * 16U + 2U] = 0x01;
    data[16U * 16U] = 12;

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_ZOLOTAYA_ONLINE, result.type);
    TEST_ASSERT_EQUAL_STRING("9643012345678901234", result.zk_card_text);
    TEST_ASSERT_EQUAL_UINT16(0x0401, result.zk_tariff);
    TEST_ASSERT_EQUAL_UINT8(12, result.region_number);
    const struct { uint16_t id; const char *name; } tariffs[] = {
        {0x0100, "Standard online"}, {0x0101, "Standard airtag"},
        {0x0121, "Standard airtag"}, {0x0401, "Student 50%"},
        {0x0402, "Student travel"}, {0x0002, "School 50%"},
        {0x0505, "Social family"}, {0x0528, "Social disabled"}, {0, "Unknown"},
    };
    for (uint8_t i = 0; i < sizeof(tariffs) / sizeof(tariffs[0]); i++)
        TEST_ASSERT_EQUAL_STRING(tariffs[i].name,
                                 nfc_supported_zolotaya_online_tariff(tariffs[i].id));

    data[60U * 16U + 4U] = 0x44;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[60U * 16U + 4U] = 0x43;
    data[60U * 16U + 5U] = 0xF1;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[60U * 16U + 5U] = 0x01;
    valid[60U >> 3U] &= ~(1U << (60U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    valid[60U >> 3U] |= 1U << (60U & 7U);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data) - 16U, valid, sizeof(valid), data, 4U, &result));
}

void test_skylanders_key_derivation_and_parser_validation(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    memset(valid, 0xFF, sizeof(valid));
    memcpy(data, "\x01\x02\x03\x04", 4);
    memcpy(&data[3U * 16U], "\x4B\x0B\x20\x10\x7C\xCB", 6);
    data[16U] = 1;
    uint8_t key[6];
    nfc_supported_skylanders_key(data, 0, key);
    TEST_ASSERT_EQUAL_HEX8_ARRAY("\x4B\x0B\x20\x10\x7C\xCB", key, 6);
    nfc_supported_skylanders_key(data, 1, key);
    TEST_ASSERT_EQUAL_HEX8_ARRAY("\xE2\x5A\x7C\xC8\xBD\xA7", key, 6);
    nfc_supported_skylanders_key(data, 2, key);
    TEST_ASSERT_EQUAL_HEX8_ARRAY("\xC4\x37\xA8\x9B\x6A\x64", key, 6);
    nfc_supported_skylanders_key(data, 15, key);
    TEST_ASSERT_EQUAL_HEX8_ARRAY("\xE9\xD8\xC7\x2E\x0B\x49", key, 6);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_SKYLANDERS, result.type);
    TEST_ASSERT_EQUAL_UINT32(1, result.card_number);
    data[16U] = 0;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[16U] = 1;
    data[3U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[3U * 16U] ^= 1U;
    valid[0] &= ~(1U << 1U);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    valid[0] |= 1U << 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 3U, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data) - 16U, valid, sizeof(valid), data, 4U, &result));
}

void test_disney_infinity_sha1_key_and_parser_validation(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    memset(valid, 0xFF, sizeof(valid));
    memcpy(data, "\x01\x02\x03\x04\x05\x06\x07", 7);
    uint8_t key[6];
    nfc_supported_disney_key(data, key);
    TEST_ASSERT_EQUAL_HEX8_ARRAY("\x16\xD8\x2D\x58\x63\x33", key, 6);
    memcpy(&data[3U * 16U], key, 6);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 7U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_DISNEY_INFINITY, result.type);
    data[3U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 7U, &result));
    data[3U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 6U, &result));
    valid[0] &= ~(1U << 3U);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 7U, &result));
    valid[0] |= 1U << 3U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data) - 16U, valid, sizeof(valid), data, 7U, &result));
}

void test_saflok_key_decryption_dates_and_invalid_data(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    memset(valid, 0xFF, sizeof(valid));
    memcpy(data, "\x01\x02\x03\x04", 4);
    uint8_t key[6];
    nfc_supported_saflok_key(data, key);
    TEST_ASSERT_EQUAL_HEX8_ARRAY("\x97\x9E\x97\x4D\xC5\x58", key, 6);
    memcpy(&data[7U * 16U], "\x2A\x2C\x13\xCC\x24\x2A", 6);
    for (uint8_t i = 0; i < 16U; i++) data[16U + i] = i;
    data[32U] = 16;

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_SAFLOK, result.type);
    TEST_ASSERT_EQUAL_UINT16(1224, result.saflok_property);
    TEST_ASSERT_EQUAL_UINT8(8, result.saflok_level);
    TEST_ASSERT_EQUAL_UINT8(106, result.saflok_key_id);
    TEST_ASSERT_EQUAL_UINT16(0x39A6, result.saflok_key_record);
    TEST_ASSERT_EQUAL_UINT16(0x17F4, result.saflok_pass_level);
    TEST_ASSERT_EQUAL_UINT16(0x04C2, result.saflok_sequence);
    TEST_ASSERT_EQUAL_UINT8(0x7E, result.saflok_days);
    TEST_ASSERT_EQUAL_UINT8(2, result.saflok_flags);
    TEST_ASSERT_FALSE(result.saflok_checksum_valid);
    TEST_ASSERT_EQUAL_STRING("Floor Key", nfc_supported_saflok_level(result.saflok_level));
    TEST_ASSERT_EQUAL_STRING("Guest Key", nfc_supported_saflok_level(0));
    TEST_ASSERT_EQUAL_STRING("Primary Programming", nfc_supported_saflok_level(15));
    TEST_ASSERT_EQUAL_STRING("weekdays", nfc_supported_saflok_days(0x7C));
    TEST_ASSERT_EQUAL_STRING("weekends", nfc_supported_saflok_days(3));
    TEST_ASSERT_EQUAL_STRING("none", nfc_supported_saflok_days(0));
    TEST_ASSERT_EQUAL_STRING("custom", nfc_supported_saflok_days(0x7E));
    TEST_ASSERT_EQUAL_UINT16(2160, result.check_in.year);
    TEST_ASSERT_EQUAL_UINT8(2, result.check_in.month);
    TEST_ASSERT_EQUAL_UINT8(15, result.check_in.day);
    TEST_ASSERT_EQUAL_UINT8(17, result.check_in.hour);
    TEST_ASSERT_EQUAL_UINT8(47, result.check_in.minute);
    TEST_ASSERT_EQUAL_UINT16(2161, result.expires.year);
    TEST_ASSERT_EQUAL_UINT8(5, result.expires.month);
    TEST_ASSERT_EQUAL_UINT8(15, result.expires.day);
    TEST_ASSERT_EQUAL_UINT8(10, result.expires.hour);
    TEST_ASSERT_EQUAL_UINT8(17, result.expires.minute);

    data[7U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    data[7U * 16U] ^= 1U;
    valid[0] &= ~(1U << 1U);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data), valid, sizeof(valid), data, 4U, &result));
    valid[0] |= 1U << 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(
        data, sizeof(data) - 16U, valid, sizeof(valid), data, 4U, &result));
}

void test_saflok_ultralight_c_checksum_and_model_gating(void)
{
    uint8_t data[48U * 4U] = {0};
    uint8_t valid[48U / 8U];
    static const uint8_t encoded[17] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
        0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x00, 0x40,
    };
    memset(valid, 0xFF, sizeof(valid));
    memcpy(&data[34U * 4U], encoded, 16U);
    data[38U * 4U] = encoded[16];

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_ultralight_c(
        true, data, sizeof(data), valid, sizeof(valid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_SAFLOK, result.type);
    TEST_ASSERT_TRUE(result.saflok_checksum_valid);
    TEST_ASSERT_EQUAL_UINT16(1224, result.saflok_property);
    TEST_ASSERT_EQUAL_UINT8(2, result.check_in.month);
    TEST_ASSERT_EQUAL_UINT8(15, result.check_in.day);

    data[38U * 4U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_ultralight_c(
        true, data, sizeof(data), valid, sizeof(valid), &result));
    data[38U * 4U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_ultralight_c(
        false, data, sizeof(data), valid, sizeof(valid), &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_ultralight_c(
        true, NULL, sizeof(data), valid, sizeof(valid), &result));
    valid[38U >> 3U] &= ~(1U << (38U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_ultralight_c(
        true, data, sizeof(data), valid, sizeof(valid), &result));
    valid[38U >> 3U] |= 1U << (38U & 7U);
    TEST_ASSERT_FALSE(nfc_supported_parse_ultralight_c(
        "Ultralight C", data, 38U * 4U, valid, sizeof(valid), &result));
}

void test_ppk_variant_keys_and_dual_tickets(void)
{
    static const uint8_t keys[][6] = {
        {0x15, 0xA4, 0x1B, 0xA5, 0x3F, 0x6C},
        {0xE9, 0xE3, 0x26, 0x5B, 0x45, 0xB1},
        {0xC1, 0x14, 0xDE, 0x1A, 0xD9, 0x0F},
    };
    static const nfc_supported_type_t types[] = {
        NFC_SUPPORTED_SZPPK, NFC_SUPPORTED_SKPPK, NFC_SUPPORTED_SEVPPK};
    uint8_t data[256U * 16U] = {0};
    uint8_t valid[32];
    const uint8_t uid[4] = {1, 2, 3, 4};
    memset(valid, 0xFF, sizeof(valid));
    for (uint8_t variant = 0; variant < 3U; variant++) {
        memset(data, 0, sizeof(data));
        memcpy(data + 79U * 16U, keys[variant], 6);
        for (uint8_t second = 0; second < 2U; second++) {
            uint8_t marker_block = second ? 88U : 76U;
            uint8_t value_block = second ? 89U : 77U;
            uint8_t *marker = data + (size_t)marker_block * 16U;
            marker[0] = second ? 0x06 : 0x02;
            store16_at(marker, 1, 8000 + second);
            store16_at(marker, 3, 8001 + second);
            store16_at(marker, 5, 0x9421);
            store16_at(marker, 8, 0x94B4);
            marker[14] = 1;
            data[(size_t)value_block * 16U] = second ? 2U : 10U;
            uint8_t *status = data + (size_t)(value_block + 1U) * 16U;
            status[0] = 0x50;
            status[1] = 0xC3;
            store16_at(status, 3, 0x9421);
            store16_at(status, 6, 0x94B4);
            status[8] = second ? 0x1FU : 0x80U;
            status[10] = second ? 8U : 7U;
        }
        nfc_supported_result_t result;
        TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                     uid, sizeof(uid), &result));
        TEST_ASSERT_EQUAL(types[variant], result.type);
        TEST_ASSERT_EQUAL_UINT8(0x02, result.plantain_tickets[0].marker);
        TEST_ASSERT_EQUAL_UINT8(10, result.plantain_tickets[0].rides);
        TEST_ASSERT_EQUAL_UINT16(0x9421, result.plantain_tickets[0].departure);
        TEST_ASSERT_EQUAL_UINT16(0x94B4, result.plantain_tickets[0].destination);
        TEST_ASSERT_EQUAL_UINT16(2021, result.plantain_tickets[0].valid_from.year);
        TEST_ASSERT_EQUAL_UINT8(11, result.plantain_tickets[0].valid_from.month);
        TEST_ASSERT_EQUAL_UINT8(26, result.plantain_tickets[0].valid_from.day);
        TEST_ASSERT_EQUAL_UINT8(0x80, result.plantain_tickets[0].status);
        TEST_ASSERT_EQUAL_UINT8(7, result.plantain_tickets[0].count);
        TEST_ASSERT_EQUAL_UINT8(0x06, result.plantain_tickets[1].marker);
        TEST_ASSERT_EQUAL_UINT8(2, result.plantain_tickets[1].rides);
        TEST_ASSERT_EQUAL_UINT8(0x1F, result.plantain_tickets[1].status);
        TEST_ASSERT_EQUAL_UINT8(2014, result.plantain_tickets[0].tap_time.year);
        TEST_ASSERT_EQUAL_UINT8(17, result.plantain_tickets[0].tap_time.hour);
        TEST_ASSERT_EQUAL_UINT8(20, result.plantain_tickets[0].tap_time.minute);
    }
    data[79U * 16U] ^= 1U;
    nfc_supported_result_t result;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    data[79U * 16U] ^= 1U;
    valid[90U >> 3U] &= ~(1U << (90U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_social_moscow_identity_luhn_and_transport(void)
{
    uint8_t data[64U * 16U] = {0};
    uint8_t valid[8];
    const uint8_t uid[4] = {1, 2, 3, 4};
    memset(valid, 0xFF, sizeof(valid));
    memcpy(data + 63U * 16U, "\x51\x11\x9D\xAE\x52\x16", 6);
    memcpy(data + 63U * 16U + 10U, "\xD8\xA2\x74\xB2\xE0\x26", 6);
    uint8_t *identity = data + 60U * 16U;
    put_bits(identity, 8, 24, 0x123456);
    put_bits(identity, 32, 8, 0x78);
    put_bits64(identity, 40, 40, 0x123456789AULL);
    put_bits(identity, 80, 4, 8);
    identity[11] = 26;
    identity[12] = 12;
    identity[13] = 6;
    identity[14] = 30;
    put_bits64(data + 21U * 16U, 8, 64, 0x0102030405060708ULL);
    uint8_t *record = data + 4U * 16U;
    put_bits(record, 0, 10, 0x106);
    put_bits(record, 52, 4, 2);
    put_bits(record, 20, 32, 123456789);
    put_bits(record, 56, 16, 100);
    put_bits(record, 157, 16, 200);
    put_bits(record, 173, 16, 300);
    record = data + 16U * 16U;
    put_bits(record, 0, 10, 0x110);
    put_bits(record, 52, 4, 6);
    put_bits(record, 20, 32, 987654321);
    put_bits(record, 56, 16, 100);
    put_bits(record, 157, 16, 200);
    put_bits(record, 173, 16, 300);
    put_bits(record, 197, 10, 5);

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_SOCIAL_MOSCOW, result.type);
    TEST_ASSERT_EQUAL_UINT64(123463800345679008ULL, result.social_number);
    TEST_ASSERT_EQUAL_UINT64(0x0102030405060708ULL, result.social_omc);
    TEST_ASSERT_EQUAL_UINT32(0x123456, result.social_code);
    TEST_ASSERT_EQUAL_UINT8(0x78, result.social_region);
    TEST_ASSERT_EQUAL_UINT8(8, result.social_control);
    TEST_ASSERT_EQUAL_UINT16(2026, result.valid_to.year);
    TEST_ASSERT_EQUAL_UINT8(12, result.valid_to.month);
    TEST_ASSERT_TRUE(result.mosgortrans[0].valid);
    TEST_ASSERT_TRUE(result.mosgortrans[1].valid);
    TEST_ASSERT_EQUAL_UINT32(123456789, result.mosgortrans[0].number);
    TEST_ASSERT_EQUAL_UINT32(987654321, result.mosgortrans[1].number);

    put_bits(identity, 80, 4, 7);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    put_bits(identity, 80, 4, 8);
    data[63U * 16U + 10U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    data[63U * 16U + 10U] ^= 1U;
    valid[5U >> 3U] &= ~(1U << 5U);
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_FALSE(result.mosgortrans[0].valid);
}

void test_mosgortrans_layout_2_and_6_records(void)
{
    uint8_t block[32] = {0};
    put_bits(block, 0, 10, 0x106);
    put_bits(block, 52, 4, 2);
    put_bits(block, 20, 32, 123456789);
    put_bits(block, 56, 16, 100);
    put_bits(block, 157, 16, 200);
    put_bits(block, 173, 16, 300);
    put_bits(block, 221, 16, 7);
    put_bits(block, 141, 16, 250);
    put_bits(block, 129, 12, 500);
    put_bits(block, 219, 6, 30);
    nfc_mosgortrans_record_t result;
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_TRUE(result.valid);
    TEST_ASSERT_EQUAL_UINT16(2, result.layout);
    TEST_ASSERT_EQUAL_UINT32(123456789, result.number);
    TEST_ASSERT_EQUAL_UINT16(1992, result.use_before.year);
    TEST_ASSERT_EQUAL_UINT8(4, result.use_before.month);
    TEST_ASSERT_EQUAL_UINT8(9, result.use_before.day);
    TEST_ASSERT_EQUAL_UINT8(7, result.valid_from.month);
    TEST_ASSERT_EQUAL_UINT8(18, result.valid_from.day);
    TEST_ASSERT_EQUAL_UINT8(10, result.valid_to.month);
    TEST_ASSERT_EQUAL_UINT8(26, result.valid_to.day);
    TEST_ASSERT_EQUAL_UINT16(7, result.total_trips);
    TEST_ASSERT_EQUAL_UINT8(6, result.trip.day);
    TEST_ASSERT_EQUAL_UINT8(8, result.trip.hour);
    TEST_ASSERT_EQUAL_UINT8(20, result.trip.minute);
    TEST_ASSERT_EQUAL_UINT8(30, result.trip.second);

    memset(block, 0, sizeof(block));
    put_bits(block, 0, 10, 0x110);
    put_bits(block, 52, 4, 6);
    put_bits(block, 20, 32, 987654321);
    put_bits(block, 56, 16, 100);
    put_bits(block, 157, 16, 200);
    put_bits(block, 173, 16, 300);
    put_bits(block, 197, 10, 5);
    put_bits(block, 223, 16, 9);
    put_bits(block, 141, 16, 250);
    put_bits(block, 129, 12, 500);
    put_bits(block, 193, 4, 3);
    put_bits(block, 213, 10, 456);
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT16(6, result.layout);
    TEST_ASSERT_EQUAL_UINT32(987654321, result.number);
    TEST_ASSERT_EQUAL_UINT16(5, result.remaining_trips);
    TEST_ASSERT_EQUAL_UINT16(9, result.total_trips);
    TEST_ASSERT_EQUAL_UINT16(3528, result.validator);
    TEST_ASSERT_EQUAL_UINT8(6, result.trip.day);
    TEST_ASSERT_EQUAL_UINT8(8, result.trip.hour);
    TEST_ASSERT_EQUAL_UINT8(20, result.trip.minute);

    put_bits(block, 0, 10, 1);
    TEST_ASSERT_FALSE(nfc_mosgortrans_parse(block, &result));
    put_bits(block, 0, 10, 0x106);
    put_bits(block, 52, 4, 3);
    TEST_ASSERT_FALSE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_FALSE(nfc_mosgortrans_parse(NULL, &result));
    TEST_ASSERT_FALSE(nfc_mosgortrans_parse(block, NULL));
}

void test_mosgortrans_layout_8_and_A_records(void)
{
    uint8_t block[32] = {0};
    put_bits(block, 0, 10, 0x10A);
    put_bits(block, 52, 4, 8);
    put_bits(block, 20, 32, 12345);
    put_bits(block, 56, 16, 100);
    put_bits(block, 128, 16, 1000);
    put_bits(block, 144, 8, 30);
    put_bits(block, 168, 8, 4);
    put_bits(block, 177, 15, 1234);
    nfc_mosgortrans_record_t result;
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT16(8, result.layout);
    TEST_ASSERT_EQUAL_UINT16(1994, result.valid_from.year);
    TEST_ASSERT_EQUAL_UINT8(9, result.valid_from.month);
    TEST_ASSERT_EQUAL_UINT8(26, result.valid_from.day);
    TEST_ASSERT_EQUAL_UINT8(10, result.valid_to.month);
    TEST_ASSERT_EQUAL_UINT8(26, result.valid_to.day);
    TEST_ASSERT_EQUAL_UINT16(4, result.remaining_trips);
    TEST_ASSERT_EQUAL_UINT16(1234, result.validator);

    memset(block, 0, sizeof(block));
    put_bits(block, 0, 10, 0x117);
    put_bits(block, 52, 4, 10);
    put_bits(block, 20, 32, 67890);
    put_bits(block, 64, 12, 1000);
    put_bits(block, 76, 19, 3000);
    put_bits(block, 96, 19, 2000);
    put_bits(block, 119, 7, 30);
    put_bits(block, 128, 8, 6);
    put_bits(block, 136, 16, 2345);
    put_bits(block, 126, 2, 1);
    put_bits(block, 152, 2, 1);
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT16(10, result.layout);
    TEST_ASSERT_EQUAL_UINT16(2018, result.valid_from.year);
    TEST_ASSERT_EQUAL_UINT8(9, result.valid_from.month);
    TEST_ASSERT_EQUAL_UINT8(26, result.valid_from.day);
    TEST_ASSERT_EQUAL_UINT8(28, result.valid_to.day);
    TEST_ASSERT_EQUAL_UINT8(1, result.valid_to.hour);
    TEST_ASSERT_EQUAL_UINT8(59, result.valid_to.minute);
    TEST_ASSERT_EQUAL_UINT8(27, result.trip.day);
    TEST_ASSERT_EQUAL_UINT8(9, result.trip.hour);
    TEST_ASSERT_EQUAL_UINT8(20, result.trip.minute);
    TEST_ASSERT_EQUAL_UINT8(9, result.transfer.hour);
    TEST_ASSERT_EQUAL_UINT8(50, result.transfer.minute);
    TEST_ASSERT_EQUAL_UINT16(6, result.remaining_trips);
    TEST_ASSERT_EQUAL_UINT16(2345, result.validator);
    TEST_ASSERT_EQUAL_UINT8(1, result.transport);
}

void test_mosgortrans_layout_C_and_D_records(void)
{
    uint8_t block[32] = {0};
    nfc_mosgortrans_record_t result;
    for (uint8_t layout = 12U; layout <= 13U; layout++) {
        memset(block, 0, sizeof(block));
        put_bits(block, 0, 10, 0x10E);
        put_bits(block, 52, 4, layout);
        put_bits(block, 20, 32, 24680);
        if (layout == 12U) put_bits(block, 56, 16, 50);
        else put_bits(block, 64, 16, 50);
        put_bits(block, 128, 16, 2000);
        put_bits(block, 144, 8, 45);
        put_bits(block, 166, 10, 7);
        put_bits(block, 176, 16, 2345);
        put_bits(block, 224, 16, 1000);
        put_bits(block, 240, 11, 600);
        if (layout == 13U) put_bits(block, 155, 5, 30);
        TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
        TEST_ASSERT_EQUAL_UINT16(layout, result.layout);
        TEST_ASSERT_EQUAL_UINT32(24680, result.number);
        TEST_ASSERT_EQUAL_UINT16(1992, result.use_before.year);
        TEST_ASSERT_EQUAL_UINT8(2, result.use_before.month);
        TEST_ASSERT_EQUAL_UINT8(19, result.use_before.day);
        TEST_ASSERT_EQUAL_UINT16(1997, result.valid_from.year);
        TEST_ASSERT_EQUAL_UINT8(6, result.valid_from.month);
        TEST_ASSERT_EQUAL_UINT8(22, result.valid_from.day);
        TEST_ASSERT_EQUAL_UINT8(8, result.valid_to.month);
        TEST_ASSERT_EQUAL_UINT8(6, result.valid_to.day);
        TEST_ASSERT_EQUAL_UINT16(7, result.remaining_trips);
        TEST_ASSERT_EQUAL_UINT16(2345, result.validator);
        TEST_ASSERT_EQUAL_UINT16(1994, result.trip.year);
        TEST_ASSERT_EQUAL_UINT8(9, result.trip.month);
        TEST_ASSERT_EQUAL_UINT8(26, result.trip.day);
        TEST_ASSERT_EQUAL_UINT8(10, result.trip.hour);
        TEST_ASSERT_EQUAL_UINT8(0, result.trip.minute);
        if (layout == 13U) {
            TEST_ASSERT_EQUAL_UINT8(10, result.transfer.hour);
            TEST_ASSERT_EQUAL_UINT8(30, result.transfer.minute);
        }
    }
}

void test_mosgortrans_layout_E1_and_E2_records(void)
{
    uint8_t block[32] = {0};
    put_bits(block, 0, 10, 0x106);
    put_bits(block, 52, 9, 0xE1);
    put_bits(block, 20, 32, 13579);
    put_bits(block, 61, 16, 50);
    put_bits(block, 128, 16, 2345);
    put_bits(block, 144, 16, 1000);
    put_bits(block, 160, 11, 600);
    put_bits(block, 196, 19, 12345);
    put_bits(block, 171, 2, 1);
    put_bits(block, 173, 2, 2);
    nfc_mosgortrans_record_t result;
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT16(0xE1, result.layout);
    TEST_ASSERT_EQUAL_UINT32(13579, result.number);
    TEST_ASSERT_EQUAL_UINT32(123, result.remaining_funds);
    TEST_ASSERT_EQUAL_UINT16(2345, result.validator);
    TEST_ASSERT_EQUAL_UINT16(1994, result.trip.year);
    TEST_ASSERT_EQUAL_UINT8(9, result.trip.month);
    TEST_ASSERT_EQUAL_UINT8(26, result.trip.day);
    TEST_ASSERT_EQUAL_UINT8(10, result.trip.hour);
    TEST_ASSERT_EQUAL_UINT8(3, result.transport);

    memset(block, 0, sizeof(block));
    put_bits(block, 0, 10, 0x108);
    put_bits(block, 52, 9, 0xE2);
    put_bits(block, 20, 32, 97531);
    put_bits(block, 71, 16, 50);
    put_bits(block, 97, 16, 1000);
    put_bits(block, 113, 9, 10);
    put_bits(block, 131, 20, 3000);
    put_bits(block, 154, 8, 30);
    put_bits(block, 163, 2, 3);
    put_bits(block, 167, 10, 8);
    put_bits(block, 177, 16, 3456);
    put_bits(block, 196, 20, 100);
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT16(0xE2, result.layout);
    TEST_ASSERT_EQUAL_UINT8(10, result.valid_to.month);
    TEST_ASSERT_EQUAL_UINT8(6, result.valid_to.day);
    TEST_ASSERT_EQUAL_UINT8(28, result.trip.day);
    TEST_ASSERT_EQUAL_UINT8(0, result.trip.hour);
    TEST_ASSERT_EQUAL_UINT8(20, result.trip.minute);
    TEST_ASSERT_EQUAL_UINT8(0, result.transfer.hour);
    TEST_ASSERT_EQUAL_UINT8(50, result.transfer.minute);
    TEST_ASSERT_EQUAL_UINT16(8, result.remaining_trips);
    TEST_ASSERT_EQUAL_UINT16(3456, result.validator);
    TEST_ASSERT_EQUAL_UINT8(2, result.transport);
    put_bits(block, 113, 9, 0);
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT8(9, result.valid_to.month);
    TEST_ASSERT_EQUAL_UINT8(28, result.valid_to.day);
}

void test_mosgortrans_layout_E3_and_E4_records(void)
{
    uint8_t block[32] = {0};
    put_bits(block, 0, 10, 0x10A);
    put_bits(block, 52, 9, 0xE3);
    put_bits(block, 20, 32, 112233);
    put_bits(block, 61, 16, 50);
    put_bits(block, 188, 22, 123456);
    put_bits(block, 128, 16, 2345);
    put_bits(block, 144, 23, 2000);
    put_bits(block, 210, 2, 2);
    put_bits(block, 178, 2, 1);
    put_bits(block, 180, 2, 1);
    nfc_mosgortrans_record_t result;
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT16(0xE3, result.layout);
    TEST_ASSERT_EQUAL_UINT32(112233, result.number);
    TEST_ASSERT_EQUAL_UINT32(123456, result.remaining_funds);
    TEST_ASSERT_EQUAL_UINT16(2016, result.trip.year);
    TEST_ASSERT_EQUAL_UINT8(1, result.trip.month);
    TEST_ASSERT_EQUAL_UINT8(1, result.trip.day);
    TEST_ASSERT_EQUAL_UINT8(9, result.trip.hour);
    TEST_ASSERT_EQUAL_UINT8(20, result.trip.minute);
    TEST_ASSERT_EQUAL_UINT8(2, result.fare);
    TEST_ASSERT_EQUAL_UINT8(1, result.transport);

    memset(block, 0, sizeof(block));
    put_bits(block, 0, 10, 0x110);
    put_bits(block, 52, 9, 0xE4);
    put_bits(block, 20, 32, 445566);
    put_bits(block, 71, 13, 50);
    put_bits(block, 94, 13, 1000);
    put_bits(block, 107, 9, 10);
    put_bits(block, 128, 20, 3000);
    put_bits(block, 152, 7, 30);
    put_bits(block, 159, 2, 1);
    put_bits(block, 161, 2, 1);
    put_bits(block, 169, 10, 8);
    put_bits(block, 179, 16, 3456);
    put_bits(block, 195, 20, 100);
    put_bits(block, 215, 1, 1);
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT16(0xE4, result.layout);
    TEST_ASSERT_EQUAL_UINT16(2018, result.valid_from.year);
    TEST_ASSERT_EQUAL_UINT8(9, result.valid_from.month);
    TEST_ASSERT_EQUAL_UINT8(26, result.valid_from.day);
    TEST_ASSERT_EQUAL_UINT8(10, result.valid_to.month);
    TEST_ASSERT_EQUAL_UINT8(6, result.valid_to.day);
    TEST_ASSERT_EQUAL_UINT8(28, result.trip.day);
    TEST_ASSERT_EQUAL_UINT8(0, result.trip.hour);
    TEST_ASSERT_EQUAL_UINT8(20, result.trip.minute);
    TEST_ASSERT_EQUAL_UINT8(0, result.transfer.hour);
    TEST_ASSERT_EQUAL_UINT8(50, result.transfer.minute);
    TEST_ASSERT_EQUAL_UINT16(8, result.remaining_trips);
    TEST_ASSERT_EQUAL_UINT8(1, result.transport);
    put_bits(block, 215, 1, 0);
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT8(9, result.valid_to.month);
    TEST_ASSERT_EQUAL_UINT8(28, result.valid_to.day);
    TEST_ASSERT_EQUAL_UINT8(1, result.valid_to.hour);
    TEST_ASSERT_EQUAL_UINT8(59, result.valid_to.minute);
}

void test_mosgortrans_layout_E5_E6_and_F_records(void)
{
    uint8_t block[32] = {0};
    put_bits(block, 0, 10, 0x106);
    put_bits(block, 52, 9, 0xE5);
    put_bits(block, 20, 32, 123456);
    put_bits(block, 61, 13, 50);
    put_bits(block, 84, 23, 3000);
    put_bits(block, 128, 23, 2000);
    put_bits(block, 151, 7, 30);
    put_bits(block, 158, 7, 40);
    put_bits(block, 167, 19, 12345);
    put_bits(block, 186, 16, 2345);
    nfc_mosgortrans_record_t result;
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT16(0xE5, result.layout);
    TEST_ASSERT_EQUAL_UINT32(123, result.remaining_funds);
    TEST_ASSERT_EQUAL_UINT16(2019, result.trip.year);
    TEST_ASSERT_EQUAL_UINT8(1, result.trip.day);
    TEST_ASSERT_EQUAL_UINT8(9, result.trip.hour);
    TEST_ASSERT_EQUAL_UINT8(20, result.trip.minute);
    TEST_ASSERT_EQUAL_UINT8(9, result.metro_trip.hour);
    TEST_ASSERT_EQUAL_UINT8(50, result.metro_trip.minute);
    TEST_ASSERT_EQUAL_UINT8(10, result.transfer.hour);
    TEST_ASSERT_EQUAL_UINT8(0, result.transfer.minute);
    TEST_ASSERT_EQUAL_UINT16(2345, result.validator);

    memset(block, 0, sizeof(block));
    put_bits(block, 0, 10, 0x108);
    put_bits(block, 52, 9, 0xE6);
    put_bits(block, 20, 32, 654321);
    put_bits(block, 71, 13, 50);
    put_bits(block, 94, 23, 1000000);
    put_bits(block, 128, 20, 3000);
    put_bits(block, 148, 20, 100);
    put_bits(block, 168, 7, 30);
    put_bits(block, 182, 7, 9);
    put_bits(block, 189, 16, 3456);
    TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
    TEST_ASSERT_EQUAL_UINT16(0xE6, result.layout);
    TEST_ASSERT_EQUAL_UINT16(2020, result.trip.year);
    TEST_ASSERT_EQUAL_UINT8(11, result.trip.month);
    TEST_ASSERT_EQUAL_UINT8(26, result.trip.day);
    TEST_ASSERT_EQUAL_UINT8(11, result.trip.hour);
    TEST_ASSERT_EQUAL_UINT8(0, result.trip.minute);
    TEST_ASSERT_EQUAL_UINT8(11, result.metro_trip.hour);
    TEST_ASSERT_EQUAL_UINT8(30, result.metro_trip.minute);
    TEST_ASSERT_EQUAL_UINT16(9, result.remaining_trips);

    for (uint16_t layout = 0x3C0BU; layout <= 0x3CCBU; layout += 0xC0U) {
        memset(block, 0, sizeof(block));
        put_bits(block, 0, 10, 0x10E);
        put_bits(block, 52, 14, layout);
        put_bits(block, 20, 32, 998877);
        put_bits(block, 66, 16, 1000);
        put_bits(block, 82, 16, 1100);
        TEST_ASSERT_TRUE(nfc_mosgortrans_parse(block, &result));
        TEST_ASSERT_EQUAL_UINT16(layout, result.layout);
        TEST_ASSERT_EQUAL_UINT32(998877, result.number);
        TEST_ASSERT_EQUAL_UINT16(1994, result.valid_from.year);
        TEST_ASSERT_EQUAL_UINT8(9, result.valid_from.month);
        TEST_ASSERT_EQUAL_UINT8(26, result.valid_from.day);
        TEST_ASSERT_EQUAL_UINT16(1995, result.valid_to.year);
        TEST_ASSERT_EQUAL_UINT8(1, result.valid_to.month);
        TEST_ASSERT_EQUAL_UINT8(4, result.valid_to.day);
    }
}

void test_troika_key_models_and_bounded_transport_records(void)
{
    uint8_t data[256U * 16U] = {0};
    uint8_t valid[32];
    const uint8_t uid[4] = {1, 2, 3, 4};
    memset(valid, 0xFF, sizeof(valid));
    memcpy(data + 47U * 16U, "\xCD\x4C\x61\xC2\x6E\x3D", 6);
    uint8_t *record = data + 32U * 16U;
    put_bits(record, 0, 10, 0x106);
    put_bits(record, 52, 4, 2);
    put_bits(record, 20, 32, 123456789);
    put_bits(record, 56, 16, 100);
    put_bits(record, 157, 16, 200);
    put_bits(record, 173, 16, 300);
    put_bits(record, 221, 16, 7);
    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, 64U * 16U, valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_TROIKA, result.type);
    TEST_ASSERT_TRUE(result.mosgortrans[0].valid);
    TEST_ASSERT_EQUAL_UINT32(123456789, result.mosgortrans[0].number);

    valid[33U >> 3U] &= ~(1U << (33U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, 64U * 16U, valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    valid[33U >> 3U] |= 1U << (33U & 7U);
    data[47U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, 64U * 16U, valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));

    memset(data, 0, sizeof(data));
    memcpy(data + 35U * 16U, "\xA7\x3F\x5D\xC1\xD3\x33", 6);
    record = data + 28U * 16U;
    put_bits(record, 0, 10, 0x110);
    put_bits(record, 52, 4, 6);
    put_bits(record, 20, 32, 987654321);
    put_bits(record, 56, 16, 100);
    put_bits(record, 157, 16, 200);
    put_bits(record, 173, 16, 300);
    put_bits(record, 197, 10, 5);
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_TROIKA, result.type);
    TEST_ASSERT_TRUE(result.mosgortrans[1].valid);
    TEST_ASSERT_EQUAL_UINT16(5, result.mosgortrans[1].remaining_trips);
}

void test_ventra_products_transactions_expiry_and_invalid_data(void)
{
    uint8_t data[15U * 4U] = {0};
    uint8_t valid[2] = {0xFF, 0xFF};
    uint16_t hard = (27U << 9U) | (1U << 5U) | 15U;
    data[16] = 0x0A;
    data[17] = 4;
    data[19] = hard;
    data[20] = hard >> 8U;
    data[22] = 2;
    data[12] = 2;
    data[28] = 0x34;
    data[29] = 0x12;
    uint16_t packed_time = ((10U * 60U + 30U) << 5U) | 6U;
    data[32] = packed_time;
    data[33] = packed_time >> 8U;
    data[34] = 2;
    data[36] = 5;
    data[39] = 20;
    data[41] = 0x34;
    data[42] = 0x12;
    data[43] = 1;
    packed_time = (9U * 60U) << 5U | 1U;
    data[48] = packed_time;
    data[49] = packed_time >> 8U;
    data[50] = 1;
    data[52] = 4;
    data[58] = 123;
    data[59] = 2;

    nfc_supported_datetime_t now = { .year = 2027, .month = 1, .day = 13, .hour = 11 };
    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_ventra(data, sizeof(data), valid, sizeof(valid),
                                                &now, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_VENTRA, result.type);
    TEST_ASSERT_EQUAL_UINT8(2, result.ventra_product);
    TEST_ASSERT_FALSE(result.ventra_pass);
    TEST_ASSERT_EQUAL_UINT8(2, result.ventra_state);
    TEST_ASSERT_EQUAL_UINT8(2, result.ventra_rides);
    TEST_ASSERT_EQUAL_UINT32(5, result.operation_count);
    TEST_ASSERT_EQUAL_UINT8(0, result.ventra_current);
    TEST_ASSERT_EQUAL_UINT16(2027, result.ventra_soft_expiry.year);
    TEST_ASSERT_EQUAL_UINT8(1, result.ventra_soft_expiry.month);
    TEST_ASSERT_EQUAL_UINT8(13, result.ventra_soft_expiry.day);
    TEST_ASSERT_EQUAL_UINT8(12, result.ventra_soft_expiry.hour);
    TEST_ASSERT_EQUAL_UINT8(10, result.ventra_soft_expiry.minute);
    TEST_ASSERT_EQUAL_UINT8(10, result.ventra_transactions[0].datetime.hour);
    TEST_ASSERT_EQUAL_UINT8(30, result.ventra_transactions[0].datetime.minute);
    TEST_ASSERT_EQUAL_UINT8(1, result.ventra_transactions[0].line);
    TEST_ASSERT_EQUAL_UINT16(0x1234, result.ventra_transactions[0].location);
    TEST_ASSERT_EQUAL_UINT8(4, result.ventra_transactions[1].sequence);
    TEST_ASSERT_EQUAL_UINT16(0x1234, result.ventra_tvm);
    TEST_ASSERT_EQUAL_UINT16(2027, result.expires.year);
    TEST_ASSERT_EQUAL_UINT8(1, result.expires.month);
    TEST_ASSERT_EQUAL_UINT8(15, result.expires.day);
    TEST_ASSERT_TRUE(nfc_supported_parse(data, sizeof(data), valid, sizeof(valid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_VENTRA, result.type);

    data[22] = 3;
    data[37] = (uint8_t)(((12U * 60U) << 7U | 5U) >> 8U);
    data[38] = (uint8_t)(((12U * 60U) << 7U | 5U) >> 16U);
    data[40] = 2;
    TEST_ASSERT_TRUE(nfc_supported_parse_ventra(data, sizeof(data), valid, sizeof(valid),
                                                &now, &result));
    TEST_ASSERT_TRUE(result.ventra_pass);
    TEST_ASSERT_EQUAL_UINT8(13, result.ventra_soft_expiry.day);
    TEST_ASSERT_EQUAL_UINT8(12, result.ventra_soft_expiry.hour);
    TEST_ASSERT_EQUAL_UINT8(0, result.ventra_soft_expiry.minute);

    now.hour = 12;
    now.minute = 1;
    TEST_ASSERT_TRUE(nfc_supported_parse_ventra(data, sizeof(data), valid, sizeof(valid),
                                                &now, &result));
    TEST_ASSERT_EQUAL_UINT8(4, result.ventra_state);
    now.day = 15;
    now.hour = now.minute = 0;
    TEST_ASSERT_TRUE(nfc_supported_parse_ventra(data, sizeof(data), valid, sizeof(valid),
                                                &now, &result));
    TEST_ASSERT_EQUAL_UINT8(4, result.ventra_state);

    data[16] = 0;
    TEST_ASSERT_FALSE(nfc_supported_parse_ventra(data, sizeof(data), valid, sizeof(valid),
                                                 NULL, &result));
    data[16] = 0x0A;
    data[19] = 0;
    data[20] = 0;
    TEST_ASSERT_FALSE(nfc_supported_parse_ventra(data, sizeof(data), valid, sizeof(valid),
                                                 NULL, &result));
    data[19] = hard;
    data[20] = hard >> 8U;
    valid[10U >> 3U] &= ~(1U << (10U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_ventra(data, sizeof(data), valid, sizeof(valid),
                                                 NULL, &result));
    valid[10U >> 3U] |= 1U << (10U & 7U);
    TEST_ASSERT_FALSE(nfc_supported_parse_ventra(data, 14U * 4U, valid, sizeof(valid),
                                                 NULL, &result));
}

void test_plantain_purse_refill_tickets_and_invalid_data(void)
{
    uint8_t data[256U * 16U] = {0};
    uint8_t valid[32];
    const uint8_t uid[4] = {1, 2, 3, 4};
    memset(valid, 0xFF, sizeof(valid));
    memcpy(data + 35U * 16U, "\x26\x97\x3E\xA7\x43\x21", 6);
    store32_at(data, 16U * 16U, 6200);
    data[21U * 16U] = 3;
    data[21U * 16U + 1U] = 4;
    data[21U * 16U + 2U] = 0xA0;
    data[21U * 16U + 3U] = 0x86;
    data[21U * 16U + 4U] = 0x01;
    store16_at(data, 20U * 16U + 4U, 1234);
    store16_at(data, 20U * 16U + 6U, 4500);
    data[18U * 16U + 2U] = 0x40;
    data[18U * 16U + 3U] = 0x0D;
    data[18U * 16U + 4U] = 0x03;
    data[18U * 16U + 8U] = 0x10;
    data[18U * 16U + 9U] = 0x27;
    data[107U * 16U + 10U] = 1;

    data[101U * 16U] = 0x33;
    store16_at(data, 101U * 16U + 1U, 8000);
    store16_at(data, 101U * 16U + 3U, 8001);
    store16_at(data, 101U * 16U + 5U, 0x9421);
    store16_at(data, 101U * 16U + 8U, 0x94B4);
    data[101U * 16U + 14U] = 1;
    data[104U * 16U] = 1;
    data[105U * 16U] = 0x50;
    data[105U * 16U + 1U] = 0xC3;
    data[105U * 16U + 8U] = 0x80;
    store16_at(data, 105U * 16U + 3U, 0x9421);
    store16_at(data, 105U * 16U + 6U, 0x94B4);
    data[105U * 16U + 10U] = 7;
    for (uint8_t i = 0; i < 6U; i++) data[110U * 16U + 2U + i] = i + 1U;

    data[102U * 16U] = 0x34;
    store16_at(data, 102U * 16U + 1U, 9000);
    store16_at(data, 102U * 16U + 3U, 9001);
    data[108U * 16U] = 2;
    data[109U * 16U + 8U] = 0x1E;
    data[109U * 16U + 10U] = 8;
    for (uint8_t i = 0; i < 6U; i++) data[110U * 16U + 7U + i] = i + 11U;

    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_PLANTAIN, result.type);
    TEST_ASSERT_EQUAL_UINT64(0x04030201, result.card_number);
    TEST_ASSERT_EQUAL_UINT32(62, result.balance);
    TEST_ASSERT_EQUAL_UINT8(3, result.plantain_metro);
    TEST_ASSERT_EQUAL_UINT8(4, result.plantain_ground);
    TEST_ASSERT_EQUAL_UINT16(2010, result.plantain_last_trip.year);
    TEST_ASSERT_EQUAL_UINT8(3, result.plantain_last_trip.month);
    TEST_ASSERT_EQUAL_UINT8(11, result.plantain_last_trip.day);
    TEST_ASSERT_EQUAL_UINT8(10, result.plantain_last_trip.hour);
    TEST_ASSERT_EQUAL_UINT8(40, result.plantain_last_trip.minute);
    TEST_ASSERT_EQUAL_UINT16(1234, result.plantain_validator);
    TEST_ASSERT_EQUAL_UINT16(45, result.plantain_fare);
    TEST_ASSERT_EQUAL_UINT8(5, result.plantain_last_payment.month);
    TEST_ASSERT_EQUAL_UINT8(19, result.plantain_last_payment.day);
    TEST_ASSERT_EQUAL_UINT32(100, result.plantain_payment_amount);
    TEST_ASSERT_TRUE(result.plantain_ppk_keys);
    TEST_ASSERT_EQUAL_UINT8(0x33, result.plantain_tickets[0].marker);
    TEST_ASSERT_EQUAL_UINT8(1, result.plantain_tickets[0].rides);
    TEST_ASSERT_EQUAL_UINT8(0x80, result.plantain_tickets[0].status);
    TEST_ASSERT_EQUAL_UINT16(0x9421, result.plantain_tickets[0].departure);
    TEST_ASSERT_EQUAL_UINT16(0x94B4, result.plantain_tickets[0].destination);
    TEST_ASSERT_EQUAL_UINT16(2021, result.plantain_tickets[0].valid_from.year);
    TEST_ASSERT_EQUAL_UINT8(11, result.plantain_tickets[0].valid_from.month);
    TEST_ASSERT_EQUAL_UINT8(26, result.plantain_tickets[0].valid_from.day);
    TEST_ASSERT_EQUAL_UINT8(27, result.plantain_tickets[0].valid_until.day);
    TEST_ASSERT_EQUAL_UINT8(2014, result.plantain_tickets[0].tap_time.year);
    TEST_ASSERT_EQUAL_UINT8(17, result.plantain_tickets[0].tap_time.hour);
    TEST_ASSERT_EQUAL_UINT8(20, result.plantain_tickets[0].tap_time.minute);
    TEST_ASSERT_EQUAL_UINT64(0x0B0504030201, result.plantain_tickets[0].system_number);
    TEST_ASSERT_EQUAL_UINT8(7, result.plantain_tickets[0].count);
    TEST_ASSERT_EQUAL_UINT8(0x34, result.plantain_tickets[1].marker);
    TEST_ASSERT_EQUAL_UINT8(2, result.plantain_tickets[1].rides);
    TEST_ASSERT_EQUAL_UINT8(0x1E, result.plantain_tickets[1].status);
    TEST_ASSERT_EQUAL_UINT64(0x100F0E0D0C0B, result.plantain_tickets[1].system_number);

    TEST_ASSERT_TRUE(nfc_supported_parse_classic(data, 64U * 16U, valid, sizeof(valid),
                                                 uid, sizeof(uid), &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_PLANTAIN, result.type);
    TEST_ASSERT_EQUAL_UINT8(0, result.plantain_tickets[0].marker);
    TEST_ASSERT_FALSE(result.plantain_ppk_keys);

    data[35U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    data[35U * 16U] ^= 1U;
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, 3U, &result));
    valid[105U >> 3U] &= ~(1U << (105U & 7U));
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, sizeof(data), valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
    valid[105U >> 3U] |= 1U << (105U & 7U);
    TEST_ASSERT_FALSE(nfc_supported_parse_classic(data, 20U * 16U, valid, sizeof(valid),
                                                  uid, sizeof(uid), &result));
}

void test_clipper_summary_history_zones_and_invalid_files(void)
{
    uint8_t identity_data[5] = {0};
    uint8_t cash_data[32] = {0};
    uint8_t index_data[16];
    uint8_t history_data[512] = {0};
    memset(index_data, 0xFF, sizeof(index_data));
    index_data[0] = 1;
    index_data[1] = 0;
    store32be_at(identity_data, 1, 123456789);
    store16be_at(cash_data, 2, 42);
    store32be_at(cash_data, 4, 2208988800UL + 1700000000UL);
    store16be_at(cash_data, 8, 0x1234);
    store16be_at(cash_data, 16, 99);
    store16be_at(cash_data, 18, (uint16_t)-1234);
    uint8_t *record = history_data + 32U;
    record[0] = 0x10;
    store16be_at(record, 2, 4);
    store16be_at(record, 6, 250);
    store16be_at(record, 10, 42);
    store32be_at(record, 12, 2208988800UL + 1700000000UL);
    store32be_at(record, 16, 2208988800UL + 1700000060UL);
    store16be_at(record, 20, 1);
    store16be_at(record, 22, 2);

    nfc_supported_desfire_file_t identity = {
        .data = identity_data, .data_length = sizeof(identity_data), .declared_size = 5, .file_type = 0};
    nfc_supported_desfire_file_t cash = {
        .data = cash_data, .data_length = sizeof(cash_data), .declared_size = 32, .file_type = 1};
    nfc_supported_desfire_file_t index = {
        .data = index_data, .data_length = sizeof(index_data), .declared_size = 16, .file_type = 1};
    nfc_supported_desfire_file_t history = {
        .data = history_data, .data_length = sizeof(history_data), .declared_size = 512, .file_type = 0};
    nfc_supported_result_t result;
    TEST_ASSERT_TRUE(nfc_supported_parse_clipper(&identity, &cash, &index, &history, true, &result));
    TEST_ASSERT_EQUAL(NFC_SUPPORTED_CLIPPER, result.type);
    TEST_ASSERT_EQUAL_UINT32(123456789, result.card_number);
    TEST_ASSERT_EQUAL_INT32(-1234, result.balance_cents);
    TEST_ASSERT_EQUAL_UINT16(42, result.refill_times);
    TEST_ASSERT_EQUAL_UINT16(0x1234, result.terminal_number);
    TEST_ASSERT_EQUAL_UINT16(99, result.operation_count);
    TEST_ASSERT_EQUAL_UINT16(2023, result.last_refill.year);
    TEST_ASSERT_EQUAL_UINT8(11, result.last_refill.month);
    TEST_ASSERT_EQUAL_UINT8(14, result.last_refill.day);
    TEST_ASSERT_EQUAL_UINT8(22, result.last_refill.hour);
    TEST_ASSERT_EQUAL_UINT8(13, result.last_refill.minute);
    TEST_ASSERT_EQUAL_UINT8(1, result.transport_mode);
    TEST_ASSERT_EQUAL_UINT8(2, result.clipper_history_count);
    TEST_ASSERT_EQUAL_UINT8(1, result.clipper_history_records[0]);

    nfc_supported_result_t event;
    TEST_ASSERT_TRUE(nfc_supported_clipper_event(history_data, 1, &event));
    TEST_ASSERT_EQUAL_UINT16(4, event.clipper_agency);
    TEST_ASSERT_EQUAL_INT32(250, event.balance_cents);
    TEST_ASSERT_EQUAL_UINT16(42, event.clipper_vehicle);
    TEST_ASSERT_EQUAL_UINT16(1, event.clipper_zone_on);
    TEST_ASSERT_EQUAL_UINT16(2, event.clipper_zone_off);
    TEST_ASSERT_EQUAL_UINT16(2023, event.check_in.year);
    TEST_ASSERT_EQUAL_UINT8(22, event.check_in.hour);
    TEST_ASSERT_EQUAL_UINT8(14, event.expires.minute);

    record[0] = 0;
    TEST_ASSERT_FALSE(nfc_supported_clipper_event(history_data, 1, &event));
    record[0] = 0x10;
    TEST_ASSERT_FALSE(nfc_supported_clipper_event(history_data, 16, &event));
    TEST_ASSERT_FALSE(nfc_supported_clipper_event(NULL, 1, &event));
    history.file_type = 1;
    TEST_ASSERT_FALSE(nfc_supported_parse_clipper(&identity, &cash, &index, &history, false, &result));
    history.file_type = 0;
    history.data_length = 511;
    TEST_ASSERT_FALSE(nfc_supported_parse_clipper(&identity, &cash, &index, &history, false, &result));
    history.data_length = 512;
    cash.file_type = 0;
    TEST_ASSERT_FALSE(nfc_supported_parse_clipper(&identity, &cash, &index, &history, false, &result));
    cash.file_type = 1;
    identity.data_length = 4;
    TEST_ASSERT_FALSE(nfc_supported_parse_clipper(&identity, &cash, &index, &history, false, &result));
}

void test_aic_felica_identity_vendors_and_invalid_data(void)
{
    uint8_t data[131U * 16U] = {0};
    uint8_t valid[17] = {0};
    uint8_t pmm[8] = {0};
    pmm[1] = 0xF0;
    valid[0] = 1U;
    valid[130U >> 3U] = 1U << (130U & 7U);
    static const uint8_t vendors[] = {0x2A, 0x3A, 0x68, 0x78, 0x79};
    static const char *const names[] = {
        "Bandai Namco Passport", "Bandai Namco Passport (Old)",
        "Konami e-amusement pass", "SEGA Aime", "Taito NESiCA",
    };
    nfc_supported_result_t result;
    for (uint8_t i = 0; i < sizeof(vendors); i++) {
        data[130U * 16U + 9U] = vendors[i];
        TEST_ASSERT_TRUE(nfc_supported_parse_felica(pmm, data, sizeof(data),
                                                    valid, sizeof(valid), &result));
        TEST_ASSERT_EQUAL(NFC_SUPPORTED_AIC, result.type);
        TEST_ASSERT_EQUAL_HEX8(vendors[i], result.aic_vendor);
        TEST_ASSERT_EQUAL_STRING(names[i], nfc_supported_aic_vendor(result.aic_vendor));
    }
    TEST_ASSERT_NULL(nfc_supported_aic_vendor(0));
    data[130U * 16U + 9U] = 0;
    TEST_ASSERT_FALSE(nfc_supported_parse_felica(pmm, data, sizeof(data),
                                                 valid, sizeof(valid), &result));
    data[130U * 16U + 9U] = 0x78;
    data[130U * 16U + 8U] = 1;
    TEST_ASSERT_FALSE(nfc_supported_parse_felica(pmm, data, sizeof(data),
                                                 valid, sizeof(valid), &result));
    data[130U * 16U + 8U] = 0;
    pmm[1] = 0xF1;
    TEST_ASSERT_TRUE(nfc_supported_parse_felica(pmm, data, sizeof(data),
                                                valid, sizeof(valid), &result));
    pmm[1] = 0x01;
    TEST_ASSERT_FALSE(nfc_supported_parse_felica(pmm, data, sizeof(data),
                                                 valid, sizeof(valid), &result));
    pmm[1] = 0xF0;
    valid[130U >> 3U] = 0;
    TEST_ASSERT_FALSE(nfc_supported_parse_felica(pmm, data, sizeof(data),
                                                 valid, sizeof(valid), &result));
    valid[130U >> 3U] = 1U << (130U & 7U);
    TEST_ASSERT_FALSE(nfc_supported_parse_felica(pmm, data, 130U * 16U,
                                                 valid, sizeof(valid), &result));
    TEST_ASSERT_FALSE(nfc_supported_parse_felica(NULL, data, sizeof(data),
                                                 valid, sizeof(valid), &result));
}

void test_supported_parsers_reject_truncated_and_unknown_data(void)
{
    uint8_t data[148] = {0};
    nfc_supported_result_t result;
    TEST_ASSERT_FALSE(nfc_supported_parse(data, 15, NULL, 0, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse(data, sizeof(data), NULL, 0, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse(NULL, 0, NULL, 0, &result));
    TEST_ASSERT_FALSE(nfc_supported_parse(data, sizeof(data), NULL, 0, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_trt_ticket_balance_and_sale_date);
    RUN_TEST(test_sonicare_head_and_usage_time);
    RUN_TEST(test_mykey_production_credit_and_history);
    RUN_TEST(test_mykey_blank_bricked_and_invalid_data);
    RUN_TEST(test_csc_balance_topup_and_checksum);
    RUN_TEST(test_csc_new_card_and_invalid_inputs);
    RUN_TEST(test_hworld_standard_vip_and_invalid_keys);
    RUN_TEST(test_metromoney_balance_card_number_and_invalid_data);
    RUN_TEST(test_washcity_balance_and_invalid_data);
    RUN_TEST(test_microel_credit_and_uid_derived_keys);
    RUN_TEST(test_mizip_credit_selector_capacities_and_invalid_data);
    RUN_TEST(test_hi_uid_key_and_validity);
    RUN_TEST(test_hid_credentials_and_invalid_data);
    RUN_TEST(test_aime_access_code_checksum_and_invalid_data);
    RUN_TEST(test_two_cities_plantain_troika_and_invalid_data);
    RUN_TEST(test_banapass_access_blank_and_invalid_key);
    RUN_TEST(test_banapass_value_block_validation);
    RUN_TEST(test_umarsh_fields_dates_and_invalid_data);
    RUN_TEST(test_myki_card_number_luhn_and_invalid_files);
    RUN_TEST(test_itso_card_expiry_and_invalid_files);
    RUN_TEST(test_opal_packed_fields_dates_and_invalid_data);
    RUN_TEST(test_all_in_one_layouts_serial_and_invalid_data);
    RUN_TEST(test_smartrider_fields_sorted_trips_and_invalid_data);
    RUN_TEST(test_bip_fields_sorted_history_and_invalid_data);
    RUN_TEST(test_charliecard_fields_rotated_history_and_invalid_data);
    RUN_TEST(test_kazan_tariffs_dates_counter_and_invalid_data);
    RUN_TEST(test_gallagher_credential_integrity_and_capacities);
    RUN_TEST(test_zolotaya_fields_bcd_timestamps_and_invalid_data);
    RUN_TEST(test_zolotaya_online_card_tariffs_and_invalid_data);
    RUN_TEST(test_skylanders_key_derivation_and_parser_validation);
    RUN_TEST(test_disney_infinity_sha1_key_and_parser_validation);
    RUN_TEST(test_saflok_key_decryption_dates_and_invalid_data);
    RUN_TEST(test_saflok_ultralight_c_checksum_and_model_gating);
    RUN_TEST(test_ppk_variant_keys_and_dual_tickets);
    RUN_TEST(test_social_moscow_identity_luhn_and_transport);
    RUN_TEST(test_mosgortrans_layout_2_and_6_records);
    RUN_TEST(test_mosgortrans_layout_8_and_A_records);
    RUN_TEST(test_mosgortrans_layout_C_and_D_records);
    RUN_TEST(test_mosgortrans_layout_E1_and_E2_records);
    RUN_TEST(test_mosgortrans_layout_E3_and_E4_records);
    RUN_TEST(test_mosgortrans_layout_E5_E6_and_F_records);
    RUN_TEST(test_troika_key_models_and_bounded_transport_records);
    RUN_TEST(test_ventra_products_transactions_expiry_and_invalid_data);
    RUN_TEST(test_plantain_purse_refill_tickets_and_invalid_data);
    RUN_TEST(test_clipper_summary_history_zones_and_invalid_files);
    RUN_TEST(test_aic_felica_identity_vendors_and_invalid_data);
    RUN_TEST(test_supported_parsers_reject_truncated_and_unknown_data);
    return UNITY_END();
}
