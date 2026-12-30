/* See COPYING.txt for license details. */

#ifndef NFC_MFU_INFO_H_
#define NFC_MFU_INFO_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *type;
    uint8_t counter_first;
    uint8_t counter_count;
    bool tearing;
    bool signature;
    bool password_auth;
} nfc_mfu_caps_t;

typedef enum {
    NFC_MFU_AUTH_SUCCESS = 0,
    NFC_MFU_AUTH_NAK,
    NFC_MFU_AUTH_LIMIT,
} nfc_mfu_auth_result_t;

typedef struct {
    uint16_t config_page;
    uint8_t auth0;
    uint8_t access;
    bool enabled;
    bool authenticated;
    uint8_t write_page;
    bool write_pending;
    uint8_t vctid;
    bool counter_read;
    uint8_t mirror_config;
    uint8_t mirror_page;
    uint8_t mirror_offset;
    uint8_t mirror_end;
    uint8_t mirror_last;
    bool mirror_enabled;
    char mirror_data[28];
} nfc_mfu_access_t;

typedef struct {
    const char *type;
    const uint8_t *uid;
    size_t uid_len;
    const uint8_t *pages;
    size_t pages_len;
    const uint8_t *version;
    size_t version_len;
    const uint8_t *counters;
    const uint8_t *tearing;
    const uint8_t *signature;
    size_t signature_len;
    uint8_t counter_first;
    uint8_t counter_count;
} nfc_mfu_info_t;

bool nfc_mfu_version_capabilities(const uint8_t *version, size_t length,
                                  nfc_mfu_caps_t *caps);
bool nfc_mfu_info_format(const nfc_mfu_info_t *info, char *out, size_t capacity);
bool nfc_mfu_counter_add(uint32_t *counter, const uint8_t increment[4]);
nfc_mfu_auth_result_t nfc_mfu_authenticate(const uint8_t expected[4],
    const uint8_t supplied[4], uint8_t authlim, bool plus, uint32_t *attempts,
    bool *authenticated);
bool nfc_mfu_page_access(const nfc_mfu_access_t *state, uint16_t page, bool write);
void nfc_mfu_single_counter_read(nfc_mfu_access_t *state, uint8_t counter_first,
    uint32_t *counter);
void nfc_mfu_mirror_start(nfc_mfu_access_t *state, uint8_t counter_first,
    const uint8_t *uid, uint8_t uid_len, uint16_t start_page, uint32_t counter);
void nfc_mfu_mirror_page(nfc_mfu_access_t *state, uint16_t page, uint8_t data[4]);
uint16_t nfc_mfu_dynamic_lock_page(uint16_t page_count, uint16_t config_page);
bool nfc_mfu_prepare_write(const nfc_mfu_access_t *state, uint16_t page_count,
    uint8_t sector, uint16_t page, const uint8_t static_page[4],
    const uint8_t dynamic_page[4], const uint8_t current[4],
    const uint8_t input[4], uint8_t output[4]);

#endif /* NFC_MFU_INFO_H_ */
