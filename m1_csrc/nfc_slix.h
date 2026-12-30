/* See COPYING.txt for license details. */

#ifndef NFC_SLIX_H_
#define NFC_SLIX_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NFC_SLIX_SIGNATURE_SIZE 32U

#define NFC_SLIX_LOCK_EAS 0x02U
#define NFC_SLIX_LOCK_PPL 0x08U
#define NFC_SLIX_PASSWORD_COUNT 5U

typedef enum {
    NFC_SLIX_PASSWORD_READ,
    NFC_SLIX_PASSWORD_WRITE,
    NFC_SLIX_PASSWORD_PRIVACY,
    NFC_SLIX_PASSWORD_DESTROY,
    NFC_SLIX_PASSWORD_EAS,
} nfc_slix_password_type_t;

typedef struct {
    uint8_t pointer;
    uint8_t condition;
    uint8_t lock_bits;
} nfc_slix_nxp_info_t;

const char *nfc_slix_type_name(const uint8_t *uid, size_t uid_len);
bool nfc_slix2_present(const uint8_t *uid, size_t uid_len);
uint8_t nfc_slix_password_features(const uint8_t *uid, size_t uid_len);
void nfc_slix_passwords_init(uint8_t passwords[NFC_SLIX_PASSWORD_COUNT][4]);
bool nfc_slix_privacy_supported(const uint8_t *uid, size_t uid_len);
bool nfc_slix_nxp_info_parse(const uint8_t *response, size_t response_len,
                             nfc_slix_nxp_info_t *info);
bool nfc_slix_bool_parse(const char *text, bool *value);
bool nfc_slix_random_number_parse(const uint8_t *response, size_t response_len,
                                  uint16_t *random_number);
bool nfc_slix_write_protected(const nfc_slix_nxp_info_t *info, uint16_t block);
bool nfc_slix_set_password_payload(const uint8_t password[4], uint16_t random_number,
                                   uint8_t password_id, uint8_t payload[5]);
bool nfc_slix_signature_parse(const uint8_t *response, size_t response_len,
                              uint8_t signature[NFC_SLIX_SIGNATURE_SIZE]);

#endif
