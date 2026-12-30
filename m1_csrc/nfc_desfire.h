/* See COPYING.txt for license details. */

#ifndef NFC_DESFIRE_H_
#define NFC_DESFIRE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NFC_DESFIRE_VERSION_SIZE 28U
#define NFC_DESFIRE_APP_ID_SIZE 3U
#define NFC_DESFIRE_APP_MAX 8U
#define NFC_DESFIRE_FILE_MAX 8U
#define NFC_DESFIRE_FILE_SETTINGS_MAX 44U
#define NFC_DESFIRE_KEY_MAX 14U
#define NFC_DESFIRE_ACCESS_RIGHTS_MAX 14U
#define NFC_DESFIRE_READ_CHUNK 48U
#define NFC_DESFIRE_FILE_DATA_MAX 512U

typedef struct {
    uint8_t hw_major;
    uint8_t hw_minor;
    uint8_t hw_storage;
    uint8_t sw_major;
    uint8_t sw_minor;
    uint8_t uid[7];
    uint8_t prod_week;
    uint8_t prod_year;
} nfc_desfire_version_info_t;

bool nfc_desfire_version_parse(const uint8_t *data, size_t length,
                               nfc_desfire_version_info_t *version);
const char *nfc_desfire_type_name(const nfc_desfire_version_info_t *version);
bool nfc_desfire_app_ids_parse(const uint8_t *data, size_t length,
                               uint8_t app_ids[NFC_DESFIRE_APP_MAX][NFC_DESFIRE_APP_ID_SIZE],
                               size_t *app_count);
typedef struct {
    uint8_t type;
    uint8_t comm;
    uint16_t access_rights;
    uint16_t additional_access_rights[NFC_DESFIRE_ACCESS_RIGHTS_MAX - 1U];
    uint32_t size;
    uint32_t record_count;
    uint8_t access_rights_count;
} nfc_desfire_file_settings_info_t;

bool nfc_desfire_file_ids_parse(const uint8_t *data, size_t length,
                                uint8_t file_ids[NFC_DESFIRE_FILE_MAX], size_t *file_count);
bool nfc_desfire_file_settings_parse(const uint8_t *data, size_t length,
                                     nfc_desfire_file_settings_info_t *settings);
bool nfc_desfire_file_data_readable(const nfc_desfire_file_settings_info_t *settings,
                                    bool key0_authenticated);
bool nfc_desfire_file_data_size_valid(const nfc_desfire_file_settings_info_t *settings,
                                      uint32_t length, uint32_t capacity);
bool nfc_desfire_read_data_request(uint8_t file_id, uint32_t offset, uint16_t length,
                                   uint8_t request[7]);
uint16_t nfc_desfire_record_chunk(const nfc_desfire_file_settings_info_t *settings,
                                  uint16_t first_record, uint16_t capacity,
                                  uint16_t *record_count);
bool nfc_desfire_format_hex(char *out, size_t capacity,
                            const uint8_t *data, size_t length, size_t group);
bool nfc_desfire_format_hex_line(char *out, size_t capacity, const char *key,
                                 const uint8_t *data, size_t length, size_t group);

bool nfc_desfire_free_memory_parse(const uint8_t *data, size_t length,
                                   uint32_t *bytes_free);
bool nfc_desfire_key_settings_parse(const uint8_t *data, size_t length,
                                    uint8_t *flags, uint8_t *max_keys, uint8_t *key_type);
bool nfc_desfire_key_version_parse(const uint8_t *data, size_t length, uint8_t *version);

#define NFC_DESFIRE_AES_KEY_SIZE 16U
#define NFC_DESFIRE_AES_BLOCK_SIZE 16U
#define NFC_DESFIRE_AES_REQUEST_SIZE 32U

typedef struct {
    uint8_t random_a[NFC_DESFIRE_AES_BLOCK_SIZE];
    uint8_t response_iv[NFC_DESFIRE_AES_BLOCK_SIZE];
} nfc_desfire_aes_session_t;

void nfc_desfire_aes_session_init(nfc_desfire_aes_session_t *session,
                                  const uint8_t random_a[NFC_DESFIRE_AES_BLOCK_SIZE]);
bool nfc_desfire_aes_request(nfc_desfire_aes_session_t *session,
                             const uint8_t key[NFC_DESFIRE_AES_KEY_SIZE],
                             const uint8_t encrypted_random_b[NFC_DESFIRE_AES_BLOCK_SIZE],
                             uint8_t request[NFC_DESFIRE_AES_REQUEST_SIZE]);
bool nfc_desfire_aes_verify(const nfc_desfire_aes_session_t *session,
                            const uint8_t key[NFC_DESFIRE_AES_KEY_SIZE],
                            const uint8_t encrypted_random_a[NFC_DESFIRE_AES_BLOCK_SIZE]);

#endif /* NFC_DESFIRE_H_ */
