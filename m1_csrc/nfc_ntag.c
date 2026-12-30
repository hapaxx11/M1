/* See COPYING.txt for license details. */

/**
 * @file   nfc_ntag.c
 * @brief  Pure-logic NTAG / Ultralight helpers.
 *
 * Extracted from nfc_poller.c (Phase B remaining extraction).
 * Zero HAL/RTOS/FatFS deps — fully testable on the host.
 */

#include "nfc_ntag.h"
#include "sha1_oneblock.h"
#include <stdio.h>
#include <string.h>

/* =========================================================================
 * ntag_page_count_from_size  (was inline in LogParsedNtagVersion)
 * =========================================================================*/

uint16_t ntag_page_count_from_size(uint8_t size_byte)
{
    switch (size_byte) {
    case 0x0F: return 45U;   /* NTAG213 — 144 B user memory */
    case 0x11: return 135U;  /* NTAG215 — 504 B user memory */
    case 0x13: return 231U;  /* NTAG216 — 888 B user memory */
    default:   return 0U;
    }
}

uint16_t ntag_legacy_page_count(bool page_41_read)
{
    return page_41_read ? 42U : 16U;
}

bool ntag_capture_password(uint8_t *dump, size_t dump_size, uint16_t page_count,
                           bool i2c, const uint8_t password[4], const uint8_t pack[2],
                           uint8_t *valid_bits, size_t valid_bits_size)
{
    bool supported = i2c ? (page_count == 236U || page_count == 492U) :
        (page_count == 20U || page_count == 41U || page_count == 45U ||
         page_count == 135U || page_count == 231U);
    if (!supported || !dump || !password || !pack || !valid_bits || page_count < 4U)
        return false;
    uint16_t config_page = i2c ? 227U : page_count - 4U;
    uint16_t password_page = config_page + 2U;
    uint16_t pack_page = password_page + 1U;
    size_t password_offset = (size_t)password_page * 4U;
    size_t pack_offset = (size_t)pack_page * 4U;
    if (pack_page >= page_count || pack_offset + 4U > dump_size ||
        (pack_page >> 3U) >= valid_bits_size)
        return false;
    memcpy(dump + password_offset, password, 4U);
    memcpy(dump + pack_offset, pack, 2U);
    valid_bits[password_page >> 3U] |= (uint8_t)(1U << (password_page & 7U));
    valid_bits[pack_page >> 3U] |= (uint8_t)(1U << (pack_page & 7U));
    return true;
}

bool ntag203_apply_defaults(uint8_t *dump, size_t dump_size)
{
    if (!dump || dump_size < 42U * 4U) return false;
    dump[2U * 4U + 1U] = 0x48U;
    dump[3U * 4U] = 0xE1U;
    dump[3U * 4U + 1U] = 0x10U;
    dump[3U * 4U + 2U] = 0x12U;
    dump[3U * 4U + 3U] = 0x00U;
    return true;
}

bool mf_ultralight_apply_defaults(uint8_t *dump, size_t dump_size)
{
    if (!dump || dump_size < 16U * 4U) return false;
    memset(dump + 4U * 4U, 0xFF, 4U);
    return true;
}

bool mf_ultralight_ev1_apply_defaults(uint8_t *dump, size_t dump_size,
                                      uint16_t pages, bool high_capacitance,
                                      uint8_t version[8])
{
    if (!dump || !version || (pages != 20U && pages != 41U) ||
        dump_size < (size_t)pages * 4U) return false;
    uint16_t config = pages - 4U;
    dump[config * 4U] = high_capacitance ? 0x04U : 0x00U;
    dump[config * 4U + 3U] = 0xFFU;
    dump[(config + 1U) * 4U + 1U] = 0x05U;
    memset(dump + (config + 2U) * 4U, 0xFF, 4U);
    if (pages > 20U) dump[(config - 1U) * 4U + 3U] = 0xBDU;
    const uint8_t base[8] = {0x00, 0x04, 0x03, 0x00, 0x01, 0x01, 0x0B, 0x03};
    memcpy(version, base, sizeof(base));
    version[5] = high_capacitance ? 0x02U : 0x01U;
    if (pages == 41U) version[6] = 0x0EU;
    return true;
}

