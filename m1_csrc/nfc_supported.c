/* See COPYING.txt for license details. */

#include "nfc_supported.h"
#include "gallagher_table.h"
#include "sha1_oneblock.h"
#include "nfc_felica.h"
#include "nfc_st25tb.h"
#include "m1_clock_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool nfc_supported_parse_charlie(const uint8_t *data, size_t length,
                                        const uint8_t *valid_bits,
                                        size_t valid_bits_bytes,
                                        const uint8_t *uid, size_t uid_len,
                                        nfc_supported_result_t *out);
static bool nfc_supported_parse_zolotaya(const uint8_t *data, size_t length,
                                         const uint8_t *valid_bits,
                                         size_t valid_bits_bytes,
                                         nfc_supported_result_t *out);
static void nfc_supported_unix_date(uint32_t timestamp, nfc_supported_datetime_t *out);
static void nfc_supported_days_to_date(uint32_t days, uint16_t epoch,
                                       nfc_supported_datetime_t *out);
static uint8_t nfc_supported_luhn(uint64_t number);

static bool nfc_supported_pages_valid(size_t first, size_t last,
                                      const uint8_t *valid_bits, size_t valid_bytes)
{
    if (!valid_bits) return true;
    for (size_t page = first; page <= last; page++) {
        if ((page >> 3) >= valid_bytes ||
            (valid_bits[page >> 3] & (1U << (page & 7U))) == 0)
            return false;
    }
    return true;
}

static uint32_t nfc_supported_bits(const uint8_t *data, uint8_t offset, uint8_t count)
{
    uint32_t result = 0;
    for (uint8_t i = 0; i < count; i++) {
        uint8_t bit = offset + i;
        result |= (uint32_t)((data[bit >> 3] >> (bit & 7U)) & 1U) << i;
    }
    return result;
}

static bool nfc_supported_parse_trt(const uint8_t *data, size_t length,
                                    const uint8_t *valid_bits, size_t valid_bytes,
                                    nfc_supported_result_t *out)
{
    if (length < 60U) return false;
    uint8_t latest_page;
    if (data[12U * 4U] == 0x02U) latest_page = 12;
    else if (data[14U * 4U] == 0x02U) latest_page = 14;
    else return false;

    if (!nfc_supported_pages_valid(latest_page - 1U, latest_page, valid_bits, valid_bytes) ||
        !nfc_supported_pages_valid(8, 9, valid_bits, valid_bytes))
        return false;
    uint32_t partial = nfc_supported_bits(&data[(latest_page - 1U) * 4U], 3, 20);
    uint32_t full = nfc_supported_bits(&data[9U * 4U], 0, 27);
    if (partial == 0 || full == 0 || partial != (full & 0xFFFFFU)) return false;

    out->type = NFC_SUPPORTED_TRT;
    out->sale_year = ((full >> 20) & 0x7FU) + 2000U;
    out->sale_month = (full >> 16) & 0x0FU;
    out->sale_day = (full >> 11) & 0x1FU;
    out->sale_hour = (full >> 6) & 0x1FU;
    out->sale_minute = full & 0x3FU;
    out->balance = (uint16_t)nfc_supported_bits(&data[8U * 4U + 2U], 0, 16);
    return true;
}

static bool nfc_supported_parse_sonicare(const uint8_t *data, size_t length,
                                         const uint8_t *valid_bits, size_t valid_bytes,
                                         nfc_supported_result_t *out)
{
    static const char link[] = "philips.com/nfcbrushheadtap";
    const size_t link_offset = 5U * 4U + 3U;
    if (length < 37U * 4U || length - link_offset < sizeof(link) - 1U ||
        memcmp(&data[link_offset], link, sizeof(link) - 1U) != 0 ||
        !nfc_supported_pages_valid(5, 11, valid_bits, valid_bytes) ||
        !nfc_supported_pages_valid(34, 36, valid_bits, valid_bytes))
        return false;

    out->type = NFC_SUPPORTED_SONICARE;
    out->head_type = data[34U * 4U] == 0x30U ? NFC_SONICARE_HEAD_WHITE :
                                               NFC_SONICARE_HEAD_UNKNOWN;
    out->seconds_brushed = (uint32_t)data[36U * 4U] |
                           ((uint32_t)data[36U * 4U + 1U] << 8);
    return true;
}

static bool nfc_supported_parse_all_in_one(const uint8_t *data, size_t length,
                                           const uint8_t *valid_bits, size_t valid_bits_bytes,
                                           nfc_supported_result_t *out)
{
    if (length < 9U * 4U || data[4U * 4U] != 0x45U || data[4U * 4U + 1U] != 0xD9U ||
        !nfc_supported_pages_valid(4, 5, valid_bits, valid_bits_bytes))
        return false;
    uint8_t layout = data[5U * 4U + 2U] & 0x0FU;
    if (layout == 0x0AU) {
        if (!nfc_supported_pages_valid(8, 8, valid_bits, valid_bits_bytes)) return false;
        out->card_lives = data[8U * 4U];
    } else if (layout == 0x0DU) {
        if (length < 10U * 4U ||
            !nfc_supported_pages_valid(9, 9, valid_bits, valid_bits_bytes))
            return false;
        out->card_lives = data[9U * 4U + 1U];
    } else {
        out->card_lives = 137;
    }
    out->card_uid = ((uint32_t)(data[4U * 4U + 2U] & 0x0FU) << 28) |
        ((uint32_t)data[4U * 4U + 3U] << 20) |
        ((uint32_t)data[5U * 4U] << 12) | ((uint32_t)data[5U * 4U + 1U] << 4) |
        (data[5U * 4U + 2U] >> 4);
    out->type = NFC_SUPPORTED_ALL_IN_ONE;
    return true;
}

static void nfc_supported_ventra_subtract_days(nfc_supported_datetime_t *date, uint8_t days)
{
    while (days-- > 0U) {
        if (date->day > 1U) {
            date->day--;
        } else {
            if (date->month > 1U) date->month--;
            else {
                date->month = 12U;
                date->year--;
            }
            date->day = clock_days_in_month(date->year, date->month);
        }
    }
}

static void nfc_supported_ventra_add_minutes(nfc_supported_datetime_t *date, int minutes)
{
    int value = date->hour * 60 + date->minute + minutes;
    while (value < 0) {
        value += 1440;
        nfc_supported_ventra_subtract_days(date, 1);
    }
    while (value >= 1440) {
        value -= 1440;
        if (++date->day > clock_days_in_month(date->year, date->month)) {
            date->day = 1U;
            if (++date->month > 12U) {
                date->month = 1U;
                date->year++;
            }
        }
    }
    date->hour = value / 60;
    date->minute = value % 60;
}

static int nfc_supported_ventra_compare(const nfc_supported_datetime_t *left,
                                        const nfc_supported_datetime_t *right)
{
    if (left->year != right->year) return left->year < right->year ? -1 : 1;
    if (left->month != right->month) return left->month < right->month ? -1 : 1;
    if (left->day != right->day) return left->day < right->day ? -1 : 1;
    if (left->hour != right->hour) return left->hour < right->hour ? -1 : 1;
    if (left->minute != right->minute) return left->minute < right->minute ? -1 : 1;
    return 0;
}

static void nfc_supported_ventra_transaction(const uint8_t *data, uint8_t page,
                                             const nfc_supported_datetime_t *hard_expiry,
                                             nfc_supported_ventra_transaction_t *out)
{
    const uint8_t *record = data + (size_t)page * 4U;
    uint16_t packed_time = record[0] | ((uint16_t)record[1] << 8U);
    out->type = packed_time & 0x1FU;
    packed_time >>= 5U;
    out->datetime = *hard_expiry;
    nfc_supported_ventra_subtract_days(&out->datetime, record[2]);
    out->datetime.hour = (packed_time & 0x7FFU) / 60U;
    out->datetime.minute = (packed_time & 0x7FFU) % 60U;
    uint32_t work = record[4] | ((uint16_t)record[5] << 8U) |
                    ((uint32_t)record[6] << 16U);
    out->sequence = work & 0x7FU;
    out->minutes_active = record[7];
    out->location = record[9] | ((uint16_t)record[10] << 8U);
    out->line = record[11];
}

bool nfc_supported_parse_ventra(const uint8_t *data, size_t length,
                                const uint8_t *valid_bits, size_t valid_bits_bytes,
                                const nfc_supported_datetime_t *now,
                                nfc_supported_result_t *out)
{
    if (!data || !out || length < 15U * 4U ||
        !nfc_supported_pages_valid(3, 14, valid_bits, valid_bits_bytes) ||
        data[16] != 0x0AU || data[17] != 4U || data[18] != 0U ||
        data[24] != 0U || data[25] != 0U || data[26] != 0U)
        return false;
    memset(out, 0, sizeof(*out));
    uint16_t packed_date = data[19] | ((uint16_t)data[20] << 8U);
    out->expires.day = packed_date & 0x1FU;
    out->expires.month = (packed_date >> 5U) & 0x0FU;
    out->expires.year = (packed_date >> 9U) + 2000U;
    if (out->expires.month == 0U || out->expires.month > 12U || out->expires.day == 0U ||
        out->expires.day > clock_days_in_month(out->expires.year, out->expires.month))
        return false;
    out->ventra_product = data[22];
    out->ventra_pass = out->ventra_product != 2U && out->ventra_product != 0x1FU;
    out->ventra_soft_expiry = out->expires;
    out->ventra_current = 1U;
    nfc_supported_ventra_transaction(data, 8, &out->expires, &out->ventra_transactions[0]);
    nfc_supported_ventra_transaction(data, 12, &out->expires, &out->ventra_transactions[1]);
    for (uint8_t i = 0; i < 2U; i++) {
        nfc_supported_ventra_transaction_t *transaction = &out->ventra_transactions[i];
        if (transaction->sequence == 0U || transaction->sequence <= out->operation_count) continue;
        out->operation_count = transaction->sequence;
        out->ventra_current = i;
        if (transaction->type != 6U) continue;
        const uint8_t *record = data + (size_t)(i == 0U ? 8U : 12U) * 4U;
        uint32_t work = record[4] | ((uint16_t)record[5] << 8U) |
                        ((uint32_t)record[6] << 16U);
        if (out->ventra_pass) {
            nfc_supported_ventra_subtract_days(&out->ventra_soft_expiry, record[8]);
            uint16_t minutes = (work >> 7U) & 0x7FFU;
            out->ventra_soft_expiry.hour = minutes / 60U;
            out->ventra_soft_expiry.minute = minutes % 60U;
        } else {
            out->ventra_soft_expiry = transaction->datetime;
            nfc_supported_ventra_add_minutes(&out->ventra_soft_expiry,
                                             120 - transaction->minutes_active);
        }
    }
    out->ventra_state = out->operation_count > 1U ? 2U : 1U;
    if (!out->ventra_pass) {
        switch (data[12]) {
        case 0: out->ventra_rides = 3; break;
        case 2: out->ventra_state = 2; out->ventra_rides = 2; break;
        case 6: out->ventra_state = 2; out->ventra_rides = 1; break;
        case 0x0E:
        case 0x7E: out->ventra_state = 3; break;
        default: out->ventra_state = 0; break;
        }
    }
    if (now && (nfc_supported_ventra_compare(now, &out->expires) >= 0 ||
                nfc_supported_ventra_compare(now, &out->ventra_soft_expiry) > 0)) {
        out->ventra_state = 4U;
        out->ventra_rides = 0;
    }
    out->ventra_tvm = ((uint16_t)data[29] << 8U) | data[28];
    out->type = NFC_SUPPORTED_VENTRA;
    return true;
}

