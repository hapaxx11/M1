/* See COPYING.txt for license details. */

#include "nfc_slix_listener.h"

#include <string.h>

#define SLIX_CMD_GET_NXP_SYSTEM_INFO 0xABU
#define SLIX_CMD_GET_RANDOM_NUMBER 0xB2U
#define SLIX_CMD_SET_PASSWORD 0xB3U
#define SLIX_CMD_WRITE_PASSWORD 0xB4U
#define SLIX_CMD_PROTECT_PAGE 0xB6U
#define SLIX_CMD_ENABLE_PRIVACY 0xBAU
#define SLIX_CMD_READ_SIGNATURE 0xBDU

static bool nfc_slix_listener_type(const nfc_slix_listener_t *session,
                                   uint8_t id, uint8_t *type)
{
    if (id == 0U || id > 0x10U || (id & (id - 1U)) != 0U) return false;
    *type = 0U;
    while (id > 1U) {
        id >>= 1U;
        (*type)++;
    }
    return (session->password_features & (1U << *type)) != 0U;
}

static uint32_t nfc_slix_listener_unxor(const uint8_t data[4], uint16_t random)
{
    uint32_t xored = (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
                     ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
    uint32_t value = xored ^ ((uint32_t)random | ((uint32_t)random << 16));
    return (value >> 24) | ((value >> 8) & 0xFF00U) |
           ((value << 8) & 0xFF0000U) | (value << 24);
}

static bool nfc_slix_listener_password_match(nfc_slix_listener_t *session,
                                             uint8_t type, const uint8_t password[4])
{
    if (type >= NFC_SLIX_PASSWORD_COUNT || !session->passwords) return false;
    if (!session->accept_all_passwords &&
        memcmp(session->passwords[type], password, 4U) != 0)
        return false;
    session->password_match |= (uint8_t)(1U << type);
    return true;
}

uint8_t nfc_slix_listener_block_access(void *context, uint8_t command,
                                       uint16_t first, uint16_t count, const uint8_t *data)
{
    nfc_slix_listener_t *session = context;
    if (!session || !session->nfcv || command == 0x24U) return false;
    for (uint16_t block = first; block < first + count; block++) {
        if (block == 79U) {
            if (command == 0x22U) return 0U;
            if (command == 0x21U && data && data[0] == 1U &&
                (data[1] | data[2] | data[3]) == 0U) {
                size_t offset = (size_t)block * session->nfcv->block_size;
                if (session->nfcv->blocks[offset + 3U] != 0U &&
                    (session->password_match & (1U << NFC_SLIX_PASSWORD_READ)) == 0U)
                    return 0U;
                uint16_t value = (uint16_t)session->nfcv->blocks[offset] |
                                 ((uint16_t)session->nfcv->blocks[offset + 1U] << 8U);
                value++;
                session->nfcv->blocks[offset] = (uint8_t)value;
                session->nfcv->blocks[offset + 1U] = (uint8_t)(value >> 8U);
                return 2U;
            }
            continue;
        }
        if (!session->nxp_info || !session->nxp_info_valid) continue;
        bool high = block >= session->nxp_info->pointer;
        uint8_t read_mask = high ? 0x10U : 0x01U;
        bool read_protected = (session->nxp_info->condition & read_mask) != 0U;
        if (read_protected &&
            (session->password_match & (1U << NFC_SLIX_PASSWORD_READ)) == 0U)
            return false;
        if (command != 0x20U && command != 0x23U) {
            bool write_protected = nfc_slix_write_protected(session->nxp_info, block);
            if (write_protected &&
                (session->password_match & (1U << NFC_SLIX_PASSWORD_WRITE)) == 0U)
                return false;
        }
    }
    return true;
}

size_t nfc_slix_listener_handle(void *context, uint8_t command,
                                const uint8_t *data, size_t data_length,
                                uint8_t *response, size_t response_capacity)
{
    nfc_slix_listener_t *session = context;
    if (!session || !session->nfcv || !data || data_length < 1U || !response ||
        !nfc_slix_type_name(session->nfcv->uid, NFCV_LISTENER_UID_SIZE) ||
        data[0] != session->nfcv->uid[6])
        return 0U;
    data++;
    data_length--;
    if (response_capacity == 0U) return 0U;
    response[0] = 0U;

    switch (command) {
    case SLIX_CMD_GET_RANDOM_NUMBER: {
        if (data_length != 0U || !session->random_word || response_capacity < 3U) return 0U;
        session->random = (uint16_t)session->random_word();
        response[0] = 0U;
        response[1] = (uint8_t)session->random;
        response[2] = (uint8_t)(session->random >> 8U);
        return 3U;
    }
    case SLIX_CMD_SET_PASSWORD: {
        if (data_length != 5U) return 0U;
        uint8_t type;
        if (!nfc_slix_listener_type(session, data[0], &type)) return 0U;
        uint32_t decoded = nfc_slix_listener_unxor(&data[1], session->random);
        uint8_t password[4];
        for (uint8_t i = 0U; i < 4U; i++) password[i] = (uint8_t)(decoded >> (i * 8U));
        if (!nfc_slix_listener_password_match(session, type, password)) return 0U;
        if (type == NFC_SLIX_PASSWORD_PRIVACY) session->nfcv->privacy = false;
        return 1U;
    }
    case SLIX_CMD_WRITE_PASSWORD: {
        if (data_length != 5U) return 0U;
        uint8_t type;
        if (!nfc_slix_listener_type(session, data[0], &type) ||
            (session->password_match & (1U << type)) == 0U || !session->passwords)
            return 0U;
        memcpy(session->passwords[type], &data[1], 4U);
        session->password_match &= (uint8_t)~(1U << type);
        return 1U;
    }
    case SLIX_CMD_ENABLE_PRIVACY: {
        if (data_length != 4U) return 0U;
        uint32_t decoded = nfc_slix_listener_unxor(data, session->random);
        uint8_t password[4];
        for (uint8_t i = 0U; i < 4U; i++) password[i] = (uint8_t)(decoded >> (i * 8U));
        if (!nfc_slix_listener_password_match(session, NFC_SLIX_PASSWORD_PRIVACY, password))
            return 0U;
        session->nfcv->privacy = true;
        return 1U;
    }
    case SLIX_CMD_PROTECT_PAGE:
        if (data_length != 2U || !session->nxp_info || !session->nxp_info_valid ||
            (session->nxp_info->lock_bits & NFC_SLIX_LOCK_PPL) != 0U ||
            (session->password_match & ((1U << NFC_SLIX_PASSWORD_READ) |
                                       (1U << NFC_SLIX_PASSWORD_WRITE))) !=
                ((1U << NFC_SLIX_PASSWORD_READ) | (1U << NFC_SLIX_PASSWORD_WRITE)) ||
            data[0] >= 79U)
            return 0U;
        session->nxp_info->pointer = data[0];
        session->nxp_info->condition = data[1];
        return 1U;
    case SLIX_CMD_GET_NXP_SYSTEM_INFO: {
        if (data_length != 0U || !session->nxp_info || !session->nxp_info_valid ||
            response_capacity < 8U)
            return 0U;
        response[0] = 0U;
        response[1] = session->nxp_info->pointer;
        response[2] = session->nxp_info->condition;
        response[3] = session->nxp_info->lock_bits;
        const uint32_t features = 0x357FU;
        memcpy(&response[4], &features, sizeof(features));
        return 8U;
    }
    case SLIX_CMD_READ_SIGNATURE:
        if (data_length != 0U || !session->signature || !session->signature_valid ||
            response_capacity < NFC_SLIX_SIGNATURE_SIZE + 1U)
            return 0U;
        response[0] = 0U;
        memcpy(&response[1], session->signature, NFC_SLIX_SIGNATURE_SIZE);
        return NFC_SLIX_SIGNATURE_SIZE + 1U;
    default:
        return 0U;
    }
}
