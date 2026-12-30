/* See COPYING.txt for license details. */

/**
 * @file  nfc_poller_helpers.c
 * @brief Pure-logic helpers extracted from nfc_poller.c.
 *
 * Hardware-independent — no HAL, RTOS, or RFAL dependencies.
 * Both firmware and host-side unit tests compile this file directly.
 */

#include "nfc_poller_helpers.h"
#include <string.h>


bool nfcv_parse_security_status(const uint8_t *response, uint16_t length,
                                uint8_t expected_count, uint8_t *out)
{
    if (!response || !out || expected_count == 0 ||
        length != (uint16_t)expected_count + 1U || (response[0] & 0x01U) != 0)
        return false;
    memcpy(out, &response[1], expected_count);
    return true;
}

bool nfcv_parse_system_information(const uint8_t *response, uint16_t length,
                                   nfcv_memory_info_t *out)
{
    if (!response || !out || length < 12 || (response[0] & 0x01U))
        return false;
    memset(out, 0, sizeof(*out));

    uint8_t flags = response[1];
    out->flags = flags;
    uint16_t offset = 10;
    if (flags & 0x01U) out->dsfid = response[offset++];
    if (flags & 0x02U) out->afi = response[offset++];
    if (!(flags & 0x04U) || offset + 2 > length)
        return false;

    out->block_count = (uint16_t)response[offset] + 1U;
    out->block_size = (uint8_t)((response[offset + 1] & 0x1FU) + 1U);
    offset += 2;
    if ((flags & 0x08U) && offset < length) out->ic_ref = response[offset];
    return out->block_count > 0 && out->block_size > 0;
}

bool nfc_emv_tlv_next(const uint8_t *data, uint16_t length, uint16_t *offset,
                      nfc_emv_tlv_t *out)
{
    if (!data || !offset || !out || *offset >= length) return false;
    uint16_t pos = *offset;
    uint8_t first = data[pos++];
    if (first == 0 || first == 0xFFU) return false;

    uint16_t tag = first;
    if ((first & 0x1FU) == 0x1FU) {
        if (pos >= length || (data[pos] & 0x80U)) return false;
        tag = (uint16_t)((uint16_t)first << 8) | data[pos++];
    }
    if (pos >= length) return false;

    uint8_t length_byte = data[pos++];
    uint16_t value_len = length_byte;
    if (length_byte & 0x80U) {
        uint8_t length_bytes = length_byte & 0x7FU;
        if (length_bytes == 0 || length_bytes > 2 || (uint16_t)length_bytes > length - pos)
            return false;
        value_len = 0;
        for (uint8_t i = 0; i < length_bytes; i++)
            value_len = (uint16_t)(value_len << 8) | data[pos++];
    }
    if (value_len > length - pos) return false;

    out->tag = tag;
    out->value = &data[pos];
    out->value_len = value_len;
    out->constructed = (first & 0x20U) != 0;
    *offset = pos + value_len;
    return true;
}

static int8_t nfc_emv_bcd_digit(uint8_t value)
{
    return value <= 9 ? (int8_t)value : -1;
}

bool nfc_emv_track2_parse(const uint8_t *data, uint16_t length,
                          uint8_t pan[10], uint8_t *pan_len,
                          uint8_t *expiration_year, uint8_t *expiration_month)
{
    if (!data || !pan || !pan_len || !expiration_year || !expiration_month) return false;
    memset(pan, 0, 10);
    *pan_len = 0;
    *expiration_year = 0;
    *expiration_month = 0;

    uint8_t digits[19];
    uint8_t digit_count = 0;
    uint32_t nibble = 0;
    const uint32_t nibble_count = (uint32_t)length * 2UL;
    while (nibble < nibble_count) {
        uint8_t byte = data[nibble / 2U];
        uint8_t value = (nibble & 1U) ? (byte & 0x0FU) : (byte >> 4);
        nibble++;
        if (value == 0x0DU) break;
        if (digit_count >= sizeof(digits) || nfc_emv_bcd_digit(value) < 0) return false;
        digits[digit_count++] = value;
    }
    if (digit_count == 0 || nibble > nibble_count || nibble + 4U > nibble_count)
        return false;

    uint8_t date[4];
    for (uint8_t i = 0; i < 4U; i++) {
        uint8_t byte = data[(nibble + i) / 2U];
        uint8_t value = ((nibble + i) & 1U) ? (byte & 0x0FU) : (byte >> 4);
        if (nfc_emv_bcd_digit(value) < 0) return false;
        date[i] = value;
    }
    uint8_t month = (uint8_t)(date[2] << 4) | date[3];
    if (month == 0 || month > 0x12U) return false;

    for (uint8_t i = 0; i < digit_count; i++)
        pan[i / 2U] |= (i & 1U) ? digits[i] : (uint8_t)(digits[i] << 4);
    if (digit_count & 1U) pan[digit_count / 2U] |= 0x0FU;
    *pan_len = (digit_count + 1U) / 2U;
    *expiration_year = (uint8_t)(date[0] << 4) | date[1];
    *expiration_month = month;
    return true;
}

