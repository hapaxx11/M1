/* See COPYING.txt for license details. */

#include "nfc_mosgortrans.h"
#include "m1_clock_util.h"
#include <string.h>

static uint32_t bits(const uint8_t *data, uint16_t offset, uint8_t count)
{
    uint32_t result = 0;
    for (uint8_t i = 0; i < count; i++) {
        uint16_t bit = offset + i;
        result |= (uint32_t)((data[bit >> 3U] >> (bit & 7U)) & 1U) << i;
    }
    return result;
}

static void date_add_days(nfc_mosgortrans_datetime_t *out, uint32_t days, uint16_t start_year)
{
    out->year = start_year;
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
    if (out->day > 1U) out->day--;
    else {
        out->month = 12U;
        out->year--;
        out->day = 31U;
    }
}

static void seconds_date(uint32_t seconds, uint16_t start_year,
                         nfc_mosgortrans_datetime_t *out)
{
    date_add_days(out, seconds / 86400UL, start_year);
    out->hour = (seconds % 86400UL) / 3600U;
    out->minute = (seconds % 3600UL) / 60U;
    out->second = seconds % 60U;
}

bool nfc_mosgortrans_parse(const uint8_t block[32], nfc_mosgortrans_record_t *out)
{
    if (!block || !out) return false;
    memset(out, 0, sizeof(*out));
    uint16_t department = bits(block, 0, 10);
    static const uint16_t departments[] = {0x106, 0x108, 0x10A, 0x10E, 0x110, 0x117};
    bool valid = false;
    for (uint8_t i = 0; i < sizeof(departments) / sizeof(departments[0]); i++)
        if (department == departments[i]) valid = true;
    if (!valid) return false;
    uint16_t layout = bits(block, 52, 4);
    uint16_t extended = bits(block, 52, 9);
    uint16_t full = bits(block, 52, 14);
    if (full == 0x3CCBU || full == 0x3C0BU) layout = full;
    else if (layout == 0x0EU || (extended >= 0xE1U && extended <= 0xE6U)) layout = extended;
    else if (layout == 0x0FU) layout = full;
    out->layout = layout;
    out->number = bits(block, 20, 32);
    if (layout == 2U) {
        out->use_before.year = 1992;
        date_add_days(&out->use_before, bits(block, 56, 16), 1992);
        out->valid_from.year = 1992;
        date_add_days(&out->valid_from, bits(block, 157, 16), 1992);
        out->valid_to.year = 1992;
        date_add_days(&out->valid_to, bits(block, 173, 16), 1992);
        if (bits(block, 157, 16) == 0U || bits(block, 173, 16) == 0U) return false;
        out->total_trips = bits(block, 221, 16);
        seconds_date(bits(block, 141, 16) * 86400UL + bits(block, 129, 12) * 60UL +
                     bits(block, 219, 6), 1992, &out->trip);
    } else if (layout == 6U) {
        date_add_days(&out->use_before, bits(block, 56, 16), 1992);
        date_add_days(&out->valid_from, bits(block, 157, 16), 1992);
        date_add_days(&out->valid_to, bits(block, 173, 16), 1992);
        out->remaining_trips = bits(block, 197, 10);
        out->total_trips = bits(block, 223, 16);
        seconds_date((bits(block, 141, 16) * 1440UL + bits(block, 129, 12)) * 60UL,
                     1992, &out->trip);
        out->validator = bits(block, 193, 4) * 1024U + bits(block, 213, 10);
    } else if (layout == 8U) {
        uint32_t valid_from = bits(block, 128, 16);
        uint32_t valid_days = bits(block, 144, 8);
        date_add_days(&out->use_before, bits(block, 56, 16), 1992);
        date_add_days(&out->valid_from, valid_from, 1992);
        date_add_days(&out->valid_to, valid_from + valid_days, 1992);
        out->remaining_trips = bits(block, 168, 8);
        out->validator = bits(block, 177, 15);
    } else if (layout == 10U) {
        uint32_t valid_from = bits(block, 64, 12);
        uint32_t valid_minutes = bits(block, 76, 19);
        uint32_t start = bits(block, 96, 19);
        uint32_t transfer = bits(block, 119, 7);
        date_add_days(&out->use_before, 0, 2016);
        date_add_days(&out->valid_from, valid_from, 2016);
        seconds_date(valid_minutes > 0U ? (valid_from * 1440UL + valid_minutes - 1U) * 60UL : 0U,
                     2016, &out->valid_to);
        if (start > 0U)
            seconds_date((valid_from * 1440UL + start) * 60UL, 2016, &out->trip);
        if (transfer > 0U)
            seconds_date((valid_from * 1440UL + start + transfer) * 60UL, 2016, &out->transfer);
        out->remaining_trips = bits(block, 128, 8);
        out->validator = bits(block, 136, 16);
        uint8_t flag = bits(block, 126, 2);
        out->transport = flag == 2U ? 2U :
                         flag == 1U && (bits(block, 152, 2) || bits(block, 154, 2) ||
                                        bits(block, 156, 2) || bits(block, 158, 2)) ? 1U : 0U;
    } else if (layout == 12U || layout == 13U) {
        uint32_t use_before = layout == 12U ? bits(block, 56, 16) : bits(block, 64, 16);
        uint32_t valid_from = bits(block, 128, 16);
        uint32_t start_date = bits(block, 224, 16);
        uint32_t start_time = bits(block, 240, 11);
        date_add_days(&out->use_before, use_before, 1992);
        date_add_days(&out->valid_from, valid_from, 1992);
        date_add_days(&out->valid_to, valid_from + bits(block, 144, 8), 1992);
        out->remaining_trips = bits(block, 166, 10);
        out->validator = bits(block, 176, 16);
        if (start_date > 0U)
            seconds_date((start_date * 1440UL + start_time) * 60UL, 1992, &out->trip);
        if (layout == 13U && bits(block, 155, 5) > 0U)
            seconds_date((start_date * 1440UL + start_time + bits(block, 155, 5)) * 60UL,
                         1992, &out->transfer);
    } else if (layout == 0xE1U) {
        date_add_days(&out->use_before, bits(block, 61, 16), 1992);
        out->validator = bits(block, 128, 16);
        uint32_t start_date = bits(block, 144, 16);
        uint32_t start_time = bits(block, 160, 11);
        if (start_date > 0U)
            seconds_date((start_date * 1440UL + start_time) * 60UL, 1992, &out->trip);
        out->remaining_funds = bits(block, 196, 19) / 100U;
        uint8_t first = bits(block, 171, 2);
        uint8_t second = bits(block, 173, 2);
        out->transport = first == 2U ? 2U : first == 3U ? 4U :
                         first == 1U && second == 1U ? 1U :
                         first == 1U && second == 2U ? 3U : 0U;
    } else if (layout == 0xE2U) {
        uint32_t valid_from = bits(block, 97, 16);
        uint32_t activate = bits(block, 113, 9);
        uint32_t valid_minutes = bits(block, 131, 20);
        uint32_t start_neg = bits(block, 196, 20);
        uint32_t transfer = bits(block, 154, 8);
        date_add_days(&out->use_before, bits(block, 71, 16), 1992);
        date_add_days(&out->valid_from, valid_from, 1992);
        if (activate > 0U) date_add_days(&out->valid_to, valid_from + activate, 1992);
        else if (valid_minutes > 0U)
            seconds_date((valid_from * 1440UL + valid_minutes - 1U) * 60UL, 1992, &out->valid_to);
        if (start_neg > 0U)
            seconds_date((valid_from * 1440UL + valid_minutes - start_neg) * 60UL,
                         1992, &out->trip);
        if (transfer > 0U)
            seconds_date((valid_from * 1440UL + valid_minutes - start_neg + transfer) * 60UL,
                         1992, &out->transfer);
        out->remaining_trips = bits(block, 167, 10);
        out->validator = bits(block, 177, 16);
        uint8_t transport = bits(block, 163, 2);
        out->transport = transport == 1U ? 1U : transport == 2U ? 3U : transport == 3U ? 2U : 0U;
    } else if (layout == 0xE3U) {
        date_add_days(&out->use_before, bits(block, 61, 16), 1992);
        out->remaining_funds = bits(block, 188, 22);
        out->validator = bits(block, 128, 16);
        seconds_date(bits(block, 144, 23) * 60UL, 2016, &out->trip);
        out->fare = bits(block, 210, 2);
        uint8_t flag = bits(block, 178, 2);
        out->transport = flag == 2U ? 2U :
                         flag == 1U && (bits(block, 180, 2) || bits(block, 182, 2) ||
                                        bits(block, 184, 2) || bits(block, 186, 2)) ? 1U : 0U;
    } else if (layout == 0xE4U) {
        uint32_t valid_from = bits(block, 94, 13);
        uint32_t activate = bits(block, 107, 9);
        uint32_t valid_minutes = bits(block, 128, 20);
        uint32_t start_neg = bits(block, 195, 20);
        date_add_days(&out->use_before, bits(block, 71, 13), 2016);
        date_add_days(&out->valid_from, valid_from, 2016);
        if (bits(block, 215, 1)) date_add_days(&out->valid_to, valid_from + activate, 2016);
        else if (valid_minutes > 0U)
            seconds_date((valid_from * 1440UL + valid_minutes - 1U) * 60UL, 2016, &out->valid_to);
        if (start_neg > 0U)
            seconds_date((valid_from * 1440UL + valid_minutes - start_neg) * 60UL,
                         2016, &out->trip);
        uint32_t transfer = bits(block, 152, 7);
        if (transfer > 0U)
            seconds_date((valid_from * 1440UL + valid_minutes - start_neg + transfer) * 60UL,
                         2016, &out->transfer);
        out->remaining_trips = bits(block, 169, 10);
        out->validator = bits(block, 179, 16);
        uint8_t flag = bits(block, 159, 2);
        out->transport = flag == 2U ? 2U :
                         flag == 1U && (bits(block, 161, 2) || bits(block, 163, 2) ||
                                        bits(block, 165, 2) || bits(block, 167, 2)) ? 1U : 0U;
    } else if (layout == 0xE5U) {
        uint32_t start = bits(block, 128, 23);
        date_add_days(&out->use_before, bits(block, 61, 13), 2019);
        seconds_date(bits(block, 84, 23) * 60UL, 2019, &out->valid_to);
        if (start > 0U) seconds_date(start * 60UL, 2019, &out->trip);
        uint32_t metro = bits(block, 151, 7);
        if (metro > 0U) seconds_date((start + metro) * 60UL, 2019, &out->metro_trip);
        uint32_t transfer = bits(block, 158, 7);
        if (transfer > 0U) seconds_date((start + transfer) * 60UL, 2019, &out->transfer);
        out->remaining_funds = bits(block, 167, 19) / 100U;
        out->validator = bits(block, 186, 16);
    } else if (layout == 0xE6U) {
        uint32_t valid_from = bits(block, 94, 23);
        uint32_t valid_minutes = bits(block, 128, 20);
        uint32_t start_neg = bits(block, 148, 20);
        date_add_days(&out->use_before, bits(block, 71, 13), 2019);
        seconds_date(valid_from * 60UL, 2019, &out->valid_from);
        if (valid_minutes > 0U)
            seconds_date((valid_from + valid_minutes - 1U) * 60UL, 2019, &out->valid_to);
        if (start_neg > 0U)
            seconds_date((valid_from + valid_minutes - start_neg) * 60UL, 2019, &out->trip);
        uint32_t metro = bits(block, 168, 7);
        if (metro > 0U)
            seconds_date((valid_from + valid_minutes - start_neg + metro) * 60UL,
                         2019, &out->metro_trip);
        out->remaining_trips = bits(block, 182, 7);
        out->validator = bits(block, 189, 16);
    } else if (layout == 0x3CCBU || layout == 0x3C0BU) {
        date_add_days(&out->valid_from, bits(block, 66, 16), 1992);
        date_add_days(&out->valid_to, bits(block, 82, 16), 1992);
    } else {
        return false;
    }
    out->valid = true;
    return true;
}
