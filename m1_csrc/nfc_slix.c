/* See COPYING.txt for license details. */

#include "nfc_slix.h"

#include <stdbool.h>
#include <string.h>

const char *nfc_slix_type_name(const uint8_t *uid, size_t uid_len)
{
    if (!uid || uid_len != 8U) return NULL;
    bool wire_order = uid[0] != 0xE0U;
    if ((wire_order && uid[7] != 0xE0U) ||
        uid[wire_order ? 6U : 1U] != 0x04U)
        return NULL;
    uint8_t icode_type = uid[wire_order ? 5U : 2U];
    uint8_t indicator = (uid[wire_order ? 4U : 3U] >> 3) & 0x03U;
    if (icode_type == 1U) {
        if (indicator == 2U) return "SLIX";
        if (indicator == 1U) return "SLIX2";
    } else if (icode_type == 2U) {
        return "SLIX-S";
    } else if (icode_type == 3U) {
        return "SLIX-L";
    }
    return NULL;
}

bool nfc_slix2_present(const uint8_t *uid, size_t uid_len)
{
    const char *name = nfc_slix_type_name(uid, uid_len);
    return name && strcmp(name, "SLIX2") == 0;
}

uint8_t nfc_slix_password_features(const uint8_t *uid, size_t uid_len)
{
    const char *name = nfc_slix_type_name(uid, uid_len);
    if (!name) return 0;
    if (strcmp(name, "SLIX-S") == 0 || strcmp(name, "SLIX2") == 0) return 0x1FU;
    if (strcmp(name, "SLIX-L") == 0) return 0x1CU;
    return 1U << NFC_SLIX_PASSWORD_EAS;
}

void nfc_slix_passwords_init(uint8_t passwords[NFC_SLIX_PASSWORD_COUNT][4])
{
    if (!passwords) return;
    memset(passwords, 0, NFC_SLIX_PASSWORD_COUNT * 4U);
    memset(passwords[NFC_SLIX_PASSWORD_PRIVACY], 0x0F, 4U);
    memset(passwords[NFC_SLIX_PASSWORD_DESTROY], 0x0F, 4U);
}

bool nfc_slix_privacy_supported(const uint8_t *uid, size_t uid_len)
{
    return (nfc_slix_password_features(uid, uid_len) &
            (1U << NFC_SLIX_PASSWORD_PRIVACY)) != 0;
}

bool nfc_slix_nxp_info_parse(const uint8_t *response, size_t response_len,
                             nfc_slix_nxp_info_t *info)
{
    if (!response || !info || response_len != 8U || (response[0] & 0x01U) != 0)
        return false;
    info->pointer = response[1];
    info->condition = response[2];
    info->lock_bits = response[3];
    return true;
}

bool nfc_slix_bool_parse(const char *text, bool *value)
{
    if (!text || !value) return false;
    if (strcmp(text, "true") == 0) *value = true;
    else if (strcmp(text, "false") == 0) *value = false;
    else return false;
    return true;
}

bool nfc_slix_random_number_parse(const uint8_t *response, size_t response_len,
                                  uint16_t *random_number)
{
    if (!response || !random_number || response_len != 3U || (response[0] & 0x01U) != 0)
        return false;
    *random_number = (uint16_t)response[1] | ((uint16_t)response[2] << 8);
    return true;
}

bool nfc_slix_write_protected(const nfc_slix_nxp_info_t *info, uint16_t block)
{
    if (!info || block == 79U) return false;
    uint8_t mask = block >= info->pointer ? 0x20U : 0x02U;
    return (info->condition & mask) != 0;
}

bool nfc_slix_set_password_payload(const uint8_t password[4], uint16_t random_number,
                                   uint8_t password_id, uint8_t payload[5])
{
    if (!password || !payload || password_id == 0 || password_id > 0x10U) return false;
    uint32_t pwd = (uint32_t)password[0] | ((uint32_t)password[1] << 8) |
                   ((uint32_t)password[2] << 16) | ((uint32_t)password[3] << 24);
    uint8_t low = random_number >> 8;
    uint8_t high = random_number & 0xFFU;
    uint32_t repeated = ((uint32_t)high << 24) | ((uint32_t)low << 16) |
                        ((uint32_t)high << 8) | low;
    uint32_t xored = repeated ^ pwd;
    payload[0] = password_id;
    for (uint8_t i = 0; i < 4; i++) payload[i + 1U] = xored >> (24U - i * 8U);
    return true;
}

bool nfc_slix_signature_parse(const uint8_t *response, size_t response_len,
                              uint8_t signature[NFC_SLIX_SIGNATURE_SIZE])
{
    if (!response || !signature || response_len != NFC_SLIX_SIGNATURE_SIZE + 1U ||
        (response[0] & 0x01U) != 0)
        return false;
    memcpy(signature, &response[1], NFC_SLIX_SIGNATURE_SIZE);
    return true;
}