typedef struct {
    const uint8_t *data;
    uint16_t tag;
    uint8_t length;
} nfc_emv_pdol_value_t;

static const uint8_t nfc_emv_pdol_terminal_info[] = {0xC8, 0x80, 0x00};
static const uint8_t nfc_emv_pdol_zero1[] = {0x00};
static const uint8_t nfc_emv_pdol_merchant_type[] = {0x01};
static const uint8_t nfc_emv_pdol_qualifiers[] = {0x79, 0x00, 0x40, 0x80};
static const uint8_t nfc_emv_pdol_amount[] = {0x00, 0x00, 0x00, 0x10, 0x00, 0x00};
static const uint8_t nfc_emv_pdol_zero6[6] = {0};
static const uint8_t nfc_emv_pdol_currency[] = {0x01, 0x24};
static const uint8_t nfc_emv_pdol_zero5[5] = {0};
static const uint8_t nfc_emv_pdol_date[] = {0x19, 0x01, 0x01};
static const uint8_t nfc_emv_pdol_zero20[20] = {0};
static const uint8_t nfc_emv_pdol_unpredictable[] = {0x82, 0x3D, 0xDE, 0x7A};

static const nfc_emv_pdol_value_t nfc_emv_pdol_values[] = {
    {nfc_emv_pdol_terminal_info, 0x9F59, 3},
    {nfc_emv_pdol_zero1, 0x9F5A, 1},
    {nfc_emv_pdol_merchant_type, 0x9F58, 1},
    {nfc_emv_pdol_qualifiers, 0x9F66, 4},
    {nfc_emv_pdol_qualifiers, 0x9F40, 4},
    {nfc_emv_pdol_amount, 0x9F02, 6},
    {nfc_emv_pdol_zero6, 0x9F03, 6},
    {nfc_emv_pdol_currency, 0x9F1A, 2},
    {nfc_emv_pdol_currency, 0x5F2A, 2},
    {nfc_emv_pdol_zero5, 0x95, 5},
    {nfc_emv_pdol_date, 0x9A, 3},
    {nfc_emv_pdol_zero1, 0x9C, 1},
    {nfc_emv_pdol_zero20, 0x98, 20},
    {nfc_emv_pdol_unpredictable, 0x9F37, 4},
};

static bool nfc_emv_dol_next(const uint8_t *data, uint16_t length, uint16_t *offset,
                             uint16_t *tag, uint8_t *value_len)
{
    if (*offset >= length) return false;
    uint16_t pos = *offset;
    uint8_t first = data[pos++];
    if (first == 0 || first == 0xFFU) return false;
    *tag = first;
    if ((first & 0x1FU) == 0x1FU) {
        if (pos >= length || (data[pos] & 0x80U)) return false;
        *tag = (uint16_t)((uint16_t)first << 8) | data[pos++];
    }
    if (pos >= length || (data[pos] & 0x80U)) return false;
    *value_len = data[pos++];
    *offset = pos;
    return true;
}

