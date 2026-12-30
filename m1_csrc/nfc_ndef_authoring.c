/* See COPYING.txt for license details. */

#include "nfc_ndef_authoring.h"

#include <stdbool.h>
#include <string.h>

#include "nfc_ndef_encode.h"

bool nfc_ndef_authoring_fits_capacity(
    size_t ndef_size,
    const uint8_t capability_container[4])
{
    if (ndef_size == 0u || !capability_container ||
        capability_container[0] != 0xE1u ||
        (capability_container[1] & 0xF0u) != 0x10u ||
        capability_container[2] == 0u)
        return false;

    size_t user_pages = (size_t)capability_container[2] * 2u;
    return ndef_pages_needed(ndef_size) <= user_pages;
}

bool nfc_ndef_t4t_write_capacity(
    const uint8_t *cc, size_t cc_size, size_t ndef_size)
{
    if (!cc || cc_size < 15U || ndef_size == 0) return false;
    size_t cc_len = ((size_t)cc[0] << 8) | cc[1];
    size_t maximum = ((size_t)cc[11] << 8) | cc[12];
    return cc_len >= 15U && cc_len <= cc_size && cc[2] != 0 &&
           cc[7] == 0x04U && cc[8] == 0x06U && cc[9] == 0xE1U && cc[10] == 0x04U &&
           cc[14] == 0x00U && ndef_size <= maximum;
}

size_t nfc_ndef_authoring_encode(
    nfc_ndef_authoring_type_t type,
    const char *value,
    const char *secondary_value,
    uint8_t *out,
    size_t out_size)
{
    if (!value || !out || out_size == 0 || value[0] == '\0')
        return 0;

    switch (type) {
        case NFC_NDEF_AUTHOR_URI:
            return ndef_encode_uri_auto(out, out_size, value);
        case NFC_NDEF_AUTHOR_TEXT:
            return ndef_encode_text(out, out_size, "en", value);
        case NFC_NDEF_AUTHOR_PHONE:
            return ndef_encode_phone(out, out_size, value);
        case NFC_NDEF_AUTHOR_WIFI:
            if (secondary_value && secondary_value[0] != '\0')
                return ndef_encode_wifi(out, out_size, value, secondary_value, true);
            return ndef_encode_wifi(out, out_size, value, NULL, false);
        default:
            return 0;
    }
}

static int nfc_ndef_hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + c - 'a';
    if (c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

bool nfc_ndef_key_parse(const char *text, nfc_ndef_key_t *key)
{
    if (!text || !key) return false;
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') text++;
    if (*text == '\0' || *text == '#') return false;

    nfc_ndef_key_t parsed = {0};
    uint8_t count = 0;
    while (count < 16) {
        while (*text == ' ' || *text == '\t') text++;
        if (*text == '\0' || *text == '\r' || *text == '\n') break;
        if (text[1] == '\0') return false;
        int high = nfc_ndef_hex_nibble(text[0]);
        int low = nfc_ndef_hex_nibble(text[1]);
        if (high < 0 || low < 0) return false;
        parsed.data.ulc[count++] = (uint8_t)((high << 4) | low);
        text += 2;
    }
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') text++;
    if (*text != '\0' || (count != 4 && count != 16)) return false;

    parsed.type = count == 4 ? NFC_NDEF_KEY_NTAG_PWD : NFC_NDEF_KEY_ULC_3DES;
    *key = parsed;
    return true;
}
