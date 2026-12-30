/* See COPYING.txt for license details. */

/**
 * @file  nfc_poller_helpers.h
 * @brief Pure-logic helpers extracted from nfc_poller.c.
 *
 * This module contains hardware-independent helper functions that can
 * be compiled and tested on the host without HAL/RTOS/RFAL dependencies.
 */

#ifndef NFC_POLLER_HELPERS_H_
#define NFC_POLLER_HELPERS_H_

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/**
 * @brief Check whether a SAK byte indicates a MIFARE Classic variant.
 *
 * Covers Classic 1K/4K, Mini, Plus SL2, and Classic EV1.
 *
 * @param  sak  SAK byte from NFC-A anticollision
 * @retval true  SAK matches a known Classic variant
 * @retval false SAK does not match
 */
bool mfc_is_classic_sak(uint8_t sak);
static inline bool nfc_copy_bounded(uint8_t *destination, uint16_t capacity,
                                    const uint8_t *source, uint16_t length)
{
    if (!destination || !source || length > capacity)
        return false;
    memcpy(destination, source, length);
    return true;
}

typedef struct {
    uint16_t block_count;
    uint8_t block_size;
    uint8_t flags;
    uint8_t dsfid;
    uint8_t afi;
    uint8_t ic_ref;
} nfcv_memory_info_t;

bool nfcv_parse_system_information(const uint8_t *response, uint16_t length,
                                   nfcv_memory_info_t *out);
bool nfcv_parse_security_status(const uint8_t *response, uint16_t length,
                                uint8_t expected_count, uint8_t *out);

typedef struct {
    const uint8_t *value;
    uint16_t value_len;
    uint16_t tag;
    bool constructed;
} nfc_emv_tlv_t;

bool nfc_emv_tlv_next(const uint8_t *data, uint16_t length, uint16_t *offset,
                      nfc_emv_tlv_t *out);
bool nfc_emv_track2_parse(const uint8_t *data, uint16_t length,
                          uint8_t pan[10], uint8_t *pan_len,
                          uint8_t *expiration_year, uint8_t *expiration_month);
bool nfc_emv_prepare_pdol(const uint8_t *pdol, uint16_t pdol_len,
                          uint8_t *out, uint16_t capacity, uint16_t *out_len);
bool nfc_emv_build_gpo(const uint8_t *pdol, uint16_t pdol_len,
                       uint8_t *apdu, uint16_t capacity, uint16_t *apdu_len);

#define NFC_EMV_AID_MAX 16U
#define NFC_EMV_PAN_MAX 10U
#define NFC_EMV_TEXT_MAX 16U
#define NFC_EMV_CARDHOLDER_MAX 24U
#define NFC_EMV_DATA_MAX 255U
#define NFC_EMV_LOG_FORMAT_MAX 50U
#define NFC_EMV_TRANSACTION_MAX 16U

typedef struct {
    uint64_t amount;
    uint32_t date;
    uint32_t time;
    uint16_t atc;
    uint16_t country;
    uint16_t currency;
    uint8_t fields;
} nfc_emv_transaction_t;

typedef enum {
    NFC_EMV_TRANSACTION_ATC = 1U << 0,
    NFC_EMV_TRANSACTION_AMOUNT = 1U << 1,
    NFC_EMV_TRANSACTION_COUNTRY = 1U << 2,
    NFC_EMV_TRANSACTION_CURRENCY = 1U << 3,
    NFC_EMV_TRANSACTION_DATE = 1U << 4,
    NFC_EMV_TRANSACTION_TIME = 1U << 5,
} nfc_emv_transaction_field_t;

typedef enum {
    NFC_EMV_FIELD_AID = 1UL << 0,
    NFC_EMV_FIELD_LABEL = 1UL << 1,
    NFC_EMV_FIELD_NAME = 1UL << 2,
    NFC_EMV_FIELD_PAN = 1UL << 3,
    NFC_EMV_FIELD_EXPIRATION = 1UL << 4,
    NFC_EMV_FIELD_EFFECTIVE = 1UL << 5,
    NFC_EMV_FIELD_AIP = 1UL << 6,
    NFC_EMV_FIELD_AFL = 1UL << 7,
    NFC_EMV_FIELD_PDOL = 1UL << 8,
    NFC_EMV_FIELD_COUNTRY = 1UL << 9,
    NFC_EMV_FIELD_CURRENCY = 1UL << 10,
    NFC_EMV_FIELD_PRIORITY = 1UL << 11,
    NFC_EMV_FIELD_CARDHOLDER = 1UL << 12,
    NFC_EMV_FIELD_LOG_ENTRY = 1UL << 13,
    NFC_EMV_FIELD_LOG_FORMAT = 1UL << 14,
    NFC_EMV_FIELD_PIN_COUNTER = 1UL << 15,
    NFC_EMV_FIELD_ATC = 1UL << 16,
    NFC_EMV_FIELD_LAST_ONLINE_ATC = 1UL << 17,
} nfc_emv_field_t;

typedef struct {
    uint8_t aid[NFC_EMV_AID_MAX];
    uint8_t pan[NFC_EMV_PAN_MAX];
    uint8_t application_interchange_profile[2];
    uint8_t pdol[NFC_EMV_DATA_MAX];
    uint8_t afl[NFC_EMV_DATA_MAX];
    uint8_t log_format[NFC_EMV_LOG_FORMAT_MAX];
    nfc_emv_transaction_t transactions[NFC_EMV_TRANSACTION_MAX];
    char application_label[NFC_EMV_TEXT_MAX + 1U];
    char application_name[NFC_EMV_TEXT_MAX + 1U];
    char cardholder_name[NFC_EMV_CARDHOLDER_MAX + 1U];
    uint32_t present;
    uint16_t pdol_len;
    uint16_t afl_len;
    uint16_t country_code;
    uint16_t currency_code;
    uint16_t transaction_counter;
    uint16_t last_online_atc;
    uint8_t aid_len;
    uint8_t pan_len;
    uint8_t expiration_year;
    uint8_t expiration_month;
    uint8_t expiration_day;
    uint8_t effective_year;
    uint8_t effective_month;
    uint8_t effective_day;
    uint8_t priority;
    uint8_t log_sfi;
    uint8_t log_records;
    uint8_t log_format_len;
    uint8_t pin_try_counter;
    uint8_t transaction_count;
} nfc_emv_application_t;

bool nfc_emv_response_parse(const uint8_t *response, uint16_t length,
                            nfc_emv_application_t *app);
bool nfc_emv_format_pan(const uint8_t *pan, uint8_t pan_len,
                        char *out, size_t capacity);
bool nfc_emv_log_decode(const uint8_t *data, uint16_t data_len,
                        const uint8_t *format, uint16_t format_len,
                        nfc_emv_transaction_t *transaction);

#endif /* NFC_POLLER_HELPERS_H_ */