bool nfc_supported_parse(const uint8_t *data, size_t length,
                         const uint8_t *valid_bits, size_t valid_bits_bytes,
                         nfc_supported_result_t *out)
{
    if (!data || !out) return false;
    memset(out, 0, sizeof(*out));
    if (nfc_supported_parse_trt(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_sonicare(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_ventra(data, length, valid_bits, valid_bits_bytes, NULL, out))
        return true;
    return nfc_supported_parse_all_in_one(data, length, valid_bits, valid_bits_bytes, out);
}

static uint32_t nfc_supported_load32(const uint8_t *data, uint8_t block)
{
    const uint8_t *p = &data[(size_t)block * 4U];
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t nfc_supported_bswap32(uint32_t value)
{
    return (value >> 24) | ((value >> 8) & 0xFF00U) |
           ((value << 8) & 0xFF0000U) | (value << 24);
}

static bool nfc_supported_mykey_bcd_valid(uint8_t value)
{
    return (value & 0x0FU) < 0x0AU;
}

bool nfc_supported_parse_st25tb(uint8_t type, const uint8_t *data, size_t length,
                                const uint8_t *valid_bits, size_t valid_bits_bytes,
                                const uint8_t *system_otp, nfc_supported_result_t *out)
{
    static const uint8_t expected_otp[NFC_ST25TB_BLOCK_SIZE] = {0xFE, 0xFF, 0xFF, 0xFF};
    if (!data || !out) return false;
    memset(out, 0, sizeof(*out));
    if ((type != NFC_ST25TB_TYPE_04K && type != NFC_ST25TB_TYPE_X4K) ||
        length < 61U * 4U || !system_otp ||
        memcmp(system_otp, expected_otp, sizeof(expected_otp)) != 0 ||
        !nfc_supported_pages_valid(0, 8, valid_bits, valid_bits_bytes))
        return false;

    for (uint8_t block = 0; block < 5U; block++) {
        if (nfc_supported_load32(data, block) != UINT32_MAX) return false;
    }

    uint32_t date = nfc_supported_load32(data, 8);
    uint8_t year = (date >> 16) & 0xFFU;
    uint8_t month = (date >> 8) & 0xFFU;
    uint8_t day = date & 0xFFU;
    if (year == 0 || month == 0 || day == 0 || month > 0x12U || day > 0x31U ||
        !nfc_supported_mykey_bcd_valid(year) ||
        !nfc_supported_mykey_bcd_valid(year >> 4) ||
        !nfc_supported_mykey_bcd_valid(month) || !nfc_supported_mykey_bcd_valid(day))
        return false;

    out->type = NFC_SUPPORTED_MYKEY;
    out->serial = nfc_supported_bswap32(nfc_supported_load32(data, 7));
    out->production_year = 2000U + (year >> 4) * 10U + (year & 0x0FU);
    out->production_month = (month >> 4) * 10U + (month & 0x0FU);
    out->production_day = (day >> 4) * 10U + (day & 0x0FU);
    out->lock_id = (nfc_supported_load32(data, 5) >> 24) == 0x7FU;
    out->bricked = nfc_supported_load32(data, 6) == 0;
    if (out->bricked) return true;
    if (!nfc_supported_pages_valid(0x18, 0x19, valid_bits, valid_bits_bytes)) return false;

    out->blank = nfc_supported_load32(data, 0x18) == 0x480FCD8FU &&
                 nfc_supported_load32(data, 0x19) == 0x070082C0U;
    if (out->blank) return true;
    if (!nfc_supported_pages_valid(0x12, 0x12, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(0x34, 0x3C, valid_bits, valid_bits_bytes))
        return false;

    out->operation_count = nfc_supported_bswap32(
        nfc_supported_load32(data, 0x12) & 0xFFFFFF00U);
    uint32_t control = nfc_supported_load32(data, 0x3C);
    if (control == UINT32_MAX) return true;
    control ^= nfc_supported_load32(data, 7);
    uint8_t start = ((control & 0x30000000UL) >> 28) |
                    ((control & 0x00100000UL) >> 18);
    for (int8_t offset = 8; offset > 0; offset--) {
        uint32_t transaction = nfc_supported_bswap32(
            nfc_supported_load32(data, 0x34U + ((start + offset) & 7U)));
        if (transaction == UINT32_MAX) break;
        nfc_supported_mykey_transaction_t *entry = &out->history[out->history_count++];
        entry->day = transaction >> 27;
        entry->month = (transaction >> 23) & 0x0FU;
        entry->year = 2000U + ((transaction >> 16) & 0x7FU);
        entry->credit = transaction & 0xFFFFU;
    }
    return true;
}


static uint16_t nfc_supported_load16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static bool nfc_supported_parse_csc(const uint8_t *data, size_t length,
                                    const uint8_t *valid_bits, size_t valid_bits_bytes,
                                    const uint8_t *uid, size_t uid_len,
                                    nfc_supported_result_t *out)
{
    if (!data || !uid || !out) return false;
    if (length != 64U * 16U || uid_len < 4U ||
        !nfc_supported_pages_valid(2, 2, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(4, 4, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(8, 9, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(13, 13, valid_bits, valid_bits_bytes))
        return false;

    uint32_t balance_and_times = nfc_supported_load16(&data[4U * 16U]) |
        ((uint32_t)nfc_supported_load16(&data[4U * 16U + 2U]) << 16);
    uint32_t balance_and_times_copy = nfc_supported_load16(&data[8U * 16U]) |
        ((uint32_t)nfc_supported_load16(&data[8U * 16U + 2U]) << 16);
    if (balance_and_times == 0 || balance_and_times != balance_and_times_copy)
        return false;

    out->balance = nfc_supported_load16(&data[4U * 16U]);
    out->refill_balance = nfc_supported_load16(&data[2U * 16U + 9U]);
    out->refill_times = nfc_supported_load16(&data[2U * 16U + 5U]);
    out->card_lives = nfc_supported_load16(&data[9U * 16U]);
    out->card_uid = (uint32_t)uid[0] | ((uint32_t)uid[1] << 8) |
                    ((uint32_t)uid[2] << 16) | ((uint32_t)uid[3] << 24);

    bool empty_signature = true;
    for (uint8_t i = 0; i < 8U; i++) {
        if (data[13U * 16U + i] != 0) empty_signature = false;
    }
    out->new_card = empty_signature && out->refill_times == 1U;
    if (!out->new_card) {
        uint8_t checksum = 0;
        for (uint8_t i = 0; i < 16U; i++) checksum ^= data[2U * 16U + i];
        if (checksum != 0) return false;
    }

    out->type = NFC_SUPPORTED_CSC;
    return true;
}


static void nfc_supported_hworld_datetime(nfc_supported_datetime_t *out, const uint8_t *p)
{
    out->year = 2000U + p[0];
    out->month = p[1];
    out->day = p[2];
    out->hour = p[3];
    out->minute = p[4];
}

static bool nfc_supported_parse_hworld(const uint8_t *data, size_t length,
                                       const uint8_t *valid_bits, size_t valid_bits_bytes,
                                       nfc_supported_result_t *out)
{
    if (!data || !out) return false;
    if (length != 64U * 16U ||
        !nfc_supported_pages_valid(5, 5, valid_bits, valid_bits_bytes) ||
        memcmp(&data[7U * 16U], "\x54\x30\x71\x54\x30\x71", 6U) != 0 ||
        !nfc_supported_pages_valid(7, 7, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(23, 23, valid_bits, valid_bits_bytes) ||
        memcmp(&data[7U * 16U + 10U], "\x5F\x01\x01\x5F\x01\x01", 6U) != 0)
        return false;

    const uint8_t *access = &data[5U * 16U];
    out->type = NFC_SUPPORTED_HWORLD;
    out->vip = memcmp(&data[23U * 16U + 10U], "\x20\x05\x10\x24\x12\x34", 6U) == 0;
    out->room_floor = access[13];
    out->room_number = access[14];
    nfc_supported_hworld_datetime(&out->check_in, access + 2);
    nfc_supported_hworld_datetime(&out->expires, access + 7);
    return true;
}

static bool nfc_supported_parse_metromoney(const uint8_t *data, size_t length,
                                           const uint8_t *valid_bits, size_t valid_bits_bytes,
                                           const uint8_t *uid, size_t uid_len,
                                           nfc_supported_result_t *out)
{
    if (!data || !uid || !out) return false;
    if (length != 64U * 16U || uid_len < 4U ||
        !nfc_supported_pages_valid(5, 5, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(7, 7, valid_bits, valid_bits_bytes) ||
        memcmp(&data[7U * 16U], "\x9C\x61\x65\x85\xE2\x6D", 6U) != 0)
        return false;

    uint32_t stored = nfc_supported_load16(&data[5U * 16U]) |
        ((uint32_t)nfc_supported_load16(&data[5U * 16U + 2U]) << 16);
    if (stored < 100U) return false;
    out->type = NFC_SUPPORTED_METROMONEY;
    out->balance = stored - 100U;
    out->card_uid = (uint32_t)uid[0] | ((uint32_t)uid[1] << 8) |
                    ((uint32_t)uid[2] << 16) | ((uint32_t)uid[3] << 24);
    return true;
}

static bool nfc_supported_parse_washcity(const uint8_t *data, size_t length,
                                         const uint8_t *valid_bits, size_t valid_bits_bytes,
                                         nfc_supported_result_t *out)
{
    if (!data || !out) return false;
    if (length != 64U * 16U ||
        !nfc_supported_pages_valid(4, 4, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(7, 7, valid_bits, valid_bits_bytes) ||
        memcmp(&data[7U * 16U], "\xC7\x8A\x3D\x0E\x1B\xCD", 6U) != 0)
        return false;

    out->type = NFC_SUPPORTED_WASHCITY;
    out->balance = ((uint32_t)data[4U * 16U + 2U] << 8) | data[4U * 16U + 3U];
    return true;
}

static void nfc_supported_microel_key(const uint8_t *uid, uint8_t key[6])
{
    static const uint8_t xor_key[6] = {0x01, 0x92, 0xA7, 0x75, 0x2B, 0xF9};
    uint16_t sum = 0;
    for (uint8_t i = 0; i < 4U; i++) sum += uid[i];
    if (sum & 1U) sum += 2U;
    for (uint8_t i = 0; i < 6U; i++) key[i] = (uint8_t)sum ^ xor_key[i];
    uint8_t high = key[0] >> 4;
    uint8_t mask = (high == 2U || high == 3U || high == 0x0AU || high == 0x0BU) ? 0x40U :
                   (high == 6U || high == 7U || high == 0x0EU || high == 0x0FU) ? 0xC0U : 0;
    if (mask) {
        for (uint8_t i = 0; i < 6U; i++) key[i] ^= mask;
    }
}

static bool nfc_supported_parse_microel(const uint8_t *data, size_t length,
                                        const uint8_t *valid_bits, size_t valid_bits_bytes,
                                        const uint8_t *uid, size_t uid_len,
                                        nfc_supported_result_t *out)
{
    if (!data || !uid || !out) return false;
    if (length != 64U * 16U || uid_len != 4U ||
        !nfc_supported_pages_valid(4, 5, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(7, 7, valid_bits, valid_bits_bytes))
        return false;
    uint8_t key[6];
    nfc_supported_microel_key(uid, key);
    if (memcmp(key, &data[7U * 16U], sizeof(key)) != 0) return false;

    out->type = NFC_SUPPORTED_MICROEL;
    out->balance = nfc_supported_load16(&data[4U * 16U + 5U]);
    out->previous_balance = nfc_supported_load16(&data[5U * 16U + 5U]);
    return true;
}

static bool nfc_supported_parse_mizip(const uint8_t *data, size_t length,
                                      const uint8_t *valid_bits, size_t valid_bits_bytes,
                                      const uint8_t *uid, size_t uid_len,
                                      nfc_supported_result_t *out)
{
    if (!data || !uid || !out) return false;
    if ((length != 64U * 16U && length != 20U * 16U) || uid_len != 4U ||
        !nfc_supported_pages_valid(3, 3, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(8, 10, valid_bits, valid_bits_bytes) ||
        memcmp(&data[3U * 16U + 10U], "\xB4\xC1\x32\x43\x9E\xEF", 6U) != 0)
        return false;

    uint8_t current = data[10U * 16U] == 0x55U ? 9U : 8U;
    uint8_t previous = current == 8U ? 9U : 8U;
    out->type = NFC_SUPPORTED_MIZIP;
    out->balance = nfc_supported_load16(&data[(size_t)current * 16U + 1U]);
    out->previous_balance = nfc_supported_load16(&data[(size_t)previous * 16U + 1U]);
    return true;
}

static bool nfc_supported_parse_hi(const uint8_t *data, size_t length,
                                   const uint8_t *valid_bits, size_t valid_bits_bytes,
                                   const uint8_t *uid, size_t uid_len,
                                   nfc_supported_result_t *out)
{
    if (!data || !uid || !out) return false;
    if (length != 64U * 16U || uid_len != 7U ||
        !nfc_supported_pages_valid(3, 3, valid_bits, valid_bits_bytes) ||
        memcmp(&data[3U * 16U + 10U], "\x30\x87\x1C\xF6\x0C\xF1", 6U) != 0)
        return false;
    out->type = NFC_SUPPORTED_HI;
    return true;
}

static bool nfc_supported_parse_hid(const uint8_t *data, size_t length,
                                    const uint8_t *valid_bits, size_t valid_bits_bytes,
                                    nfc_supported_result_t *out)
{
    if (!data || !out || length != 64U * 16U ||
        !nfc_supported_pages_valid(5, 5, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(7, 7, valid_bits, valid_bits_bytes) ||
        memcmp(&data[7U * 16U], "\x48\x49\x44\x20\x49\x53", 6U) != 0)
        return false;

    const uint8_t *credential = &data[5U * 16U + 8U];
    uint8_t bit_length = 0;
    for (uint8_t i = 0; i < 8U; i++) {
        for (int8_t bit = 7; bit >= 0; bit--) {
            if ((credential[i] & (1U << bit)) != 0) {
                bit_length = (7U - i) * 8U + (uint8_t)bit;
                break;
            }
        }
        if (credential[i] != 0) break;
    }
    if (bit_length == 0) return false;

    uint64_t packed = 0;
    for (uint8_t i = 0; i < 8U; i++) packed = (packed << 8) | credential[i];
    out->card_number = packed ^ (1ULL << bit_length);
    if (out->card_number == 0) return false;
    out->credential_bits = bit_length;
    out->type = NFC_SUPPORTED_HID;
    return true;
}

static bool nfc_supported_parse_aime(const uint8_t *data, size_t length,
                                     const uint8_t *valid_bits, size_t valid_bits_bytes,
                                     nfc_supported_result_t *out)
{
    if (!data || !out) return false;
    if (length != 64U * 16U ||
        !nfc_supported_pages_valid(1, 3, valid_bits, valid_bits_bytes) ||
        memcmp(&data[3U * 16U], "\x57\x43\x43\x46\x76\x32", 6U) != 0 ||
        memcmp(&data[16], "SBSD", 4) != 0)
        return false;

    memcpy(out->access_code, &data[2U * 16U + 6U], sizeof(out->access_code));
    memcpy(out->checksum, &data[16U + 13U], sizeof(out->checksum));
    for (uint8_t i = 0; i < sizeof(out->access_code); i++) {
        if ((out->access_code[i] >> 4) > 9U || (out->access_code[i] & 0x0FU) > 9U)
            return false;
    }
    out->type = NFC_SUPPORTED_AIME;
    return true;
}

static bool nfc_supported_parse_two_cities(const uint8_t *data, size_t length,
                                           const uint8_t *valid_bits, size_t valid_bits_bytes,
                                           nfc_supported_result_t *out)
{
    if (!data || !out) return false;
    if (length != 256U * 16U ||
        !nfc_supported_pages_valid(0, 0, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(16, 16, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(19, 19, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(32, 33, valid_bits, valid_bits_bytes) ||
        memcmp(&data[19U * 16U], "\xE5\x6A\xC1\x27\xDD\x45", 6U) != 0)
        return false;

    out->type = NFC_SUPPORTED_TWO_CITIES;
    for (uint8_t i = 0; i < 7U; i++) out->card_number = (out->card_number << 8) | data[6U - i];
    out->balance = (nfc_supported_load16(&data[16U * 16U]) |
        ((uint32_t)nfc_supported_load16(&data[16U * 16U + 2U]) << 16)) / 100U;
    out->troika_number = ((uint32_t)data[32U * 16U + 2U] << 24) |
        ((uint32_t)data[32U * 16U + 3U] << 16) |
        ((uint32_t)data[32U * 16U + 4U] << 8) | data[32U * 16U + 5U];
    out->troika_number >>= 4;
    out->troika_balance = (((uint32_t)data[33U * 16U + 5U] << 8) |
                           data[33U * 16U + 6U]) / 25U;
    return true;
}

static bool nfc_supported_parse_banapass(const uint8_t *data, size_t length,
                                         const uint8_t *valid_bits, size_t valid_bits_bytes,
                                         nfc_supported_result_t *out)
{
    if (!data || !out) return false;
    if (length != 64U * 16U ||
        !nfc_supported_pages_valid(1, 3, valid_bits, valid_bits_bytes) ||
        memcmp(&data[3U * 16U], "\x60\x90\xD0\x06\x32\xF5", 6U) != 0 ||
        memcmp(&data[16U + 2U], "NBGIC", 5) != 0)
        return false;

    out->type = NFC_SUPPORTED_BANAPASS;
    memcpy(out->magic, &data[16U + 2U], sizeof(out->magic));
    memcpy(out->checksum, &data[16U + 8U], sizeof(out->checksum));
    const uint8_t *block = &data[2U * 16U];
    out->blank = true;
    for (uint8_t i = 0; i < 16U; i++) {
        if (block[i] != 0) out->blank = false;
    }
    if (out->blank) return true;

    const uint8_t *key_b = &data[3U * 16U + 10U];
    if (memcmp(key_b, "\x01\x97\x61\xAA\x80\x82", 6U) == 0) {
        out->value_mode = 1;
        out->balance = nfc_supported_load16(block) |
            ((uint32_t)nfc_supported_load16(block + 2) << 16);
        out->value_valid = memcmp(block, block + 8, 4) == 0 &&
            block[12] == block[14] && block[13] == block[15] &&
            block[12] == (uint8_t)~block[13];
        for (uint8_t i = 0; i < 4U; i++) {
            if (block[i + 4] != (uint8_t)~block[i]) out->value_valid = false;
        }
    } else if (memcmp(key_b, "\x57\x43\x43\x46\x76\x32", 6U) == 0) {
        out->value_mode = 2;
        memcpy(out->access_code, block + 6, sizeof(out->access_code));
        out->access_bcd_valid = true;
        for (uint8_t i = 0; i < sizeof(out->access_code); i++) {
            if ((out->access_code[i] >> 4) > 9U || (out->access_code[i] & 0x0FU) > 9U)
                out->access_bcd_valid = false;
        }
        out->access_preamble_valid = (out->access_code[0] >> 4) == 3U;
    }
    return true;
}

static uint16_t nfc_supported_load16be(const uint8_t *p)
{
    return ((uint16_t)p[0] << 8) | p[1];
}

static uint32_t nfc_supported_load32be(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static uint32_t nfc_supported_load32le(const uint8_t *p)
{
    return nfc_supported_load16(p) | ((uint32_t)nfc_supported_load16(p + 2U) << 16U);
}

static bool nfc_supported_bcd(const uint8_t *data, uint8_t bytes, uint64_t *out)
{
    uint64_t value = 0;
    for (uint8_t i = 0; i < bytes; i++) {
        if ((data[i] >> 4U) > 9U || (data[i] & 0x0FU) > 9U) return false;
        value = value * 100U + (data[i] >> 4U) * 10U + (data[i] & 0x0FU);
    }
    *out = value;
    return true;
}

static void nfc_supported_umarsh_date(uint16_t packed, nfc_supported_datetime_t *out)
{
    out->year = 2000U + (packed >> 9);
    out->month = (packed >> 5) & 0x0FU;
    out->day = packed & 0x1FU;
}

static bool nfc_supported_parse_umarsh(const uint8_t *data, size_t length,
                                       const uint8_t *valid_bits, size_t valid_bits_bytes,
                                       nfc_supported_result_t *out)
{
    if (!data || !out) return false;
    if (length != 64U * 16U ||
        !nfc_supported_pages_valid(32, 34, valid_bits, valid_bits_bytes))
        return false;

    const uint8_t *header = &data[32U * 16U];
    if (nfc_supported_load32be(header) + nfc_supported_load32be(header + 4) != UINT32_MAX)
        return false;
    const uint8_t *ticket = &data[33U * 16U];
    out->card_uid = nfc_supported_load32be(ticket + 8) & 0x3FFFFFFFUL;
    if (out->card_uid == 0) return false;
    out->region_number = (((ticket[8] >> 5) & 7U) << 4) | (ticket[12] & 0x0FU);
    out->refill_counter = ticket[7];
    uint16_t expiry = nfc_supported_load16be(ticket + 1);
    if (expiry) nfc_supported_umarsh_date(expiry, &out->expires);

    const uint8_t *activity = &data[34U * 16U];
    uint16_t valid_to = nfc_supported_load16be(activity);
    if (valid_to) nfc_supported_umarsh_date(valid_to, &out->valid_to);
    out->terminal_number = nfc_supported_load32be(activity + 2) & 0x00FFFFFFUL;
    uint16_t refill = nfc_supported_load16be(activity + 6);
    if (refill) nfc_supported_umarsh_date(refill, &out->last_refill);
    out->balance = (nfc_supported_load16be(activity + 8) & 0x7FFFU) * 100U +
                   (activity[10] & 0x7FU);
    out->type = NFC_SUPPORTED_UMARSH;
    return true;
}

const char *nfc_supported_smartrider_concession(uint8_t token)
{
    static const char *const names[] = {
        "Pre-issue", "Standard Fare", "Student", NULL, "Tertiary", NULL,
        "Seniors", "Health Care", NULL, NULL, NULL, NULL, NULL, NULL,
        "PTA Staff", "Pensioner", "Free Travel",
    };
    if (token >= sizeof(names) / sizeof(names[0]) || names[token] == NULL)
        return "Unknown";
    return names[token];
}

static void nfc_supported_smartrider_date(uint32_t timestamp,
                                          nfc_supported_smartrider_trip_t *trip)
{
    uint32_t days = timestamp / 86400UL;
    trip->year = 2000U;
    while (days >= (clock_is_leap_year(trip->year) ? 366U : 365U)) {
        days -= clock_is_leap_year(trip->year) ? 366U : 365U;
        trip->year++;
    }
    trip->month = 1U;
    while (days >= clock_days_in_month(trip->year, trip->month)) {
        days -= clock_days_in_month(trip->year, trip->month);
        trip->month++;
    }
    trip->day = (uint8_t)days + 1U;
}

static int nfc_supported_smartrider_compare(const void *left, const void *right)
{
    uint32_t a = ((const nfc_supported_smartrider_trip_t *)left)->timestamp;
    uint32_t b = ((const nfc_supported_smartrider_trip_t *)right)->timestamp;
    return a < b ? 1 : (a > b ? -1 : 0);
}

static bool nfc_supported_parse_smartrider(const uint8_t *data, size_t length,
                                           const uint8_t *valid_bits,
                                           size_t valid_bits_bytes,
                                           nfc_supported_result_t *out)
{
    static const uint8_t required[] = {0, 1, 3, 4, 5, 14, 50, 52};
    if (!data || length != 64U * 16U)
        return false;
    for (uint8_t i = 0U; i < sizeof(required); i++) {
        if (!nfc_supported_pages_valid(required[i], required[i], valid_bits, valid_bits_bytes))
            return false;
    }
    if (memcmp(&data[3U * 16U], "\x20\x31\xD1\xE5\x7A\x3B", 6U) != 0)
        return false;

    out->type = NFC_SUPPORTED_SMARTRIDER;
    out->balance = nfc_supported_load16(&data[14U * 16U + 7U]);
    out->purchase_cost = nfc_supported_load16(&data[14U]);
    out->auto_load_threshold = nfc_supported_load16(&data[4U * 16U + 20U]);
    out->auto_load_value = nfc_supported_load16(&data[4U * 16U + 22U]);
    out->concession = data[5U * 16U + 8U];
    snprintf(out->card_text, sizeof(out->card_text), "%02X%02X%02X%02X%02X",
             data[16U + 6U], data[16U + 7U], data[16U + 8U],
             data[16U + 9U], data[16U + 10U]);

    for (uint8_t block = 40U; block <= 52U; block++) {
        if (block == 43U || block == 47U || block == 51U ||
            !nfc_supported_pages_valid(block, block, valid_bits, valid_bits_bytes))
            continue;
        nfc_supported_smartrider_trip_t *trip = &out->smartrider_trips[out->smartrider_trip_count++];
        const uint8_t *record = &data[(size_t)block * 16U];
        trip->timestamp = nfc_supported_load16(record + 3U) |
                          ((uint32_t)nfc_supported_load16(record + 5U) << 16U);
        trip->cost = nfc_supported_load16(record + 13U);
        trip->tap_on = (record[7] & 0x10U) != 0U;
        memcpy(trip->route, record + 8U, 4U);
        trip->route[4] = '\0';
        nfc_supported_smartrider_date(trip->timestamp, trip);
    }
    qsort(out->smartrider_trips, out->smartrider_trip_count,
          sizeof(out->smartrider_trips[0]), nfc_supported_smartrider_compare);
    return true;
}

static void nfc_supported_bip_datetime(const uint8_t *block,
                                       nfc_supported_datetime_t *out)
{
    out->day = (nfc_supported_load16(block) >> 6U) & 0x1FU;
    out->month = (nfc_supported_load16(block) >> 11U) & 0x0FU;
    out->year = 2000U + ((nfc_supported_load16(block + 1U) >> 7U) & 0x1FU);
    out->hour = (nfc_supported_load16(block + 2U) >> 4U) & 0x1FU;
    out->minute = (nfc_supported_load16(block + 2U) >> 9U) & 0x3FU;
    out->second = (nfc_supported_load16(block + 3U) >> 7U) & 0x3FU;
}

static bool nfc_supported_bip_empty(const uint8_t *block)
{
    for (uint8_t i = 0U; i < 15U; i++) {
        if (block[i] != 0U) return false;
    }
    return true;
}

static int nfc_supported_bip_compare(const void *left, const void *right)
{
    const nfc_supported_datetime_t *a = &((const nfc_supported_bip_transaction_t *)left)->datetime;
    const nfc_supported_datetime_t *b = &((const nfc_supported_bip_transaction_t *)right)->datetime;
    if (a->year != b->year) return a->year < b->year ? 1 : -1;
    return memcmp(&b->month, &a->month,
                  offsetof(nfc_supported_datetime_t, second) + sizeof(a->second) -
                      offsetof(nfc_supported_datetime_t, month));
}

static bool nfc_supported_parse_bip(const uint8_t *data, size_t length,
                                    const uint8_t *valid_bits, size_t valid_bits_bytes,
                                    nfc_supported_result_t *out)
{
    if (!data || length != 64U * 16U ||
        !nfc_supported_pages_valid(1, 1, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(3, 3, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(21, 21, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(33, 33, valid_bits, valid_bits_bytes))
        return false;
    if (memcmp(&data[3U * 16U], "\x3A\x42\xF3\x3A\xF4\x29", 6U) != 0 ||
        memcmp(&data[3U * 16U + 10U], "\x1F\xC2\x35\xAC\x13\x09", 6U) != 0)
        return false;

    out->type = NFC_SUPPORTED_BIP;
    out->card_number = (uint32_t)data[16U + 4U] | ((uint32_t)data[16U + 5U] << 8U) |
                       ((uint32_t)data[16U + 6U] << 16U) | ((uint32_t)data[16U + 7U] << 24U);
    out->balance = nfc_supported_load16(&data[33U * 16U]);
    out->bip_flags = nfc_supported_load16(&data[33U * 16U + 2U]);
    nfc_supported_bip_datetime(&data[21U * 16U], &out->bip_trip_window);
    for (uint8_t i = 0U; i < 3U; i++) {
        const uint8_t *top_up = &data[(40U + i) * 16U];
        if (nfc_supported_pages_valid(40U + i, 40U + i, valid_bits, valid_bits_bytes) &&
            !nfc_supported_bip_empty(top_up)) {
            nfc_supported_bip_transaction_t *entry = &out->bip_top_ups[out->bip_top_up_count++];
            nfc_supported_bip_datetime(top_up, &entry->datetime);
            entry->amount = nfc_supported_load16(top_up + 9U) >> 2U;
        }
        const uint8_t *charge = &data[(44U + i) * 16U];
        if (nfc_supported_pages_valid(44U + i, 44U + i, valid_bits, valid_bits_bytes) &&
            !nfc_supported_bip_empty(charge)) {
            nfc_supported_bip_transaction_t *entry = &out->bip_charges[out->bip_charge_count++];
            nfc_supported_bip_datetime(charge, &entry->datetime);
            entry->amount = nfc_supported_load16(charge + 10U) >> 2U;
        }
    }
    qsort(out->bip_top_ups, out->bip_top_up_count, sizeof(out->bip_top_ups[0]),
          nfc_supported_bip_compare);
    qsort(out->bip_charges, out->bip_charge_count, sizeof(out->bip_charges[0]),
          nfc_supported_bip_compare);
    return true;
}

const char *nfc_supported_kazan_tariff(uint8_t tariff)
{
    switch (tariff) {
    case 0x51: return "Social adult";
    case 0x67: return "Ground 1 month";
    case 0x0F: return "Metro trips";
    case 0x6D: return "Tram 60m/10 trips";
    case 0x53: return "Purse";
    case 0x01: return "Token";
    default: return "Unknown";
    }
}

static bool nfc_supported_parse_kazan(const uint8_t *data, size_t length,
                                      const uint8_t *valid_bits,
                                      size_t valid_bits_bytes,
                                      const uint8_t *uid, size_t uid_len,
                                      nfc_supported_result_t *out)
{
    if (length != 64U * 16U || uid_len < 4U ||
        !nfc_supported_pages_valid(32, 36, valid_bits, valid_bits_bytes))
        return false;
    const uint8_t *keys = &data[35U * 16U];
    bool v1 = memcmp(keys, "\xE9\x54\x02\x4E\xE7\x54", 6U) == 0 &&
              memcmp(keys + 10U, "\x0C\xD4\x64\xCD\xC1\x00", 6U) == 0;
    bool v2 = memcmp(keys, "\x20\x58\xEA\xEE\x84\x46", 6U) == 0 &&
              memcmp(keys + 10U, "\xCB\x9B\x23\x81\x5F\x87", 6U) == 0;
    if (!v1 && !v2) return false;

    const uint8_t *ticket = &data[32U * 16U + 6U];
    out->tariff = ticket[0];
    out->check_in.year = 2000U + ticket[1];
    out->check_in.month = ticket[2];
    out->check_in.day = ticket[3];
    out->expires.year = 2000U + ticket[4];
    out->expires.month = ticket[5];
    out->expires.day = ticket[6];

    const uint8_t *last = &data[34U * 16U + 1U];
    out->last_refill.year = 2000U + last[0];
    out->last_refill.month = last[1];
    out->last_refill.day = last[2];
    out->last_refill.hour = last[3];
    out->last_refill.minute = last[4];
    out->value_valid = (last[0] | last[1] | last[2]) != 0U &&
                       last[2] < 32U && last[1] < 12U && last[3] < 24U && last[4] < 60U;
    const uint8_t *counter = &data[36U * 16U];
    out->operation_count = nfc_supported_load16(counter) |
        ((uint32_t)nfc_supported_load16(counter + 2U) << 16U);
    out->card_number = (uint32_t)uid[0] | ((uint32_t)uid[1] << 8U) |
                       ((uint32_t)uid[2] << 16U) | ((uint32_t)uid[3] << 24U);
    out->type = NFC_SUPPORTED_KAZAN;
    return true;
}

static bool nfc_supported_parse_gallagher(const uint8_t *data, size_t length,
                                          const uint8_t *valid_bits,
                                          size_t valid_bits_bytes,
                                          nfc_supported_result_t *out)
{
    if ((length != 64U * 16U && length != 256U * 16U) ||
        !nfc_supported_pages_valid(60, 61, valid_bits, valid_bits_bytes))
        return false;
    const uint8_t *credential = &data[60U * 16U];
    for (uint8_t i = 0; i < 8U; i++)
        if (credential[i] != (uint8_t)~credential[i + 8U]) return false;
    if (memcmp(credential + 16U, "www.cardax.com  ", 16U) != 0) return false;

    uint8_t decoded[8];
    for (uint8_t i = 0; i < 8U; i++) decoded[i] = gallagher_descramble_table[credential[i]];
    out->region_number = (decoded[3] >> 1U) & 0x0FU;
    out->facility = ((uint16_t)(decoded[5] & 0x0FU) << 12U) |
                    ((uint16_t)decoded[1] << 4U) | (decoded[7] >> 4U);
    out->card_number = ((uint32_t)decoded[0] << 16U) |
                       ((uint32_t)(decoded[4] & 0x1FU) << 11U) |
                       ((uint32_t)decoded[2] << 3U) | (decoded[3] >> 5U);
    out->check_digit = decoded[7] & 0x0FU;
    out->type = NFC_SUPPORTED_GALLAGHER;
    return true;
}

static uint64_t nfc_supported_skylanders_crc(uint64_t result, uint8_t value)
{
    result ^= (uint64_t)value << 40U;
    for (uint8_t i = 0; i < 8U; i++)
        result = (result & 0x800000000000ULL) ?
                     (result << 1U) ^ 0x42F0E1EBA9EA3693ULL : result << 1U;
    return result;
}

void nfc_supported_skylanders_key(const uint8_t uid[4], uint8_t sector, uint8_t key[6])
{
    if (sector == 0U) {
        memcpy(key, "\x4B\x0B\x20\x10\x7C\xCB", 6U);
        return;
    }
    uint64_t hash = 0x9AE903260CC4ULL;
    for (uint8_t i = 0; i < 4U; i++) hash = nfc_supported_skylanders_crc(hash, uid[i]);
    hash = nfc_supported_skylanders_crc(hash, sector);
    for (uint8_t i = 0; i < 6U; i++) key[i] = hash >> (i * 8U);
}

void nfc_supported_disney_key(const uint8_t uid[7], uint8_t key[6])
{
    static const uint8_t prefix[16] = {
        0x0A, 0x14, 0xFD, 0x05, 0x07, 0xFF, 0x4B, 0xCD,
        0x02, 0x6B, 0xA8, 0x3F, 0x0A, 0x3B, 0x89, 0xA9,
    };
    static const uint8_t suffix[15] = {
        0x28, 0x63, 0x29, 0x20, 0x44, 0x69, 0x73,
        0x6E, 0x65, 0x79, 0x20, 0x32, 0x30, 0x31, 0x33,
    };
    uint8_t block[64] = {0};
    memcpy(block, prefix, 16U);
    memcpy(block + 16U, uid, 7U);
    memcpy(block + 23U, suffix, 15U);
    block[38] = 0x80U;
    block[62] = (38U * 8U) >> 8U;
    block[63] = (38U * 8U) & 0xFFU;

    uint8_t digest[20];
    sha1_oneblock(block, digest);
    key[0] = digest[3];
    key[1] = digest[2];
    key[2] = digest[1];
    key[3] = digest[0];
    key[4] = digest[7];
    key[5] = digest[6];
}

static bool nfc_supported_parse_disney(const uint8_t *data, size_t length,
                                       const uint8_t *valid_bits,
                                       size_t valid_bits_bytes,
                                       const uint8_t *uid, size_t uid_len,
                                       nfc_supported_result_t *out)
{
    if (length != 64U * 16U || uid_len != 7U ||
        !nfc_supported_pages_valid(0, 0, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(3, 3, valid_bits, valid_bits_bytes))
        return false;
    uint8_t key[6];
    nfc_supported_disney_key(uid, key);
    if (memcmp(key, &data[3U * 16U], 6U) != 0) return false;
    out->type = NFC_SUPPORTED_DISNEY_INFINITY;
    return true;
}

static bool nfc_supported_parse_skylanders(const uint8_t *data, size_t length,
                                           const uint8_t *valid_bits,
                                           size_t valid_bits_bytes,
                                           const uint8_t *uid, size_t uid_len,
                                           nfc_supported_result_t *out)
{
    if (length != 64U * 16U || uid_len != 4U ||
        !nfc_supported_pages_valid(0, 1, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(3, 3, valid_bits, valid_bits_bytes))
        return false;
    uint8_t key[6];
    nfc_supported_skylanders_key(uid, 0, key);
    if (memcmp(key, &data[3U * 16U], 6U) != 0) return false;
    uint16_t id = nfc_supported_load16(&data[16U]);
    if (id == 0U) return false;
    out->card_number = id;
    out->type = NFC_SUPPORTED_SKYLANDERS;
    return true;
}

const char *nfc_supported_zolotaya_online_tariff(uint16_t tariff)
{
    switch (tariff) {
    case 0x0100: return "Standard online";
    case 0x0101:
    case 0x0121: return "Standard airtag";
    case 0x0401: return "Student 50%";
    case 0x0402: return "Student travel";
    case 0x0002: return "School 50%";
    case 0x0505: return "Social family";
    case 0x0528: return "Social disabled";
    default: return "Unknown";
    }
}

static bool nfc_supported_parse_zolotaya_online(const uint8_t *data, size_t length,
                                                const uint8_t *valid_bits,
                                                size_t valid_bits_bytes,
                                                nfc_supported_result_t *out)
{
    if (length != 64U * 16U ||
        !nfc_supported_pages_valid(16, 16, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(60, 60, valid_bits, valid_bits_bytes))
        return false;
    const uint8_t *info = &data[60U * 16U];
    uint64_t prefix, postfix;
    if (!nfc_supported_bcd(info + 3U, 2, &prefix) || prefix != 9643U ||
        !nfc_supported_bcd(info + 5U, 8, &postfix))
        return false;
    snprintf(out->zk_card_text, sizeof(out->zk_card_text), "%llu%015llu",
             (unsigned long long)prefix, (unsigned long long)(postfix / 10U));
    out->zk_tariff = nfc_supported_load16be(info + 1U);
    out->region_number = data[16U * 16U];
    out->type = NFC_SUPPORTED_ZOLOTAYA_ONLINE;
    return true;
}

void nfc_supported_saflok_key(const uint8_t uid[4], uint8_t key[6])
{
    static const uint8_t magic[192] = {
        0x00,0x00,0xAA,0x00,0x00,0x00,0xF0,0x57,0xB3,0x9E,0xE3,0xD8,0x00,0x00,0xAA,
        0x00,0x00,0x00,0x96,0x9D,0x95,0x4A,0xC1,0x57,0x00,0x00,0xAA,0x00,0x00,0x00,
        0x8F,0x43,0x58,0x0D,0x2C,0x9D,0x00,0x00,0xAA,0x00,0x00,0x00,0xFF,0xCC,0xE0,
        0x05,0x0C,0x43,0x00,0x00,0xAA,0x00,0x00,0x00,0x34,0x1B,0x15,0xA6,0x90,0xCC,
        0x00,0x00,0xAA,0x00,0x00,0x00,0x89,0x58,0x56,0x12,0xE7,0x1B,0x00,0x00,0xAA,
        0x00,0x00,0x00,0xBB,0x74,0xB0,0x95,0x36,0x58,0x00,0x00,0xAA,0x00,0x00,0x00,
        0xFB,0x97,0xF8,0x4B,0x5B,0x74,0x00,0x00,0xAA,0x00,0x00,0x00,0xC9,0xD1,0x88,
        0x35,0x9F,0x92,0x00,0x00,0xAA,0x00,0x00,0x00,0x8F,0x92,0xE9,0x7F,0x58,0x97,
        0x00,0x00,0xAA,0x00,0x00,0x00,0x16,0x6C,0xA2,0xB0,0x9F,0xD1,0x00,0x00,0xAA,
        0x00,0x00,0x00,0x27,0xDD,0x93,0x10,0x1C,0x6C,0x00,0x00,0xAA,0x00,0x00,0x00,
        0xDA,0x3E,0x3F,0xD6,0x49,0xDD,0x00,0x00,0xAA,0x00,0x00,0x00,0x58,0xDD,0xED,
        0x07,0x8E,0x3E,0x00,0x00,0xAA,0x00,0x00,0x00,0x5C,0xD0,0x05,0xCF,0xD9,0x07,
        0x00,0x00,0xAA,0x00,0x00,0x00,0x11,0x8D,0xD0,0x01,0x87,0xD0,
    };
    uint8_t magic_byte = (uid[3] >> 4U) + (uid[2] >> 4U) + (uid[0] & 0x0FU);
    int index = (magic_byte & 0x0FU) * 12 + 11;
    key[0] = magic_byte;
    memcpy(key + 1U, uid, 4U);
    key[5] = magic_byte;
    uint16_t carry = 0;
    for (int i = 5; i >= 0; i--, index--) {
        uint16_t sum = key[i] + magic[index] + carry;
        key[i] = sum;
        carry = sum >> 8U;
    }
}

static void nfc_supported_saflok_decrypt(const uint8_t input[17], uint8_t output[17])
{
    static const uint8_t decode[256] = {
        0xEA,0x0D,0xD9,0x74,0x4E,0x28,0xFD,0xBA,0x7B,0x98,0x87,0x78,0xDD,0x8D,0xB5,
        0x1A,0x0E,0x30,0xF3,0x2F,0x6A,0x3B,0xAC,0x09,0xB9,0x20,0x6E,0x5B,0x2B,0xB6,
        0x21,0xAA,0x17,0x44,0x5A,0x54,0x57,0xBE,0x0A,0x52,0x67,0xC9,0x50,0x35,0xF5,
        0x41,0xA0,0x94,0x60,0xFE,0x24,0xA2,0x36,0xEF,0x1E,0x6B,0xF7,0x9C,0x69,0xDA,
        0x9B,0x6F,0xAD,0xD8,0xFB,0x97,0x62,0x5F,0x1F,0x38,0xC2,0xD7,0x71,0x31,0xF0,
        0x13,0xEE,0x0F,0xA3,0xA7,0x1C,0xD5,0x11,0x4C,0x45,0x2C,0x04,0xDB,0xA6,0x2E,
        0xF8,0x64,0x9A,0xB8,0x53,0x66,0xDC,0x7A,0x5D,0x03,0x07,0x80,0x37,0xFF,0xFC,
        0x06,0xBC,0x26,0xC0,0x95,0x4A,0xF1,0x51,0x2D,0x22,0x18,0x01,0x79,0x5E,0x76,
        0x1D,0x7F,0x14,0xE3,0x9E,0x8A,0xBB,0x34,0xBF,0xF4,0xAB,0x48,0x63,0x55,0x3E,
        0x56,0x8C,0xD1,0x12,0xED,0xC3,0x49,0x8E,0x92,0x9D,0xCA,0xB1,0xE5,0xCE,0x4D,
        0x3F,0xFA,0x73,0x05,0xE0,0x4B,0x93,0xB2,0xCB,0x08,0xE1,0x96,0x19,0x3D,0x83,
        0x39,0x75,0xEC,0xD6,0x3C,0xD0,0x70,0x81,0x16,0x29,0x15,0x6C,0xC7,0xE7,0xE2,
        0xF6,0xB7,0xE8,0x25,0x6D,0x3A,0xE6,0xC8,0x99,0x46,0xB0,0x85,0x02,0x61,0x1B,
        0x8B,0xB3,0x9F,0x0B,0x2A,0xA8,0x77,0x10,0xC1,0x88,0xCC,0xA4,0xDE,0x43,0x58,
        0x23,0xB4,0xA1,0xA5,0x5C,0xAE,0xA9,0x7E,0x42,0x40,0x90,0xD2,0xE9,0x84,0xCF,
        0xE4,0xEB,0x47,0x4F,0x82,0xD4,0xC5,0x8F,0xCD,0xD3,0x86,0x00,0x59,0xDF,0xF2,
        0x0C,0x7C,0xC6,0xBD,0xF9,0x7D,0xC4,0x91,0x27,0x89,0x32,0x72,0x33,0x65,0x68,
        0xAF,
    };
    for (uint8_t i = 0; i < 17U; i++)
        output[i] = (uint8_t)(decode[input[i]] - (i + 1U));
    int carry = output[10] & 1;
    for (int position = 17; position > 0; position--) {
        int current = output[position - 1];
        for (int step = 8; step > 0; step--) {
            int target = position + step;
            if (target > 17) target -= 17;
            int other = output[target - 1];
            int high = (other & 0x80) >> 7;
            output[target - 1] = ((other << 1U) & 0xFF) | carry;
            carry = (current & 0x80) >> 7;
            current = ((current << 1U) & 0xFF) | high;
        }
        output[position - 1] = current;
    }
}

const char *nfc_supported_saflok_level(uint8_t level)
{
    static const char *const names[16] = {
        "Guest Key", "Connectors", "Suite", "Limited Use", "Failsafe", "Inhibit",
        "Pool/Meeting Master", "Housekeeping", "Floor Key", "Section Key", "Rooms Master",
        "Grand Master", "Emergency", "Electronic Lockout", "Secondary Programming",
        "Primary Programming",
    };
    return names[level & 0x0FU];
}

const char *nfc_supported_saflok_days(uint8_t days)
{
    if (days == 0x7CU) return "weekdays";
    if (days == 0x03U) return "weekends";
    if (days == 0U) return "none";
    return "custom";
}

static bool nfc_supported_saflok_fields(const uint8_t decoded[17],
                                        nfc_supported_result_t *out)
{
    out->saflok_level = decoded[0] >> 4U;
    out->saflok_key_id = decoded[1];
    out->saflok_key_record = ((uint16_t)(decoded[2] & 0x7FU) << 8U) | decoded[3];
    out->saflok_pass_level = ((uint16_t)decoded[4] << 8U) | decoded[5];
    out->saflok_sequence = ((uint16_t)(decoded[5] & 0x0FU) << 8U) | decoded[6];
    out->saflok_property = ((uint16_t)(decoded[14] & 0x0FU) << 8U) | decoded[15];
    out->saflok_days = decoded[7] & 0x7FU;
    out->saflok_flags = (decoded[2] >> 7U) | ((decoded[7] >> 6U) & 2U) |
                        ((decoded[0] >> 2U) & 4U);

    uint16_t creation_year = (decoded[14] & 0xF0U) + (decoded[11] >> 4U) + 1980U;
    uint8_t creation_month = decoded[11] & 0x0FU;
    uint8_t creation_day = decoded[12] >> 3U;
    if (creation_month == 0U || creation_month > 12U || creation_day == 0U ||
        creation_day > 31U)
        return false;
    out->check_in.year = creation_year;
    out->check_in.month = creation_month;
    out->check_in.day = creation_day;
    out->check_in.hour = ((decoded[12] & 7U) << 2U) | (decoded[13] >> 6U);
    out->check_in.minute = decoded[13] & 0x3FU;
    out->expires.year = creation_year + (decoded[8] >> 4U);
    out->expires.month = creation_month + (decoded[8] & 0x0FU);
    out->expires.day = creation_day + ((decoded[9] >> 3U) & 0x1FU);
    out->expires.hour = ((decoded[9] & 7U) << 2U) | (decoded[10] >> 6U);
    out->expires.minute = decoded[10] & 0x3FU;
    while (out->expires.month > 12U) {
        out->expires.month -= 12U;
        out->expires.year++;
    }
    while (out->expires.day > clock_days_in_month(out->expires.year, out->expires.month)) {
        out->expires.day -= clock_days_in_month(out->expires.year, out->expires.month);
        if (++out->expires.month > 12U) {
            out->expires.month = 1U;
            out->expires.year++;
        }
    }
    uint16_t sum = 0;
    for (uint8_t i = 0; i < 16U; i++) sum += decoded[i];
    out->saflok_checksum_valid = decoded[16] == (uint8_t)(255U - (sum & 0xFFU));
    out->type = NFC_SUPPORTED_SAFLOK;
    return true;
}

static bool nfc_supported_parse_saflok(const uint8_t *data, size_t length,
                                       const uint8_t *valid_bits,
                                       size_t valid_bits_bytes,
                                       nfc_supported_result_t *out)
{
    if (length != 64U * 16U ||
        !nfc_supported_pages_valid(1, 2, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(7, 7, valid_bits, valid_bits_bytes) ||
        memcmp(&data[7U * 16U], "\x2A\x2C\x13\xCC\x24\x2A", 6U) != 0)
        return false;
    uint8_t encoded[17], decoded[17];
    memcpy(encoded, &data[16U], 16U);
    encoded[16] = data[32U];
    nfc_supported_saflok_decrypt(encoded, decoded);
    return nfc_supported_saflok_fields(decoded, out);
}

bool nfc_supported_parse_ultralight_c(bool ultralight_c, const uint8_t *data, size_t length,
                                      const uint8_t *valid_bits, size_t valid_bits_bytes,
                                      nfc_supported_result_t *out)
{
    if (!ultralight_c || !data || !out ||
        length < 39U * 4U ||
        !nfc_supported_pages_valid(34, 38, valid_bits, valid_bits_bytes))
        return false;
    uint8_t encoded[17], decoded[17];
    memcpy(encoded, &data[34U * 4U], 16U);
    encoded[16] = data[38U * 4U];
    nfc_supported_saflok_decrypt(encoded, decoded);
    memset(out, 0, sizeof(*out));
    return nfc_supported_saflok_fields(decoded, out) && out->saflok_checksum_valid;
}

static uint32_t nfc_supported_load24le(const uint8_t *data)
{
    return data[0] | ((uint32_t)data[1] << 8U) | ((uint32_t)data[2] << 16U);
}

static bool nfc_supported_plantain_ticket(const uint8_t *data,
                                          const uint8_t *valid_bits, size_t valid_bits_bytes,
                                          bool second, nfc_supported_plantain_ticket_t *out)
{
    uint8_t marker_block = second ? 102U : 101U;
    uint8_t value_block = second ? 108U : 104U;
    if (!nfc_supported_pages_valid(marker_block, marker_block, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(value_block, value_block + 1U, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(110, 110, valid_bits, valid_bits_bytes))
        return false;
    const uint8_t *marker = data + (size_t)marker_block * 16U;
    const uint8_t *value = data + (size_t)value_block * 16U;
    const uint8_t *status = value + 16U;
    const uint8_t *system = data + 110U * 16U;
    out->marker = marker[0];
    out->valid_from.year = out->valid_until.year = 0;
    nfc_supported_days_to_date(nfc_supported_load16(marker + 1U), 2000, &out->valid_from);
    nfc_supported_days_to_date(nfc_supported_load16(marker + 3U), 2000, &out->valid_until);
    out->departure = nfc_supported_load16(marker + 5U);
    out->destination = nfc_supported_load16(marker + 8U);
    out->direction = marker[14];
    out->rides = value[0];
    nfc_supported_unix_date(1388534400UL + nfc_supported_load24le(status) * 60UL,
                            &out->tap_time);
    out->trip_start = nfc_supported_load16(status + 3U);
    out->trip_end = nfc_supported_load16(status + 6U);
    out->status = status[8];
    out->count = status[10];
    uint8_t system_offset = second ? 7U : 2U;
    for (uint8_t i = 0; i < 6U; i++)
        out->system_number |= (uint64_t)system[system_offset + i] << (i * 8U);
    return true;
}

static bool nfc_supported_parse_plantain(const uint8_t *data, size_t length,
                                         const uint8_t *valid_bits, size_t valid_bits_bytes,
                                         const uint8_t *uid, size_t uid_len,
                                         nfc_supported_result_t *out)
{
    if ((length != 64U * 16U && length != 256U * 16U) ||
        (uid_len != 4U && uid_len != 7U) ||
        !nfc_supported_pages_valid(16, 16, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(18, 18, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(20, 21, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(35, 35, valid_bits, valid_bits_bytes) ||
        (length == 256U * 16U &&
         !nfc_supported_pages_valid(107, 107, valid_bits, valid_bits_bytes)) ||
        memcmp(data + 35U * 16U, "\x26\x97\x3E\xA7\x43\x21", 6U) != 0)
        return false;
    for (uint8_t i = 0; i < uid_len; i++)
        out->card_number |= (uint64_t)uid[i] << (i * 8U);
    out->balance = nfc_supported_load32le(data + 16U * 16U) / 100U;
    out->plantain_metro = data[21U * 16U];
    out->plantain_ground = data[21U * 16U + 1U];
    nfc_supported_unix_date(1262304000UL +
        nfc_supported_load24le(data + 21U * 16U + 2U) * 60UL, &out->plantain_last_trip);
    out->plantain_validator = nfc_supported_load16(data + 20U * 16U + 4U);
    out->plantain_fare = nfc_supported_load16(data + 20U * 16U + 6U) / 100U;
    nfc_supported_unix_date(1262304000UL +
        nfc_supported_load24le(data + 18U * 16U + 2U) * 60UL, &out->plantain_last_payment);
    out->plantain_payment_amount = nfc_supported_load24le(data + 18U * 16U + 8U) / 100U;
    out->plantain_ppk_keys = length == 256U * 16U && data[107U * 16U + 10U] != 2U;
    for (uint8_t i = 0; length == 256U * 16U && i < 2U; i++) {
        uint8_t marker_block = i == 0U ? 101U : 102U;
        if (nfc_supported_pages_valid(marker_block, marker_block, valid_bits, valid_bits_bytes) &&
            data[(size_t)marker_block * 16U] != 0U &&
            !nfc_supported_plantain_ticket(data, valid_bits, valid_bits_bytes, i == 1U,
                                           &out->plantain_tickets[i]))
            return false;
    }
    out->type = NFC_SUPPORTED_PLANTAIN;
    return true;
}

static bool nfc_supported_parse_troika(const uint8_t *data, size_t length,
                                       const uint8_t *valid_bits, size_t valid_bits_bytes,
                                       nfc_supported_result_t *out)
{
    if (length != 64U * 16U && length != 256U * 16U) return false;
    uint8_t trailer = length == 64U * 16U ? 47U : 35U;
    const uint8_t *key = length == 64U * 16U ? (const uint8_t *)"\xCD\x4C\x61\xC2\x6E\x3D" :
                                               (const uint8_t *)"\xA7\x3F\x5D\xC1\xD3\x33";
    if (!nfc_supported_pages_valid(trailer, trailer, valid_bits, valid_bits_bytes) ||
        memcmp(data + (size_t)trailer * 16U, key, 6U) != 0)
        return false;
    static const uint8_t blocks[] = {32, 28, 16};
    bool found = false;
    for (uint8_t i = 0; i < 3U; i++) {
        if (nfc_supported_pages_valid(blocks[i], blocks[i] + 1U, valid_bits, valid_bits_bytes) &&
            nfc_mosgortrans_parse(data + (size_t)blocks[i] * 16U, &out->mosgortrans[i]))
            found = true;
    }
    if (found) out->type = NFC_SUPPORTED_TROIKA;
    return found;
}

static bool nfc_supported_ppk_variant_ticket(const uint8_t *data,
                                             const uint8_t *valid_bits, size_t valid_bits_bytes,
                                             bool second, nfc_supported_plantain_ticket_t *out)
{
    uint8_t marker_block = second ? 88U : 76U;
    uint8_t value_block = second ? 89U : 77U;
    if (!nfc_supported_pages_valid(marker_block, marker_block, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(value_block, value_block + 1U, valid_bits, valid_bits_bytes))
        return false;
    const uint8_t *marker = data + (size_t)marker_block * 16U;
    const uint8_t *status = data + (size_t)(value_block + 1U) * 16U;
    out->marker = marker[0];
    nfc_supported_days_to_date(nfc_supported_load16(marker + 1U), 2000, &out->valid_from);
    nfc_supported_days_to_date(nfc_supported_load16(marker + 3U), 2000, &out->valid_until);
    out->departure = nfc_supported_load16(marker + 5U);
    out->destination = nfc_supported_load16(marker + 8U);
    out->direction = marker[14];
    out->rides = data[(size_t)value_block * 16U];
    nfc_supported_unix_date(1388534400UL + nfc_supported_load24le(status) * 60UL,
                            &out->tap_time);
    out->trip_start = nfc_supported_load16(status + 3U);
    out->trip_end = nfc_supported_load16(status + 6U);
    out->status = status[8];
    out->count = status[10];
    return true;
}

static bool nfc_supported_parse_ppk_variants(const uint8_t *data, size_t length,
                                             const uint8_t *valid_bits, size_t valid_bits_bytes,
                                             nfc_supported_result_t *out)
{
    if (length != 256U * 16U ||
        !nfc_supported_pages_valid(79, 79, valid_bits, valid_bits_bytes))
        return false;
    const uint8_t *key = data + 79U * 16U;
    nfc_supported_type_t type;
    if (memcmp(key, "\x15\xA4\x1B\xA5\x3F\x6C", 6U) == 0) type = NFC_SUPPORTED_SZPPK;
    else if (memcmp(key, "\xE9\xE3\x26\x5B\x45\xB1", 6U) == 0) type = NFC_SUPPORTED_SKPPK;
    else if (memcmp(key, "\xC1\x14\xDE\x1A\xD9\x0F", 6U) == 0) type = NFC_SUPPORTED_SEVPPK;
    else return false;
    if (!nfc_supported_ppk_variant_ticket(data, valid_bits, valid_bits_bytes, false,
                                          &out->plantain_tickets[0]))
        return false;
    if (out->plantain_tickets[0].marker == 0U && out->plantain_tickets[0].departure == 0U)
        return false;
    if (data[88U * 16U] != 0U &&
        !nfc_supported_ppk_variant_ticket(data, valid_bits, valid_bits_bytes, true,
                                          &out->plantain_tickets[1]))
        return false;
    out->type = type;
    return true;
}

static uint64_t nfc_supported_bits64(const uint8_t *data, uint16_t offset, uint8_t count)
{
    uint64_t result = 0;
    for (uint8_t i = 0; i < count; i++) {
        uint16_t bit = offset + i;
        result |= (uint64_t)((data[bit >> 3U] >> (bit & 7U)) & 1U) << i;
    }
    return result;
}

static uint64_t nfc_supported_social_decimal(uint64_t value)
{
    uint64_t result = 0;
    uint64_t place = 1;
    for (uint8_t i = 0; i < 8U; i++) {
        result += (value & 0x0FU) * place;
        value >>= 4U;
        place *= 10U;
    }
    return result;
}

static bool nfc_supported_parse_social_moscow(const uint8_t *data, size_t length,
                                              const uint8_t *valid_bits, size_t valid_bits_bytes,
                                              nfc_supported_result_t *out)
{
    if ((length != 64U * 16U && length != 256U * 16U) ||
        !nfc_supported_pages_valid(21, 21, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(60, 60, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(63, 63, valid_bits, valid_bits_bytes) ||
        memcmp(data + 63U * 16U, "\x51\x11\x9D\xAE\x52\x16", 6U) != 0 ||
        memcmp(data + 63U * 16U + 10U, "\xD8\xA2\x74\xB2\xE0\x26", 6U) != 0)
        return false;
    const uint8_t *identity = data + 60U * 16U;
    out->social_code = nfc_supported_bits(identity, 8, 24);
    out->social_region = nfc_supported_bits(identity, 32, 8);
    uint64_t card = nfc_supported_bits64(identity, 40, 40);
    out->social_control = nfc_supported_bits(identity, 80, 4);
    out->social_number = nfc_supported_social_decimal(out->social_control) +
        nfc_supported_social_decimal(card) * 10U +
        nfc_supported_social_decimal(out->social_region) * 100000000000ULL +
        nfc_supported_social_decimal(out->social_code) * 1000000000000ULL;
    if (nfc_supported_luhn(out->social_number) != out->social_control) return false;
    out->social_omc = nfc_supported_bits64(data + 21U * 16U, 8, 64);
    out->valid_to.year = 2000U + identity[11];
    out->valid_to.month = identity[12];
    out->valid_to.day = identity[13];
    out->valid_to.hour = identity[14];
    if (nfc_supported_pages_valid(4, 5, valid_bits, valid_bits_bytes))
        nfc_mosgortrans_parse(data + 4U * 16U, &out->mosgortrans[0]);
    if (nfc_supported_pages_valid(16, 17, valid_bits, valid_bits_bytes))
        nfc_mosgortrans_parse(data + 16U * 16U, &out->mosgortrans[1]);
    out->type = NFC_SUPPORTED_SOCIAL_MOSCOW;
    return true;
}

bool nfc_supported_parse_classic(const uint8_t *data, size_t length,
                                 const uint8_t *valid_bits, size_t valid_bits_bytes,
                                 const uint8_t *uid, size_t uid_len,
                                 nfc_supported_result_t *out)
{
    if (!data || !uid || !out) return false;
    memset(out, 0, sizeof(*out));
    if (nfc_supported_parse_smartrider(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_bip(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_charlie(data, length, valid_bits, valid_bits_bytes,
                                    uid, uid_len, out) ||
        nfc_supported_parse_kazan(data, length, valid_bits, valid_bits_bytes,
                                  uid, uid_len, out) ||
        nfc_supported_parse_gallagher(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_zolotaya_online(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_zolotaya(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_skylanders(data, length, valid_bits, valid_bits_bytes,
                                       uid, uid_len, out) ||
        nfc_supported_parse_disney(data, length, valid_bits, valid_bits_bytes,
                                   uid, uid_len, out) ||
        nfc_supported_parse_saflok(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_csc(data, length, valid_bits, valid_bits_bytes,
                                uid, uid_len, out) ||
        nfc_supported_parse_hworld(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_metromoney(data, length, valid_bits, valid_bits_bytes,
                                       uid, uid_len, out) ||
        nfc_supported_parse_washcity(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_microel(data, length, valid_bits, valid_bits_bytes,
                                    uid, uid_len, out) ||
        nfc_supported_parse_mizip(data, length, valid_bits, valid_bits_bytes,
                                  uid, uid_len, out) ||
        nfc_supported_parse_hi(data, length, valid_bits, valid_bits_bytes,
                               uid, uid_len, out) ||
        nfc_supported_parse_hid(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_aime(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_troika(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_ppk_variants(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_social_moscow(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_plantain(data, length, valid_bits, valid_bits_bytes,
                                     uid, uid_len, out) ||
        nfc_supported_parse_two_cities(data, length, valid_bits, valid_bits_bytes, out) ||
        nfc_supported_parse_banapass(data, length, valid_bits, valid_bits_bytes, out))
        return true;
    return nfc_supported_parse_umarsh(data, length, valid_bits, valid_bits_bytes, out);
}


static uint8_t nfc_supported_luhn(uint64_t number)
{
    uint64_t payload = number / 10U;
    uint32_t sum = 0;
    uint8_t position = 0;
    while (payload > 0) {
        uint8_t digit = payload % 10U;
        if ((position & 1U) == 0) digit *= 2U;
        if (digit > 9U) digit = digit / 10U + digit % 10U;
        sum += digit;
        payload /= 10U;
        position++;
    }
    return (10U - sum % 10U) % 10U;
}

bool nfc_supported_parse_myki(const nfc_supported_desfire_file_t *file,
                              nfc_supported_result_t *out)
{
    if (!file || !file->data || !out) return false;
    memset(out, 0, sizeof(*out));
    if (file->file_type != 0 || file->declared_size < 8U || file->data_length < 8U)
        return false;
    uint32_t top = nfc_supported_load16(file->data) |
        ((uint32_t)nfc_supported_load16(file->data + 2) << 16);
    uint32_t bottom = nfc_supported_load16(file->data + 4) |
        ((uint32_t)nfc_supported_load16(file->data + 6) << 16);
    if (top != 308425UL || bottom < 10000000UL || bottom >= 100000000UL)
        return false;
    uint64_t number = top * 1000000000ULL + bottom * 10ULL;
    out->card_number = number + nfc_supported_luhn(number);
    out->type = NFC_SUPPORTED_MYKI;
    return true;
}


static uint64_t nfc_supported_load64be(const uint8_t *p)
{
    uint64_t value = 0;
    for (uint8_t i = 0; i < 8U; i++) value = (value << 8) | p[i];
    return value;
}

static void nfc_supported_days_to_date(uint32_t days, uint16_t epoch,
                                       nfc_supported_datetime_t *out)
{
    out->year = epoch;
    out->month = 1;
    while (days >= (clock_is_leap_year(out->year) ? 366U : 365U)) {
        days -= clock_is_leap_year(out->year) ? 366U : 365U;
        out->year++;
    }
    while (days >= clock_days_in_month(out->year, out->month)) {
        days -= clock_days_in_month(out->year, out->month);
        out->month++;
    }
    out->day = days + 1U;
}

static const uint8_t *nfc_supported_charlie_record(const uint8_t *data, uint8_t index)
{
    uint8_t block = (6U + index / 6U) * 4U + (index / 2U) % 3U;
    return &data[(size_t)block * 16U + (index & 1U) * 7U];
}

static uint32_t nfc_supported_charlie_minutes(const uint8_t *record)
{
    return ((uint32_t)nfc_supported_load16be(record) << 8U) | record[2];
}

static void nfc_supported_charlie_date(uint32_t minutes, nfc_supported_datetime_t *out)
{
    nfc_supported_days_to_date(minutes / 1440U, 2003, out);
    out->hour = (minutes % 1440U) / 60U;
    out->minute = minutes % 60U;
}

static bool nfc_supported_parse_charlie(const uint8_t *data, size_t length,
                                        const uint8_t *valid_bits,
                                        size_t valid_bits_bytes,
                                        const uint8_t *uid, size_t uid_len,
                                        nfc_supported_result_t *out)
{
    if (length != 64U * 16U || uid_len < 4U ||
        !nfc_supported_pages_valid(5, 6, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(15, 15, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(24, 26, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(28, 30, valid_bits, valid_bits_bytes))
        return false;
    const uint8_t *trailer = &data[15U * 16U];
    if (memcmp(trailer, "\x5E\xC3\x9B\x02\x2F\x2B", 6U) != 0 ||
        memcmp(trailer + 10U, "\xF6\x62\x24\x8E\x7E\x89", 6U) != 0)
        return false;

    uint16_t uses2 = nfc_supported_load16be(&data[5U * 16U]);
    uint16_t uses3 = nfc_supported_load16be(&data[6U * 16U]);
    uint8_t active_sector = uses2 <= uses3 ? 2U : 3U;
    out->operation_count = (uses2 <= uses3 ? uses2 : uses3) - 1U;
    if (!nfc_supported_pages_valid(active_sector * 4U, active_sector * 4U + 1U,
                                   valid_bits, valid_bits_bytes))
        return false;

    const uint8_t *balance = &data[(size_t)active_sector * 64U];
    uint32_t issued = nfc_supported_charlie_minutes(balance + 6U);
    uint32_t expiry = nfc_supported_charlie_minutes(balance + 17U) & 0x1FFFFFUL;
    out->card_number = nfc_supported_load32be(uid);
    out->balance = (nfc_supported_load16be(balance + 21U) & 0x7FFFU) >> 1U;
    out->charlie_type = nfc_supported_load16be(balance + 16U) >> 6U;
    nfc_supported_charlie_date(issued, &out->check_in);
    if (expiry != 0U && expiry * 8U >= issued)
        nfc_supported_charlie_date(expiry * 8U, &out->expires);

    uint8_t newest = 0;
    uint32_t newest_minutes = 0;
    for (uint8_t i = 0; i < 10U; i++) {
        uint32_t minutes = nfc_supported_charlie_minutes(nfc_supported_charlie_record(data, i));
        if (minutes >= newest_minutes) {
            newest = i;
            newest_minutes = minutes;
        }
    }
    for (uint8_t i = 0; i < 10U; i++) {
        const uint8_t *record = nfc_supported_charlie_record(data, (newest + 10U - i) % 10U);
        nfc_supported_charlie_transaction_t *transaction = &out->charlie_transactions[i];
        uint16_t gate = nfc_supported_load16be(record + 3U);
        nfc_supported_charlie_date(nfc_supported_charlie_minutes(record),
                                   &transaction->datetime);
        transaction->gate = gate >> 3U;
        transaction->fare = (gate & 1U) != 0U;
        transaction->amount = (nfc_supported_load16be(record + 5U) & 0x7FFFU) >> 1U;
    }
    out->type = NFC_SUPPORTED_CHARLIECARD;
    return true;
}

static void nfc_supported_unix_date(uint32_t timestamp, nfc_supported_datetime_t *out)
{
    nfc_supported_days_to_date(timestamp / 86400UL, 1970, out);
    out->hour = (timestamp % 86400UL) / 3600U;
    out->minute = (timestamp % 3600U) / 60U;
    out->second = timestamp % 60U;
}

static bool nfc_supported_parse_zolotaya(const uint8_t *data, size_t length,
                                         const uint8_t *valid_bits,
                                         size_t valid_bits_bytes,
                                         nfc_supported_result_t *out)
{
    static const uint8_t signature[24] = {
        0xE2, 0x87, 0x80, 0x8E, 0x20, 0x87, 0xAE, 0xAB,
        0xAE, 0xF2, 0xA0, 0xEF, 0x20, 0x8A, 0xAE, 0xE0,
        0xAE, 0xAD, 0xA0, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
    if (length != 64U * 16U ||
        !nfc_supported_pages_valid(16, 18, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(24, 24, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(60, 62, valid_bits, valid_bits_bytes) ||
        memcmp(&data[60U * 16U], signature, 16U) != 0 ||
        memcmp(&data[61U * 16U], signature + 16U, 8U) != 0)
        return false;

    uint64_t prefix, postfix, value;
    if (!nfc_supported_bcd(&data[61U * 16U + 10U], 1, &value)) return false;
    out->region_number = value;
    if (!nfc_supported_bcd(&data[62U * 16U + 4U], 2, &prefix) ||
        !nfc_supported_bcd(&data[62U * 16U + 6U], 8, &postfix))
        return false;
    snprintf(out->zk_card_text, sizeof(out->zk_card_text), "%llu%015llu",
             (unsigned long long)prefix, (unsigned long long)(postfix / 10U));

    const uint8_t *trip_info = &data[16U * 16U];
    out->zk_status = trip_info[7] & 0x0FU;
    out->zk_sequence = nfc_supported_load16be(trip_info + 8U);
    out->zk_discount = trip_info[10];
    const uint8_t *refill = &data[17U * 16U + 1U];
    out->zk_refill_machine = nfc_supported_load16(refill);
    nfc_supported_unix_date(nfc_supported_load32le(refill + 2U), &out->last_refill);
    out->zk_refill_amount = nfc_supported_load32le(refill + 6U);
    out->zk_refill_counter = nfc_supported_load16(refill + 10U);

    const uint8_t *trip = &data[18U * 16U];
    if (!nfc_supported_bcd(trip + 2U, 3, &value)) return false;
    out->zk_validator = value;
    out->zk_track = trip[10];
    out->zk_previous_balance = nfc_supported_load32le(trip + 11U);
    nfc_supported_unix_date(nfc_supported_load32le(trip + 6U), &out->zk_last_trip);
    out->zk_validator_letter = trip[1];
    out->balance = nfc_supported_load32le(&data[24U * 16U]);
    out->type = NFC_SUPPORTED_ZOLOTAYA_KORONA;
    return true;
}

static bool nfc_supported_itso_expiry(const char *text, nfc_supported_datetime_t *out)
{
    char *end;
    char first = text[0];
    if (!((first >= '0' && first <= '9') || (first >= 'a' && first <= 'f') ||
          (first >= 'A' && first <= 'F')))
        return false;
    uint32_t days = strtoul(text, &end, 16);
    if (*end != '\0' || (size_t)(end - text) > 8U) return false;
    nfc_supported_days_to_date(days, 1997, out);
    return true;
}

bool nfc_supported_parse_itso(const nfc_supported_desfire_file_t *file,
                              nfc_supported_result_t *out)
{
    if (!file || !file->data || !out) return false;
    memset(out, 0, sizeof(*out));
    if (file->file_type != 0 || file->declared_size < 32U || file->data_length < 32U)
        return false;
    uint64_t first = nfc_supported_load64be(file->data);
    uint64_t second = nfc_supported_load64be(file->data + 8);
    char card[32];
    char date[18];
    snprintf(card, sizeof(card), "%llx%llx",
             (unsigned long long)first, (unsigned long long)second);
    if (strlen(card) < 22U || memcmp(card + 4, "633597", 6) != 0) return false;
    memcpy(out->card_text, card + 4, 18);
    out->card_text[18] = '\0';
    snprintf(date, sizeof(date), "%llx", (unsigned long long)second);
    if (strlen(date) < 13U) return false;
    date[17] = '\0';
    if (!nfc_supported_itso_expiry(date + 12, &out->expires)) return false;
    out->type = NFC_SUPPORTED_ITSO;
    return true;
}

typedef struct __attribute__((packed)) {
    uint32_t serial : 32;
    uint8_t check_digit : 4;
    bool blocked : 1;
    uint16_t txn_number : 16;
    int32_t balance : 21;
    uint16_t days : 15;
    uint16_t minutes : 11;
    uint8_t mode : 3;
    uint16_t usage : 4;
    bool auto_topup : 1;
    uint8_t weekly_journeys : 4;
    uint16_t checksum : 16;
} NfcOpalFile;

bool nfc_supported_parse_opal(const nfc_supported_desfire_file_t *file,
                              nfc_supported_result_t *out)
{
    _Static_assert(sizeof(NfcOpalFile) == 16U, "Opal record layout");
    if (!file || !file->data || !out) return false;
    memset(out, 0, sizeof(*out));
    if (file->file_type != 0 || file->declared_size != 16U || file->data_length < 16U)
        return false;

    NfcOpalFile record;
    memcpy(&record, file->data, sizeof(record));
    if (record.check_digit > 9U) return false;
    out->card_number = record.serial;
    out->check_digit = record.check_digit;
    out->blocked = record.blocked;
    out->operation_count = record.txn_number;
    out->balance_cents = record.balance;
    out->transport_mode = record.mode;
    out->transport_usage = record.usage;
    out->auto_topup = record.auto_topup;
    out->weekly_journeys = record.weekly_journeys;
    nfc_supported_days_to_date(record.days, 1980, &out->expires);
    out->expires.hour = record.minutes / 60U;
    out->expires.minute = record.minutes % 60U;
    out->type = NFC_SUPPORTED_OPAL;
    return true;
}

static bool nfc_supported_clipper_file(const nfc_supported_desfire_file_t *file,
                                       uint8_t type, size_t length)
{
    return file && file->data && file->file_type == type &&
           file->declared_size >= length && file->data_length >= length;
}

bool nfc_supported_parse_clipper(const nfc_supported_desfire_file_t *identity,
                                 const nfc_supported_desfire_file_t *cash,
                                 const nfc_supported_desfire_file_t *index,
                                 const nfc_supported_desfire_file_t *history,
                                 bool mobile, nfc_supported_result_t *out)
{
    if (!out || !nfc_supported_clipper_file(identity, 0, 5U) ||
        !nfc_supported_clipper_file(cash, 1, 32U) ||
        !nfc_supported_clipper_file(index, 1, 16U) ||
        !nfc_supported_clipper_file(history, 0, 512U))
        return false;
    memset(out, 0, sizeof(*out));
    out->card_number = nfc_supported_load32be(identity->data + 1U);
    out->refill_times = nfc_supported_load16be(cash->data + 2U);
    uint32_t updated = nfc_supported_load32be(cash->data + 4U);
    if (updated >= 2208988800UL)
        nfc_supported_unix_date(updated - 2208988800UL, &out->last_refill);
    out->terminal_number = nfc_supported_load16be(cash->data + 8U);
    out->operation_count = nfc_supported_load16be(cash->data + 16U);
    out->balance_cents = (int16_t)nfc_supported_load16be(cash->data + 18U);
    out->transport_mode = mobile;
    out->clipper_history = history->data;
    for (uint8_t i = 0; i < 16U && index->data[i] != 0xFFU; i++) {
        if (index->data[i] >= 16U) break;
        out->clipper_history_records[out->clipper_history_count++] = index->data[i];
    }
    out->type = NFC_SUPPORTED_CLIPPER;
    return true;
}

bool nfc_supported_clipper_event(const uint8_t *history, uint8_t record_number,
                                 nfc_supported_result_t *out)
{
    if (!history || !out || record_number >= 16U) return false;
    const uint8_t *record = history + (size_t)record_number * 32U;
    if (record[0] != 0x10U || nfc_supported_load16be(record + 2U) == 0U) return false;
    memset(out, 0, sizeof(*out));
    out->type = NFC_SUPPORTED_CLIPPER;
    out->clipper_agency = nfc_supported_load16be(record + 2U);
    out->balance_cents = (int16_t)nfc_supported_load16be(record + 6U);
    out->clipper_vehicle = nfc_supported_load16be(record + 10U);
    uint32_t time_on = nfc_supported_load32be(record + 12U);
    uint32_t time_off = nfc_supported_load32be(record + 16U);
    if (time_on >= 2208988800UL)
        nfc_supported_unix_date(time_on - 2208988800UL, &out->check_in);
    if (time_off >= 2208988800UL)
        nfc_supported_unix_date(time_off - 2208988800UL, &out->expires);
    out->clipper_zone_on = nfc_supported_load16be(record + 20U);
    out->clipper_zone_off = nfc_supported_load16be(record + 22U);
    return true;
}

const char *nfc_supported_aic_vendor(uint8_t vendor)
{
    switch (vendor) {
    case 0x2A: return "Bandai Namco Passport";
    case 0x3A: return "Bandai Namco Passport (Old)";
    case 0x68: return "Konami e-amusement pass";
    case 0x78: return "SEGA Aime";
    case 0x79: return "Taito NESiCA";
    default: return NULL;
    }
}

bool nfc_supported_parse_felica(const uint8_t pmm[8], const uint8_t *data, size_t length,
                                const uint8_t *valid_bits, size_t valid_bits_bytes,
                                nfc_supported_result_t *out)
{
    if (!pmm || !data || !out || (pmm[1] != 0xF0U && pmm[1] != 0xF1U) ||
        length < (FELICA_ID_BLOCK_INDEX + 1U) * FELICA_BLOCK_SIZE ||
        !nfc_supported_pages_valid(0, 0, valid_bits, valid_bits_bytes) ||
        !nfc_supported_pages_valid(FELICA_ID_BLOCK_INDEX, FELICA_ID_BLOCK_INDEX,
                                   valid_bits, valid_bits_bytes))
        return false;
    const uint8_t *id = &data[FELICA_ID_BLOCK_INDEX * FELICA_BLOCK_SIZE];
    if (id[8] != 0U || !nfc_supported_aic_vendor(id[9])) return false;
    memset(out, 0, sizeof(*out));
    out->type = NFC_SUPPORTED_AIC;
    out->aic_vendor = id[9];
    return true;
}

const char *nfc_supported_opal_mode(uint8_t mode, uint8_t usage)
{
    if (usage >= 4U && usage <= 6U) return "Manly Ferry";
    static const char *const modes[] = {
        "Rail / Metro", "Ferry / Light Rail", "Bus",
    };
    return mode < sizeof(modes) / sizeof(modes[0]) ? modes[mode] : "Unknown mode";
}

const char *nfc_supported_opal_usage(uint8_t usage)
{
    if (usage >= 4U && usage <= 6U) usage -= 3U;
    static const char *const usages[] = {
        "New / Unused",
        "Tap on: new journey",
        "Tap on: transfer from same mode",
        "Tap on: transfer from other mode",
        "Tap off: distance fare",
        "Tap off: flat fare",
        "Automated tap off: failed to tap off",
        "Tap off: end of trip without start",
        "Tap off: reversal",
        "Tap on: rejected",
    };
    if (usage <= 3U) return usages[usage];
    if (usage >= 7U && usage <= 12U) return usages[usage - 3U];
    return "Unknown usage";
}
