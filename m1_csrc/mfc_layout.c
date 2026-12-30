/* See COPYING.txt for license details. */

/**
 * @file   mfc_layout.c
 * @brief  Pure-logic Mifare Classic sector/block layout helpers.
 *
 * Extracted from nfc_poller.c (Phase B blocker removal).
 * Zero HAL/RTOS/crypto deps — fully testable on the host.
 */

#include "mfc_layout.h"
#include <string.h>

static const char s_hex_digits[] = "0123456789ABCDEF";

const char *mfc_type_name(uint16_t total_sectors)
{
    switch (total_sectors) {
    case 5: return "MINI";
    case 32: return "2K";
    case 40: return "4K";
    default: return "1K";
    }
}

bool mfc_key_cache_path(const uint8_t *uid, uint8_t uid_len,
                        char *out, size_t out_size)
{
    static const char prefix[] = "0:/NFC/.cache/";
    static const char suffix[] = ".keys";
    if (!uid || !out || uid_len == 0 || uid_len > 10U) return false;
    size_t prefix_len = sizeof(prefix) - 1U;
    size_t needed = prefix_len + (size_t)uid_len * 2U + sizeof(suffix);
    if (out_size < needed) return false;

    memcpy(out, prefix, prefix_len);
    for (uint8_t i = 0; i < uid_len; i++) {
        out[prefix_len + i * 2U] = s_hex_digits[uid[i] >> 4];
        out[prefix_len + i * 2U + 1U] = s_hex_digits[uid[i] & 0x0FU];
    }
    memcpy(out + prefix_len + (size_t)uid_len * 2U, suffix, sizeof(suffix));
    return true;
}

/* =========================================================================
 * mfc_layout_from_sak  (was static mfc_get_layout_from_sak in nfc_poller.c)
 * =========================================================================*/

mfc_layout_t mfc_layout_from_sak(uint8_t sak)
{
    mfc_layout_t lay;

    switch (sak) {
    case 0x09: /* Mini */
        lay.total_sectors = 5;
        lay.total_blocks  = 20;
        break;
    case 0x01: /* Classic 1K TNP3xxx */
    case 0x08: /* Classic 1K */
    case 0x28: /* Classic EV1 1K */
        lay.total_sectors = 16;
        lay.total_blocks  = 64;
        break;
    case 0x10: /* Plus 2K SL2 */
    case 0x19: /* Classic 2K */
        lay.total_sectors = 32;
        lay.total_blocks  = 128;
        break;
    case 0x11: /* Plus 4K SL2 */
    case 0x18: /* Classic 4K */
    case 0x38: /* Classic EV1 4K */
        lay.total_sectors = 40;
        lay.total_blocks  = 256;
        break;
    default:
        /* Fallback to 1K layout */
        lay.total_sectors = 16;
        lay.total_blocks  = 64;
        break;
    }
    return lay;
}

/* =========================================================================
 * mfc_sector_first_block  (was static mfc_sector_to_first_block)
 * =========================================================================*/

uint16_t mfc_sector_first_block(uint16_t sector)
{
    if (sector < 32)
        return (uint16_t)(sector * 4);
    else
        return (uint16_t)(128 + (sector - 32) * 16);
}

/* =========================================================================
 * mfc_sector_block_count
 * =========================================================================*/

uint16_t mfc_sector_block_count(uint16_t sector, uint16_t total_sectors)
{
    /* Sectors < 32 always have 4 blocks.
     * Sectors 32+ on 4K cards (total_sectors > 32) have 16 blocks. */
    if (sector < 32 || total_sectors <= 32)
        return 4;
    return 16;
}

/* =========================================================================
 * mfc_uid4_from_nfcid  (extracted from m1_read_mifareclassic)
 * =========================================================================*/

void mfc_uid4_from_nfcid(const uint8_t *nfcid, uint8_t nfcid_len,
                          uint8_t uid4_out[4])
{
    if (!nfcid || !uid4_out) {
        if (uid4_out) memset(uid4_out, 0, 4);
        return;
    }

    if (nfcid_len >= 7) {
        /* 7-byte UID: use bytes 3..6 (second cascade level) */
        memcpy(uid4_out, &nfcid[3], 4);
    } else if (nfcid_len >= 4) {
        memcpy(uid4_out, nfcid, 4);
    } else {
        memset(uid4_out, 0, 4);
        if (nfcid_len > 0) memcpy(uid4_out, nfcid, nfcid_len);
    }
}