bool ntag_i2c_apply_defaults(uint8_t *dump, size_t dump_size,
                             uint16_t pages, bool plus, uint8_t version[8])
{
    bool valid_pages = plus ? (pages == 236U || pages == 492U) :
                              (pages == 231U || pages == 485U);
    if (!dump || !version || !valid_pages || dump_size < (size_t)pages * 4U) return false;

    dump[1U * 4U + 3U] = 0x00U;
    dump[2U * 4U] = 0x44U;
    dump[2U * 4U + 1U] = 0x00U;
    const uint8_t base_version[8] = {0x00, 0x04, 0x04, 0x05, 0x02, 0x01, 0x13, 0x03};
    memcpy(version, base_version, sizeof(base_version));
    if (plus) version[5] = 0x02U;
    if (pages == 485U || pages == 492U) version[6] = 0x15U;

    uint16_t config_page = plus ? 232U : (pages == 231U ? 227U : 481U);
    static const uint8_t registers[8] = {0x01, 0x00, 0xF8, 0x48, 0x08, 0x01, 0x00, 0x00};
    memcpy(dump + (size_t)config_page * 4U, registers, sizeof(registers));
    memcpy(dump + (size_t)(config_page + 2U) * 4U, registers, sizeof(registers));
    if (plus) {
        dump[227U * 4U + 3U] = 0xFFU;
        memset(dump + 229U * 4U, 0xFF, 4U);
    } else {
        static const uint8_t ndef[7] = {0xE1, 0x10, 0x00, 0x00, 0x03, 0x00, 0xFE};
        memcpy(dump + 3U * 4U, ndef, sizeof(ndef));
        dump[3U * 4U + 2U] = pages == 231U ? 0x6DU : 0xEAU;
    }
    return true;
}

bool ntag_i2c_model(uint16_t page_count, const uint8_t version[8])
{
    if (!version || version[1] != 0x04U || version[2] != 0x04U || version[3] != 0x05U)
        return false;
    if (version[5] == 0x01U) return page_count == 231U || page_count == 485U;
    return version[5] == 0x02U && (page_count == 236U || page_count == 492U);
}

uint16_t ntag_i2c_version_page_count(const uint8_t *version, uint16_t length)
{
    if (!version || length < 8U || version[1] != 0x04U || version[2] != 0x04U ||
        version[3] != 0x05U || version[4] != 0x02U)
        return 0U;
    if (version[6] == 0x13U)
        return version[5] == 1U ? 231U : version[5] == 2U ? 236U : 0U;
    if (version[6] == 0x15U)
        return version[5] == 1U ? 485U : version[5] == 2U ? 492U : 0U;
    return 0U;
}

bool ntag_i2c_poller_page(uint16_t page_count, uint16_t linear,
                          uint8_t *sector, uint8_t *page)
{
    if (!sector || !page) return false;
    *sector = 0U;
    *page = (uint8_t)linear;
    if (page_count == 231U) {
        if (linear <= 226U) return true;
        if (linear <= 228U) {
            *page = (uint8_t)(linear + 5U);
            return true;
        }
        if (linear <= 230U) {
            *sector = 3U;
            *page = (uint8_t)(linear + 19U);
            return true;
        }
    } else if (page_count == 485U) {
        if (linear <= 255U) return true;
        *sector = 1U;
        if (linear <= 480U) {
            *page = (uint8_t)(linear - 256U);
            return true;
        }
        if (linear <= 482U) {
            *page = (uint8_t)(linear - 249U);
            return true;
        }
        if (linear <= 484U) {
            *sector = 3U;
            *page = (uint8_t)(linear - 235U);
            return true;
        }
    } else if (page_count == 236U || page_count == 492U) {
        if (linear <= 233U) return true;
        if (linear <= 235U) {
            *page = (uint8_t)(linear + 2U);
            return true;
        }
        if (page_count == 492U && linear <= 491U) {
            *sector = 1U;
            *page = (uint8_t)(linear - 236U);
            return true;
        }
    }
    return false;
}