bool nfc_emv_prepare_pdol(const uint8_t *pdol, uint16_t pdol_len,
                          uint8_t *out, uint16_t capacity, uint16_t *out_len)
{
    if ((!pdol && pdol_len > 0) || !out || !out_len) return false;
    *out_len = 0;
    uint16_t offset = 0;
    uint16_t total = 0;
    while (offset < pdol_len) {
        uint16_t tag;
        uint8_t value_len;
        if (!nfc_emv_dol_next(pdol, pdol_len, &offset, &tag, &value_len) ||
            value_len > capacity - total || (uint16_t)total + value_len > 255U) {
            *out_len = 0;
            return false;
        }

        const uint8_t *value = NULL;
        uint8_t known_len = 0;
        for (uint8_t i = 0; i < sizeof(nfc_emv_pdol_values) / sizeof(nfc_emv_pdol_values[0]); i++) {
            if (tag == nfc_emv_pdol_values[i].tag) {
                value = nfc_emv_pdol_values[i].data;
                known_len = nfc_emv_pdol_values[i].length;
                break;
            }
        }
        if (value && value_len > known_len) {
            *out_len = 0;
            return false;
        }
        if (value) memcpy(&out[total], value, value_len);
        else memset(&out[total], 0, value_len);
        total += value_len;
    }
    *out_len = total;
    return true;
}

bool nfc_emv_build_gpo(const uint8_t *pdol, uint16_t pdol_len,
                       uint8_t *apdu, uint16_t capacity, uint16_t *apdu_len)
{
    if (!apdu_len) return false;
    *apdu_len = 0;
    if (!apdu || capacity < 8U) return false;
    uint16_t data_len = 0;
    if (!nfc_emv_prepare_pdol(pdol, pdol_len, &apdu[7], capacity - 8U, &data_len) ||
        data_len > 253U)
        return false;
    apdu[0] = 0x80;
    apdu[1] = 0xA8;
    apdu[2] = 0;
    apdu[3] = 0;
    apdu[4] = (uint8_t)(data_len + 2U);
    apdu[5] = 0x83;
    apdu[6] = (uint8_t)data_len;
    apdu[7U + data_len] = 0;
    *apdu_len = data_len + 8U;
    return true;
}

static bool nfc_emv_set_text(char *dest, uint8_t capacity,
                             const uint8_t *value, uint16_t length, bool trim_space)
{
    if (length > capacity) return false;
    memcpy(dest, value, length);
    dest[length] = '\0';
    if (trim_space) {
        for (uint16_t i = 0; i < length; i++) {
            if (dest[i] == ' ') {
                dest[i] = '\0';
                break;
            }
        }
    }
    return true;
}

