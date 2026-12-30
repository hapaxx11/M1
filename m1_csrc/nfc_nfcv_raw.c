/* See COPYING.txt for license details. */

#include "nfc_nfcv_raw.h"

#include "rfal_crc.h"

uint16_t nfc_nfcv_raw_append_crc(uint8_t *frame, uint16_t length, uint16_t capacity)
{
    uint16_t crc;
    if (frame == NULL || length > capacity || capacity - length < 2)
        return length;
    crc = (uint16_t)~rfalCrcCalculateCcitt(0xFFFFU, frame, length);
    frame[length++] = (uint8_t)crc;
    frame[length++] = (uint8_t)(crc >> 8U);
    return length;
}

uint16_t nfc_nfca_raw_append_crc(uint8_t *frame, uint16_t length, uint16_t capacity)
{
    uint16_t crc;
    if (frame == NULL || length > capacity || capacity - length < 2)
        return length;
    crc = rfalCrcCalculateCcitt(0x6363U, frame, length);
    frame[length++] = (uint8_t)crc;
    frame[length++] = (uint8_t)(crc >> 8U);
    return length;
}

#include "crc16_ccitt.h"

uint16_t nfc_felica_raw_append_crc(uint8_t *frame, uint16_t length, uint16_t capacity)
{
    uint16_t crc;
    if (frame == NULL || length > capacity || capacity - length < 2)
        return length;
    crc = crc16_ccitt_update(0U, frame, length);
    frame[length++] = (uint8_t)(crc >> 8U);
    frame[length++] = (uint8_t)crc;
    return length;
}

bool nfc_felica_raw_crc_valid(const uint8_t *frame, uint16_t length)
{
    uint16_t crc;
    if (frame == NULL || length <= 2U)
        return false;
    crc = crc16_ccitt_update(0U, frame, length - 2U);
    return frame[length - 2U] == (uint8_t)(crc >> 8U) &&
           frame[length - 1U] == (uint8_t)crc;
}

#include <stdio.h>

uint32_t nfc_nfcb_raw_fwt(uint8_t fwi_adc_fo)
{
    uint8_t fwi = fwi_adc_fo >> 4U;
    return fwi < 15U ? (4096UL << fwi) : NFC_NFCB_RAW_FDT_POLL_FC;
}

static bool raw_format_bytes(char *out, size_t capacity, const uint8_t *data,
                             uint8_t data_len, size_t *used, const char *label)
{
    int written = snprintf(out, capacity, "%s", label);
    if (written < 0 || (size_t)written >= capacity)
        return false;
    *used = (size_t)written;
    for (uint8_t i = 0U; i < data_len; i++) {
        written = snprintf(out + *used, capacity - *used, "%02X ", data[i]);
        if (written < 0 || (size_t)written >= capacity - *used)
            return false;
        *used += (size_t)written;
    }
    return true;
}

bool nfc_nfca_raw_format_activation(char *out, size_t capacity,
                                    const uint8_t *uid, uint8_t uid_len,
                                    uint8_t atqa0, uint8_t atqa1, uint8_t sak)
{
    size_t used;
    int written;
    if (out == NULL || capacity == 0U || uid == NULL || uid_len == 0U || uid_len > 10U)
        return false;
    *out = '\0';
    if (!raw_format_bytes(out, capacity, uid, uid_len, &used, "UID: "))
        goto truncation;
    written = snprintf(out + used, capacity - used, " ATQA: %02X%02X SAK: %02X",
                       atqa0, atqa1, sak);
    if (written < 0 || (size_t)written >= capacity - used)
        goto truncation;
    return true;

truncation:
    *out = '\0';
    return false;
}

bool nfc_nfcb_raw_format_activation(char *out, size_t capacity, const uint8_t uid[4],
                                    uint8_t bit_rate, uint8_t fsci_pro_type,
                                    uint8_t fwi_adc_fo)
{
    size_t used;
    int written;
    if (out == NULL || capacity == 0U || uid == NULL)
        return false;
    *out = '\0';
    if (!raw_format_bytes(out, capacity, uid, 4U, &used, "UID: "))
        goto truncation;
    written = snprintf(out + used, capacity - used,
                       " BitRate: %u, Protocol: %u, Max Frame Size: %u, Fo: %u, Adc: %u, Fwi: %u",
                       bit_rate, fsci_pro_type & 0x0FU, fsci_pro_type >> 4U,
                       fwi_adc_fo & 0x03U, (fwi_adc_fo >> 2U) & 0x03U, fwi_adc_fo >> 4U);
    if (written < 0 || (size_t)written >= capacity - used)
        goto truncation;
    return true;

truncation:
    *out = '\0';
    return false;
}


bool nfc_felica_raw_format_activation(char *out, size_t capacity,
                                      const uint8_t idm[8], const uint8_t pmm[8])
{
    size_t used;
    if (out == NULL || capacity == 0U || idm == NULL || pmm == NULL)
        return false;
    *out = '\0';
    if (!raw_format_bytes(out, capacity, idm, 8U, &used, "IDm: ") ||
        !raw_format_bytes(out + used, capacity - used, pmm, 8U, &used, " PMm: "))
        goto truncation;
    return true;

truncation:
    *out = '\0';
    return false;
}