uint16_t ntag_i2c_page(uint16_t page_count, uint8_t sector, uint16_t page)
{
    if (sector == 0U) {
        if (page_count == 236U || page_count == 492U) {
            if (page <= 0xE9U) return page;
            if (page == 0xECU || page == 0xEDU) return page - 2U;
        } else if (page_count == 231U) {
            if (page <= 0xE2U || page == 0xE8U || page == 0xE9U) return page;
        } else if (page_count == 485U && page <= 0xFFU) {
            return page;
        }
    } else if (sector == 1U) {
        if (page_count == 492U && page <= 0xFFU) return page + 236U;
        if (page_count == 485U && (page <= 0xE0U || page == 0xE8U || page == 0xE9U))
            return page + 256U;
    } else if (sector == 3U && (page == 0xF8U || page == 0xF9U)) {
        if (page_count == 236U || page_count == 492U) return page - 14U;
        if (page_count == 231U) return 227U + page - 0xF8U;
        if (page_count == 485U) return 481U + page - 0xF8U;
    }
    return UINT16_MAX;
}

ntag_sector_response_t ntag_sector_select_step(ntag_sector_state_t *state, bool supported,
                                               const uint8_t *cmd, uint16_t cmd_len)
{
    if (!state) return NTAG_SECTOR_NAK;
    if (state->select_pending) {
        state->select_pending = false;
        if (!cmd || cmd_len != 4U || cmd[0] == 0xFFU) return NTAG_SECTOR_NAK;
        state->sector = cmd[0];
        return NTAG_SECTOR_SILENT;
    }
    if (!cmd || cmd_len == 0U || cmd[0] != 0xC2U) return NTAG_SECTOR_NOT_HANDLED;
    if (!supported || cmd_len != 2U || cmd[1] != 0xFFU) return NTAG_SECTOR_NAK;
    state->select_pending = true;
    return NTAG_SECTOR_ACK;
}

bool ntag4xx_version_valid(const uint8_t *data, size_t length)
{
    return data && (length == 28U || length == 29U) && (data[1] & 0x0FU) == 0x04U;
}

const char *ntag4xx_type_name(const uint8_t *data, size_t length)
{
    if (!ntag4xx_version_valid(data, length)) return NULL;
    if (data[3] == 0x10U) return "NTAG413 DNA";
    if (data[3] == 0x30U)
        return (data[2] & 0x08U) ? "NTAG424 DNA TagTamper" : "NTAG424 DNA";
    return "NTAG4xx";
}

uint16_t ntag_dump_offset_after_read(uint16_t page_count, uint16_t next_page)
{
    if (next_page > page_count) next_page = page_count;
    return (uint16_t)(next_page * 4U);
}

bool ntag_page_is_password(uint16_t page_count, uint16_t page)
{
    if (page_count == 48U)
        return page >= 44U && page < 48U;
    return page_count >= 45U && page >= (uint16_t)(page_count - 2U) && page < page_count;
}

uint16_t nfc_t2t_restore_page(uint16_t page_count, uint16_t index)
{
    if (page_count == 48U) {
        if (index < 38U) return 4U + index;
        if (index < 42U) return 44U + (index - 38U);
        if (index < 44U) return 42U + (index - 42U);
        return UINT16_MAX;
    }
    if (page_count == 45U || page_count == 135U || page_count == 231U) {
        uint16_t config_page = page_count - 4U;
        uint16_t data_count = config_page - 4U;
        if (index < data_count) return 4U + index;
        if (index < data_count + 2U) return config_page + (index - data_count);
        return UINT16_MAX;
    }
    if (page_count < 5U || index >= page_count - 4U) return UINT16_MAX;
    return 4U + index;
}