static bool nfc_emv_decode_value(const nfc_emv_tlv_t *tlv, nfc_emv_application_t *app)
{
    const uint8_t *value = tlv->value;
    uint16_t length = tlv->value_len;
    switch (tlv->tag) {
    case 0x4F:
        if (length == 0 || length > sizeof(app->aid)) return false;
        memcpy(app->aid, value, length);
        app->aid_len = (uint8_t)length;
        app->present |= NFC_EMV_FIELD_AID;
        break;
    case 0x50:
        if (!nfc_emv_set_text(app->application_label, NFC_EMV_TEXT_MAX, value, length, false))
            return false;
        app->present |= NFC_EMV_FIELD_LABEL;
        break;
    case 0x9F12:
        if (!nfc_emv_set_text(app->application_name, NFC_EMV_TEXT_MAX, value, length, false))
            return false;
        app->present |= NFC_EMV_FIELD_NAME;
        break;
    case 0x5F20:
    case 0x9F0B:
        if (!nfc_emv_set_text(app->cardholder_name, NFC_EMV_CARDHOLDER_MAX, value, length, true))
            return false;
        app->present |= NFC_EMV_FIELD_CARDHOLDER;
        break;
    case 0x5A:
        if (length == 0 || length > sizeof(app->pan)) return false;
        memcpy(app->pan, value, length);
        app->pan_len = (uint8_t)length;
        app->present |= NFC_EMV_FIELD_PAN;
        break;
    case 0x57:
    case 0x9F6B:
        if (!nfc_emv_track2_parse(value, length, app->pan, &app->pan_len,
                                  &app->expiration_year, &app->expiration_month))
            return false;
        app->expiration_day = 0;
        app->present |= NFC_EMV_FIELD_PAN | NFC_EMV_FIELD_EXPIRATION;
        break;
    case 0x5F24:
        if (length != 3) return false;
        app->expiration_year = value[0];
        app->expiration_month = value[1];
        app->expiration_day = value[2];
        app->present |= NFC_EMV_FIELD_EXPIRATION;
        break;
    case 0x5F25:
        if (length != 3) return false;
        app->effective_year = value[0];
        app->effective_month = value[1];
        app->effective_day = value[2];
        app->present |= NFC_EMV_FIELD_EFFECTIVE;
        break;
    case 0x82:
        if (length != 2) return false;
        memcpy(app->application_interchange_profile, value, 2);
        app->present |= NFC_EMV_FIELD_AIP;
        break;
    case 0x80:
        if (length < 2 || length - 2U > sizeof(app->afl) || ((length - 2U) & 3U)) return false;
        memcpy(app->application_interchange_profile, value, 2);
        memcpy(app->afl, value + 2, length - 2U);
        app->afl_len = length - 2U;
        app->present |= NFC_EMV_FIELD_AIP | NFC_EMV_FIELD_AFL;
        break;
    case 0x94:
        if (length > sizeof(app->afl) || (length & 3U)) return false;
        memcpy(app->afl, value, length);
        app->afl_len = length;
        app->present |= NFC_EMV_FIELD_AFL;
        break;
    case 0x9F38:
        if (length > sizeof(app->pdol)) return false;
        memcpy(app->pdol, value, length);
        app->pdol_len = length;
        app->present |= NFC_EMV_FIELD_PDOL;
        break;
    case 0x5F28:
        if (length != 2) return false;
        app->country_code = (uint16_t)((uint16_t)value[0] << 8) | value[1];
        app->present |= NFC_EMV_FIELD_COUNTRY;
        break;
    case 0x9F42:
        if (length != 2) return false;
        app->currency_code = (uint16_t)((uint16_t)value[0] << 8) | value[1];
        app->present |= NFC_EMV_FIELD_CURRENCY;
        break;
    case 0x87:
        if (length != 1) return false;
        app->priority = value[0];
        app->present |= NFC_EMV_FIELD_PRIORITY;
        break;
    case 0x9F4D:
        if (length != 2) return false;
        app->log_sfi = value[0];
        app->log_records = value[1];
        app->present |= NFC_EMV_FIELD_LOG_ENTRY;
        break;
    case 0x9F4F:
        if (length > sizeof(app->log_format)) return false;
        memcpy(app->log_format, value, length);
        app->log_format_len = (uint8_t)length;
        app->present |= NFC_EMV_FIELD_LOG_FORMAT;
        break;
    case 0x9F17:
        if (length != 1) return false;
        app->pin_try_counter = value[0];
        app->present |= NFC_EMV_FIELD_PIN_COUNTER;
        break;
    case 0x9F36:
        if (length != 2) return false;
        app->transaction_counter = (uint16_t)((uint16_t)value[0] << 8) | value[1];
        app->present |= NFC_EMV_FIELD_ATC;
        break;
    case 0x9F13:
        if (length != 2) return false;
        app->last_online_atc = (uint16_t)((uint16_t)value[0] << 8) | value[1];
        app->present |= NFC_EMV_FIELD_LAST_ONLINE_ATC;
        break;
    default:
        break;
    }
    return true;
}

static bool nfc_emv_decode_tree(const uint8_t *data, uint16_t length,
                                nfc_emv_application_t *app, uint8_t depth)
{
    uint16_t offset = 0;
    while (offset < length) {
        nfc_emv_tlv_t tlv;
        if (!nfc_emv_tlv_next(data, length, &offset, &tlv)) return false;
        if (tlv.constructed) {
            if (depth >= 4U || !nfc_emv_decode_tree(tlv.value, tlv.value_len, app, depth + 1U))
                return false;
        } else if (!nfc_emv_decode_value(&tlv, app)) {
            return false;
        }
    }
    return true;
}

bool nfc_emv_response_parse(const uint8_t *response, uint16_t length,
                            nfc_emv_application_t *app)
{
    if (!response || !app || length < 2U || response[length - 2U] != 0x90U ||
        response[length - 1U] != 0x00U)
        return false;
    return nfc_emv_decode_tree(response, length - 2U, app, 0);
}

