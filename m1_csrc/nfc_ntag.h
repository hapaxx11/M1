/* See COPYING.txt for license details. */

/**
 * @file   nfc_ntag.h
 * @brief  Pure-logic NTAG / Ultralight helpers — no HAL, RTOS, or FatFS deps.
 *
 * Extracted from nfc_poller.c (Phase B remaining extraction).
 * All functions are testable on the host without hardware stubs.
 *
 * Covers:
 *   - ntag_page_count_from_size()    — GET_VERSION size byte → total page count
 *   - ntag4xx_version_valid()        — bounded NTAG4xx version identification
 *   - ntag4xx_type_name()            — NTAG413/424 DNA and TagTamper model names
 *   - ntag_generate_amiibo_pwd()     — Amiibo XOR-derived PWD + PACK
 *
 * M1 Project
 */

#ifndef NFC_NTAG_H_
#define NFC_NTAG_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * NTAG version / size helpers
 * =========================================================================*/

/**
 * Map the storage-size byte from NTAG GET_VERSION (byte 6) to a page count.
 *
 * Known mappings:
 *   0x0F → 45  (NTAG213, 144 B user memory)
 *   0x11 → 135 (NTAG215, 504 B user memory)
 *   0x13 → 231 (NTAG216, 888 B user memory)
 *
 * @param size_byte  Byte 6 of the 8-byte GET_VERSION response.
 * @return           Total page count, or 0 for an unrecognised size code.
 */
uint16_t ntag_page_count_from_size(uint8_t size_byte);
uint16_t ntag_legacy_page_count(bool page_41_read);
bool ntag_capture_password(uint8_t *dump, size_t dump_size, uint16_t page_count,
                           bool i2c, const uint8_t password[4], const uint8_t pack[2],
                           uint8_t *valid_bits, size_t valid_bits_size);
bool ntag203_apply_defaults(uint8_t *dump, size_t dump_size);
bool mf_ultralight_apply_defaults(uint8_t *dump, size_t dump_size);
bool mf_ultralight_ev1_apply_defaults(uint8_t *dump, size_t dump_size,
                                      uint16_t pages, bool high_capacitance,
                                      uint8_t version[8]);
bool ntag_i2c_apply_defaults(uint8_t *dump, size_t dump_size,
                             uint16_t pages, bool plus, uint8_t version[8]);
bool ntag_i2c_model(uint16_t page_count, const uint8_t version[8]);
uint16_t ntag_i2c_version_page_count(const uint8_t *version, uint16_t length);
bool ntag_i2c_poller_page(uint16_t page_count, uint16_t linear,
                          uint8_t *sector, uint8_t *page);
uint16_t ntag_i2c_page(uint16_t page_count, uint8_t sector, uint16_t page);

typedef struct {
    uint8_t sector;
    bool select_pending;
} ntag_sector_state_t;

typedef enum {
    NTAG_SECTOR_NOT_HANDLED = 0,
    NTAG_SECTOR_ACK,
    NTAG_SECTOR_NAK,
    NTAG_SECTOR_SILENT,
} ntag_sector_response_t;

ntag_sector_response_t ntag_sector_select_step(ntag_sector_state_t *state, bool supported,
                                               const uint8_t *cmd, uint16_t cmd_len);
bool ntag4xx_version_valid(const uint8_t *data, size_t length);
const char *ntag4xx_type_name(const uint8_t *data, size_t length);

uint16_t ntag_dump_offset_after_read(uint16_t page_count, uint16_t next_page);
bool ntag_page_is_password(uint16_t page_count, uint16_t page);
void ntag_mask_password_page(uint16_t page_count, uint16_t page,
                             uint8_t data[4], bool reveal_keys);
bool ntag_format_page_line(uint16_t page_count, uint16_t page,
                           const uint8_t data[4], char *buf, size_t buf_size,
                           bool reveal_keys);
uint16_t nfc_t2t_restore_page(uint16_t page_count, uint16_t index);
uint16_t ntag_i2c_restore_page(uint16_t page_count, uint16_t index);
bool nfc_t2t_restore_data_valid(uint16_t page_count, uint16_t page,
                                const uint8_t data[4], const uint8_t *valid_bits,
                                size_t valid_bits_bytes);

/* =========================================================================
 * Amiibo password derivation
 * =========================================================================*/

/**
 * Derive the 4-byte PWD and 2-byte PACK for an Amiibo NTAG215 tag.
 *
 * The derivation is a purely deterministic XOR function of the 7-byte UID
 * (no crypto, no HMAC).  Used by m1_t2t_read_ntag() to authenticate
 * password-protected Amiibo tags.
 *
 * Algorithm (from Amiibo documentation):
 *   pwd[0] = 0xAA ^ uid[1] ^ uid[3]
 *   pwd[1] = 0x55 ^ uid[2] ^ uid[4]
 *   pwd[2] = 0xAA ^ uid[3] ^ uid[5]
 *   pwd[3] = 0x55 ^ uid[4] ^ uid[6]
 *   pack[0] = 0x80
 *   pack[1] = 0x80
 *
 * @param uid      7-byte UID of the NTAG215 tag.
 * @param uid_len  Must be exactly 7; returns false otherwise.
 * @param pwd_out  Output buffer for the 4-byte password.
 * @param pack_out Output buffer for the 2-byte PACK.
 * @return         true on success, false if uid_len != 7 or any pointer is NULL.
 */
bool ntag_generate_amiibo_pwd(const uint8_t *uid, uint8_t uid_len,
                               uint8_t pwd_out[4], uint8_t pack_out[2]);
bool ntag_generate_xiaomi_pwd(const uint8_t *uid, uint8_t uid_len, uint8_t pwd_out[4]);

#ifdef __cplusplus
}
#endif

#endif /* NFC_NTAG_H_ */