void mfc_generate_dump(uint8_t *dump, uint16_t total_blocks,
                       const uint8_t *uid, uint8_t uid_len, uint8_t sak,
                       uint8_t atqa0, uint8_t atqa1)
{
    if (!dump || !uid || total_blocks == 0U || uid_len < 4U || uid_len > 10U) return;
    memset(dump, 0, (size_t)total_blocks * MFC_BLOCK_SIZE);

    memcpy(dump, uid, uid_len);
    uint8_t offset = uid_len == 7U ? 7U : uid_len + 1U;
    if (offset + 3U < MFC_BLOCK_SIZE) {
        dump[offset] = sak;
        dump[offset + 1U] = atqa0;
        dump[offset + 2U] = atqa1;
        memset(dump + offset + 3U, 0xFF, MFC_BLOCK_SIZE - offset - 3U);
    }

    for (uint16_t block = 1U; block < total_blocks; block++) {
        bool trailer = block < 128U ? (block & 3U) == 3U : (block & 15U) == 15U;
        if (!trailer) continue;
        uint8_t *data = dump + (size_t)block * MFC_BLOCK_SIZE;
        memset(data, 0xFF, MFC_KEY_BYTES);
        data[6] = 0xFF;
        data[7] = 0x07;
        data[8] = 0x80;
        data[9] = 0x69;
        memset(data + 10, 0xFF, MFC_KEY_BYTES);
    }
}

/* =========================================================================
 * mfc_parse_key_line  (extracted from mfc_key_iter_next in nfc_poller.c)
 * =========================================================================*/

static int s_hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

bool mfc_parse_key_line(const char *line, uint8_t key_out[MFC_KEY_BYTES])
{
    if (!line || !key_out) return false;

    const char *p = line;

    /* Skip leading whitespace */
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;

    /* Empty line or comment */
    if (*p == '\0' || *p == '#') return false;

    /* Parse exactly MFC_KEY_BYTES * 2 = 12 hex digits */
    uint8_t key[MFC_KEY_BYTES];
    for (int i = 0; i < MFC_KEY_BYTES; i++) {
        while (*p == ' ' || *p == '\t') p++;
        int hi = s_hex_nibble(*p++);
        if (hi < 0) return false;
        int lo = s_hex_nibble(*p++);
        if (lo < 0) return false;
        key[i] = (uint8_t)((hi << 4) | lo);
    }

    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '\0') return false;

    memcpy(key_out, key, MFC_KEY_BYTES);
    return true;
}

bool mfc_key_cache_parse_record(const char *line, uint8_t *sector, bool *key_b,
                                uint8_t key_out[MFC_KEY_BYTES])
{
    if (!line || !sector || !key_b || !key_out ||
        strncmp(line, "Key ", 4U) != 0 || (line[4] != 'A' && line[4] != 'B') ||
        strncmp(line + 5, " sector ", 8U) != 0)
        return false;

    const char *p = line + 13;
    if (*p < '0' || *p > '9') return false;
    uint16_t parsed_sector = 0;
    do {
        if (parsed_sector >= MFC_KEY_CACHE_SECTORS) return false;
        parsed_sector = (uint16_t)(parsed_sector * 10U + (uint8_t)(*p - '0'));
        p++;
    } while (*p >= '0' && *p <= '9');
    if (*p != ':' || parsed_sector >= MFC_KEY_CACHE_SECTORS) return false;

    uint8_t parsed_key[MFC_KEY_BYTES];
    if (!mfc_parse_key_line(p + 1, parsed_key)) return false;
    *sector = parsed_sector;
    *key_b = line[4] == 'B';
    memcpy(key_out, parsed_key, MFC_KEY_BYTES);
    return true;
}

void mfc_format_key_line(const uint8_t key[MFC_KEY_BYTES],
                         char text[MFC_KEY_BYTES * 2U + 1U])
{
    if (!text) return;
    if (!key) {
        text[0] = '\0';
        return;
    }
    for (size_t i = 0; i < MFC_KEY_BYTES; i++) {
        text[i * 2U] = s_hex_digits[key[i] >> 4];
        text[i * 2U + 1U] = s_hex_digits[key[i] & 0x0FU];
    }
    text[MFC_KEY_BYTES * 2U] = '\0';
}
