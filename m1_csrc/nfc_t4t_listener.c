/* See COPYING.txt for license details. */

#include "nfc_t4t_listener.h"

#include <string.h>

static const uint8_t nfc_t4t_aid[] = {0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01};
static const uint8_t nfc_t4t_cc[] = {
    0x00, 0x0F, 0x20, 0x00, 0xFA, 0x00, 0x01,
    0x04, 0x06, 0xE1, 0x04, 0x00, 0xF0, 0x00, 0x00,
};

static uint16_t t4t_status(uint8_t *response, uint16_t size, uint8_t sw1, uint8_t sw2)
{
    if (!response || size < 2U) return 0;
    response[0] = sw1;
    response[1] = sw2;
    return 2;
}

void nfc_t4t_listener_init(nfc_t4t_listener_t *listener, uint8_t *ndef,
                           uint16_t ndef_len, uint16_t ndef_capacity)
{
    if (!listener) return;
    listener->ndef = ndef;
    listener->ndef_len = ndef_len <= ndef_capacity ? ndef_len : ndef_capacity;
    listener->ndef_capacity = ndef_capacity;
    listener->selected = NFC_T4T_FILE_NONE;
}

void nfc_t4t_listener_reset(nfc_t4t_listener_t *listener)
{
    if (listener) listener->selected = NFC_T4T_FILE_NONE;
}

static uint16_t t4t_read(nfc_t4t_listener_t *listener, uint16_t offset,
                         uint16_t requested, uint8_t *response, uint16_t size)
{
    uint16_t available = 0;
    if (listener->selected == NFC_T4T_FILE_CC) {
        available = sizeof(nfc_t4t_cc);
    } else if (listener->selected == NFC_T4T_FILE_NDEF) {
        available = listener->ndef_len + 2U;
    } else {
        return t4t_status(response, size, 0x6A, 0x82);
    }
    if (offset >= available) return t4t_status(response, size, 0x6B, 0x00);
    uint16_t length = available - offset;
    if (requested != 0 && requested < length) length = requested;
    if (length > size - 2U) length = size - 2U;

    if (listener->selected == NFC_T4T_FILE_CC) {
        memcpy(response, nfc_t4t_cc + offset, length);
    } else {
        uint16_t nlen = listener->ndef_len;
        for (uint16_t i = 0; i < length; i++) {
            uint16_t source = offset + i;
            response[i] = source == 0 ? (uint8_t)(nlen >> 8) :
                          source == 1 ? (uint8_t)nlen : listener->ndef[source - 2U];
        }
    }
    response[length] = 0x90;
    response[length + 1U] = 0x00;
    return length + 2U;
}

uint16_t nfc_t4t_listener_handle(nfc_t4t_listener_t *listener,
                                 const uint8_t *apdu, uint16_t apdu_len,
                                 uint8_t *response, uint16_t response_size)
{
    if (!listener || !apdu || apdu_len < 4U || !response || response_size < 2U)
        return 0;
    if (apdu[0] != 0x00) return t4t_status(response, response_size, 0x6E, 0x00);

    if (apdu[1] == 0xA4 && apdu_len >= 5U) {
        uint16_t lc = apdu[4];
        if (apdu_len < 5U + lc) return t4t_status(response, response_size, 0x67, 0x00);
        if (apdu[2] == 0x04 && lc == sizeof(nfc_t4t_aid) &&
            memcmp(&apdu[5], nfc_t4t_aid, sizeof(nfc_t4t_aid)) == 0) {
            nfc_t4t_listener_reset(listener);
            return t4t_status(response, response_size, 0x90, 0x00);
        }
        if (apdu[2] == 0x00 && lc == 2U) {
            uint16_t file = ((uint16_t)apdu[5] << 8) | apdu[6];
            if (file == 0xE103U || file == 0xE104U) {
                listener->selected = file == 0xE103U ? NFC_T4T_FILE_CC : NFC_T4T_FILE_NDEF;
                return t4t_status(response, response_size, 0x90, 0x00);
            }
        }
        return t4t_status(response, response_size, 0x6A, 0x82);
    }

    if (apdu[1] == 0xB0 && apdu_len >= 5U) {
        uint16_t offset = ((uint16_t)apdu[2] << 8) | apdu[3];
        return t4t_read(listener, offset, apdu[4], response, response_size);
    }

    if (apdu[1] == 0xD6 && apdu_len >= 5U) {
        uint16_t offset = ((uint16_t)apdu[2] << 8) | apdu[3];
        uint16_t length = apdu[4];
        if (apdu_len != 5U + length) return t4t_status(response, response_size, 0x67, 0x00);
        if (listener->selected != NFC_T4T_FILE_NDEF)
            return t4t_status(response, response_size, 0x6A, 0x82);
        if (offset < 2U) return t4t_status(response, response_size, 0x6B, 0x00);
        uint32_t end = (uint32_t)(offset - 2U) + length;
        if (end > listener->ndef_capacity)
            return t4t_status(response, response_size, 0x6A, 0x84);
        if (length > 0 && !listener->ndef)
            return t4t_status(response, response_size, 0x6A, 0x84);
        if (length > 0) memcpy(listener->ndef + offset - 2U, &apdu[5], length);
        if (end > listener->ndef_len) listener->ndef_len = (uint16_t)end;
        return t4t_status(response, response_size, 0x90, 0x00);
    }

    return t4t_status(response, response_size, 0x6D, 0x00);
}