uint16_t ntag_i2c_restore_page(uint16_t page_count, uint16_t index)
{
    if (page_count != 231U && page_count != 485U &&
        page_count != 236U && page_count != 492U)
        return UINT16_MAX;
    uint16_t config_page = page_count == 485U ? 481U : 227U;
    uint16_t data_count = config_page - 4U;
    if (index < data_count) return 4U + index;
    index -= data_count;
    if (page_count == 492U) {
        if (index < 256U) return 236U + index;
        index -= 256U;
    }
    return index < 2U ? config_page + index : UINT16_MAX;
}

bool nfc_t2t_restore_data_valid(uint16_t page_count, uint16_t page,
                                const uint8_t data[4], const uint8_t *valid_bits,
                                size_t valid_bits_bytes)
{
    if (!data) return false;
    if (valid_bits) {
        size_t byte = page >> 3;
        if (byte >= valid_bits_bytes ||
            (valid_bits[byte] & (1U << (page & 7U))) == 0)
            return false;
    }
    if (page_count == 48U && page >= 44U &&
        (data[0] | data[1] | data[2] | data[3]) == 0)
        return false;
    return true;
}

void ntag_mask_password_page(uint16_t page_count, uint16_t page,
                             uint8_t data[4], bool reveal_keys)
{
    if (!reveal_keys && ntag_page_is_password(page_count, page) && data != NULL)
        memset(data, 0, 4);
}

bool ntag_format_page_line(uint16_t page_count, uint16_t page,
                           const uint8_t data[4], char *buf, size_t buf_size,
                           bool reveal_keys)
{
    if (data == NULL || buf == NULL || buf_size < 32U) return false;

    uint8_t display[4];
    memcpy(display, data, sizeof(display));
    ntag_mask_password_page(page_count, page, display, reveal_keys);

    char ascii[4];
    for (uint8_t i = 0; i < sizeof(display); i++)
        ascii[i] = (display[i] >= 0x20 && display[i] <= 0x7E)
            ? (char)display[i] : '.';

    snprintf(buf, buf_size, "P%03u:%02X %02X %02X %02X|%c%c%c%c",
             (unsigned)page, display[0], display[1], display[2], display[3],
             ascii[0], ascii[1], ascii[2], ascii[3]);
    return true;
}

/* =========================================================================
 * ntag_generate_amiibo_pwd  (was static in nfc_poller.c)
 * =========================================================================*/

bool ntag_generate_amiibo_pwd(const uint8_t *uid, uint8_t uid_len,
                               uint8_t pwd_out[4], uint8_t pack_out[2])
{
    if (!uid || uid_len != 7 || !pwd_out || !pack_out)
        return false;

    pwd_out[0] = 0xAAu ^ uid[1] ^ uid[3];
    pwd_out[1] = 0x55u ^ uid[2] ^ uid[4];
    pwd_out[2] = 0xAAu ^ uid[3] ^ uid[5];
    pwd_out[3] = 0x55u ^ uid[4] ^ uid[6];

    pack_out[0] = 0x80u;
    pack_out[1] = 0x80u;

    return true;
}


bool ntag_generate_xiaomi_pwd(const uint8_t *uid, uint8_t uid_len, uint8_t pwd_out[4])
{
    if (!uid || uid_len != 7U || !pwd_out) return false;
    uint8_t block[64] = {0};
    memcpy(block, uid, 7U);
    block[7] = 0x80U;
    block[63] = 7U * 8U;
    uint8_t hash[20];
    sha1_oneblock(block, hash);
    static const uint8_t offsets[] = {0U, 5U, 13U, 17U};
    for (uint8_t i = 0; i < 4U; i++)
        pwd_out[i] = hash[(hash[0] + offsets[i]) % 20U];
    memset(hash, 0, sizeof(hash));
    memset(block, 0, sizeof(block));
    return true;
}