bool nfc_emv_format_pan(const uint8_t *pan, uint8_t pan_len,
                        char *out, size_t capacity)
{
    if (!pan || !out || pan_len == 0 || pan_len > NFC_EMV_PAN_MAX) return false;
    uint8_t digits = 0;
    for (uint8_t i = 0; i < pan_len; i++) {
        uint8_t nibbles[] = {pan[i] >> 4, pan[i] & 0x0FU};
        for (uint8_t j = 0; j < 2U; j++) {
            if (nibbles[j] == 0x0FU && (i + 1U == pan_len)) continue;
            if (nibbles[j] > 9 || (uint16_t)digits + 2U > capacity) return false;
            out[digits++] = (char)('0' + nibbles[j]);
        }
    }
    if ((uint16_t)digits + 1U > capacity) return false;
    out[digits] = '\0';
    return digits > 0;
}

static bool nfc_emv_amount_decode(const uint8_t *value, uint8_t length, uint64_t *amount)
{
    if (length == 0 || length > 6U) return false;
    uint64_t decoded = 0;
    for (uint8_t i = 0; i < length; i++) {
        uint8_t high = value[i] >> 4;
        uint8_t low = value[i] & 0x0FU;
        if (high > 9 || low > 9) return false;
        decoded = decoded * 100U + high * 10U + low;
    }
    *amount = decoded;
    return true;
}

bool nfc_emv_log_decode(const uint8_t *data, uint16_t data_len,
                        const uint8_t *format, uint16_t format_len,
                        nfc_emv_transaction_t *transaction)
{
    if (!data || !format || !transaction) return false;
    memset(transaction, 0, sizeof(*transaction));
    uint16_t data_offset = 0;
    uint16_t format_offset = 0;
    while (format_offset < format_len) {
        uint16_t tag;
        uint8_t length;
        if (!nfc_emv_dol_next(format, format_len, &format_offset, &tag, &length) ||
            length > data_len - data_offset)
            return false;
        const uint8_t *value = &data[data_offset];
        data_offset += length;
        switch (tag) {
        case 0x9F36:
            if (length != 2) return false;
            transaction->atc = (uint16_t)((uint16_t)value[0] << 8) | value[1];
            transaction->fields |= NFC_EMV_TRANSACTION_ATC;
            break;
        case 0x9F02:
            if (!nfc_emv_amount_decode(value, length, &transaction->amount)) return false;
            transaction->fields |= NFC_EMV_TRANSACTION_AMOUNT;
            break;
        case 0x9F1A:
            if (length != 2) return false;
            transaction->country = (uint16_t)((uint16_t)value[0] << 8) | value[1];
            transaction->fields |= NFC_EMV_TRANSACTION_COUNTRY;
            break;
        case 0x5F2A:
            if (length != 2) return false;
            transaction->currency = (uint16_t)((uint16_t)value[0] << 8) | value[1];
            transaction->fields |= NFC_EMV_TRANSACTION_CURRENCY;
            break;
        case 0x9A:
            if (length != 3) return false;
            transaction->date = (uint32_t)value[0] << 16 |
                                (uint32_t)value[1] << 8 | value[2];
            transaction->fields |= NFC_EMV_TRANSACTION_DATE;
            break;
        case 0x9F21:
            if (length != 3) return false;
            transaction->time = (uint32_t)value[0] << 16 |
                                (uint32_t)value[1] << 8 | value[2];
            transaction->fields |= NFC_EMV_TRANSACTION_TIME;
            break;
        default:
            break;
        }
    }
    return true;
}

bool mfc_is_classic_sak(uint8_t sak)
{
    switch (sak) {
    case 0x01: /* Classic 1K (TNP3xxx) */
    case 0x08: /* Classic 1K */
    case 0x09: /* MIFARE Mini */
    case 0x10: /* Plus 2K SL2 */
    case 0x11: /* Plus 4K SL2 */
    case 0x18: /* Classic 4K */
    case 0x19: /* Classic 2K */
    case 0x28: /* Classic EV1 1K */
    case 0x38: /* Classic EV1 4K */
        return true;
    default:
        return false;
    }
}
