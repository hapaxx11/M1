/* See COPYING.txt for license details. */

#ifndef NFC_MOSGORTRANS_H_
#define NFC_MOSGORTRANS_H_

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
} nfc_mosgortrans_datetime_t;

typedef struct {
    nfc_mosgortrans_datetime_t use_before;
    nfc_mosgortrans_datetime_t valid_from;
    nfc_mosgortrans_datetime_t valid_to;
    nfc_mosgortrans_datetime_t trip;
    nfc_mosgortrans_datetime_t transfer;
    nfc_mosgortrans_datetime_t metro_trip;
    uint32_t number;
    uint32_t remaining_funds;
    uint16_t layout;
    uint16_t remaining_trips;
    uint16_t total_trips;
    uint16_t validator;
    uint8_t transport;
    uint8_t fare;
    bool valid;
} nfc_mosgortrans_record_t;

bool nfc_mosgortrans_parse(const uint8_t block[32], nfc_mosgortrans_record_t *out);

#endif
