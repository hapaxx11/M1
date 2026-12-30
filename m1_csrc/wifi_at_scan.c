/* See COPYING.txt for license details. */
/**
 * @file   wifi_at_scan.c
 * @brief  Pure-logic helpers for AT+CWLAP scan and AT+M1PMKID response parsing.
 *
 * Hardware-independent: no FreeRTOS, no HAL, no SPI.  Host-testable.
 *
 * These functions parse text responses produced by the dag T-800 ESP32 AT
 * firmware.  The calling code in m1_wifi.c is responsible for the SPI
 * transport (spi_AT_send_recv) and display.
 */

#include "wifi_at_scan.h"
#include "wifi_ap_record.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/*---------------------------------------------------------------------------*/
/* Internal helpers                                                          */
/*---------------------------------------------------------------------------*/

/** Return true if c is a valid lowercase or uppercase hex digit. */
static bool is_hex(char c)
{
    return ((c >= '0' && c <= '9') ||
            (c >= 'a' && c <= 'f') ||
            (c >= 'A' && c <= 'F'));
}

/** Convert a two-character hex string (no null required) to a byte. */
static uint8_t hex2byte(const char *s)
{
    uint8_t value = 0;
    for (uint8_t i = 0; i < 2U; i++) {
        char c = s[i];
        uint8_t nibble = c <= '9' ? (uint8_t)(c - '0') :
                         (uint8_t)((c & 0x1F) + 9);
        value = (uint8_t)((value << 4) | nibble);
    }
    return value;
}

/**
 * Parse one +CWLAP entry (text immediately after "+CWLAP:(").
 * Returns true and fills out on success; false if the entry is malformed.
 *
 * Handles hidden (empty) SSIDs, which sscanf %[^\"] cannot match because
 * the C standard requires at least one character for %[...] to succeed.
 */
static bool cwlap_parse_one(const char *p, wifi_at_ap_t *out)
{
    /* Skip ECN integer */
    while (*p && *p != ',') p++;
    if (*p != ',') return false;
    p++;  /* skip ',' after ECN */

    /* SSID: must start with '"' */
    if (*p != '"') return false;
    p++;  /* skip opening '"' */

    /* Collect SSID until closing '"' (may be empty for hidden networks) */
    const char *ssid_start = p;
    while (*p && *p != '"') p++;
    if (!*p) return false;  /* unterminated */
    size_t ssid_len = (size_t)(p - ssid_start);
    if (ssid_len >= WIFI_AT_CWLAP_SSID_MAX)
        ssid_len = WIFI_AT_CWLAP_SSID_MAX - 1;
    memcpy(out->ssid, ssid_start, ssid_len);
    out->ssid[ssid_len] = '\0';
    p++;  /* skip closing '"' */

    /* Comma between SSID and RSSI */
    if (*p != ',') return false;
    p++;

    char *end;
    long rssi = strtol(p, &end, 10);
    if (end == p || *end != ',') return false;
    p = end + 1;
    if (*p != '"') return false;
    const char *mac_start = ++p;
    while (*p && *p != '"') p++;
    if (*p != '"' || p - mac_start != 17) return false;
    char mac[18];
    memcpy(mac, mac_start, 17U);
    mac[17] = '\0';
    p++;
    if (*p != ',') return false;
    long channel = strtol(p + 1, &end, 10);
    if (end == p + 1 || rssi < INT8_MIN || rssi > INT8_MAX ||
        channel < 0 || channel > UINT8_MAX)
        return false;

    out->rssi = (int8_t)rssi;
    out->channel = (uint8_t)channel;
    return wifi_bssid_parse(mac, out->bssid);
}

/*---------------------------------------------------------------------------*/
/* Public API                                                                */
/*---------------------------------------------------------------------------*/

uint8_t wifi_at_cwlap_parse(const char *resp, wifi_at_ap_t *out, uint8_t max_out)
{
    if (!resp || !out || max_out == 0) return 0;

    uint8_t count = 0;
    const char *p = resp;

    while (count < max_out) {
        /* Locate the next "+CWLAP:(" marker */
        p = strstr(p, "+CWLAP:(");
        if (!p) break;
        p += 8;  /* skip "+CWLAP:(" */

        if (cwlap_parse_one(p, &out[count]))
            count++;

        /* Advance to the end of the current entry line; each +CWLAP entry is
         * line-oriented, so this is safe even when the SSID contains ')'. */
        const char *end = strchr(p, '\n');
        if (!end) break;
        p = end + 1;
    }

    return count;
}

void wifi_at_format_bssid(const uint8_t bssid[6], char *dst)
{
    snprintf(dst, 18, "%02x:%02x:%02x:%02x:%02x:%02x",
             bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5]);
}

bool wifi_at_pmkid_parse(const char *resp,
                          uint8_t bssid_out[6], uint8_t pmkid_out[16])
{
    if (!resp || !bssid_out || !pmkid_out) return false;

    /* Reject explicit error responses before searching for success prefix */
    if (strstr(resp, "+M1PMKID:ERR:") || strstr(resp, "ERROR")) return false;

    /* Find "+M1PMKID:" prefix */
    const char *p = strstr(resp, "+M1PMKID:");
    if (!p) return false;
    p += 9;  /* skip "+M1PMKID:" */

    if (strlen(p) < 50U || p[17] != ',') return false;
    char mac[18];
    memcpy(mac, p, 17U);
    mac[17] = '\0';
    if (!wifi_bssid_parse(mac, bssid_out)) return false;
    const char *hex32 = p + 18;
    for (uint8_t i = 0; i < 32U; i++) {
        if (!is_hex(hex32[i])) return false;
    }
    if (hex32[32] != '\0' && hex32[32] != '\r' && hex32[32] != '\n' &&
        hex32[32] != ' ' && hex32[32] != '\t')
        return false;

    /* Fill PMKID (16 bytes from 32 hex chars) */
    for (int i = 0; i < 16; i++)
        pmkid_out[i] = hex2byte(&hex32[i * 2]);

    return true;
}
