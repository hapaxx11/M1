/* See COPYING.txt for license details. */

#include "nfc_desfire.h"

#include <stdio.h>
#include <string.h>
#include "tiny_aes.h"

bool nfc_desfire_version_parse(const uint8_t *data, size_t length,
                               nfc_desfire_version_info_t *version)
{
    if (!data || !version || length != NFC_DESFIRE_VERSION_SIZE) return false;
    version->hw_major = data[3];
    version->hw_minor = data[4];
    version->hw_storage = data[5];
    version->sw_major = data[10];
    version->sw_minor = data[11];
    memcpy(version->uid, &data[14], sizeof(version->uid));
    version->prod_week = data[26];
    version->prod_year = data[27];
    return true;
}

const char *nfc_desfire_type_name(const nfc_desfire_version_info_t *version)
{
    if (!version) return "Unknown";
    if (version->hw_major == 0x00 && version->hw_minor == 0x02 &&
        version->hw_storage == 0xFF)
        return "MF3ICD40";
    switch (version->hw_major) {
    case 0x01: return "EV1";
    case 0x12: return "EV2";
    case 0x22: return "EV2 XL";
    case 0x33: return "EV3";
    default: return "Unknown";
    }
}

bool nfc_desfire_app_ids_parse(const uint8_t *data, size_t length,
                               uint8_t app_ids[NFC_DESFIRE_APP_MAX][NFC_DESFIRE_APP_ID_SIZE],
                               size_t *app_count)
{
    if (!app_count || (length > 0 && (!data || !app_ids)) ||
        length % NFC_DESFIRE_APP_ID_SIZE != 0 ||
        length / NFC_DESFIRE_APP_ID_SIZE > NFC_DESFIRE_APP_MAX)
        return false;
    for (size_t i = 0; i < length; i++)
        ((uint8_t *)app_ids)[i] = data[i];
    *app_count = length / NFC_DESFIRE_APP_ID_SIZE;
    return true;
}

bool nfc_desfire_file_ids_parse(const uint8_t *data, size_t length,
                                uint8_t file_ids[NFC_DESFIRE_FILE_MAX], size_t *file_count)
{
    if (!file_count || length > NFC_DESFIRE_FILE_MAX ||
        (length > 0 && (!data || !file_ids)))
        return false;
    if (length > 0) memcpy(file_ids, data, length);
    *file_count = length;
    return true;
}

bool nfc_desfire_file_settings_parse(const uint8_t *data, size_t length,
                                     nfc_desfire_file_settings_info_t *settings)
{
    if (!data || !settings || length < 2) return false;

    size_t base_length;
    switch (data[0]) {
    case 0:
    case 1:
        base_length = 7;
        break;
    case 2:
        base_length = 17;
        break;
    case 3:
    case 4:
        base_length = 13;
        break;
    case 5:
        if (length < 6) return false;
        base_length = 6;
        if (data[1] & 0x20U) base_length += (data[4] & 0x02U) ? 4 : 2;
        break;
    default:
        return false;
    }
    if (length < base_length) return false;

    uint8_t additional_count = 0;
    size_t expected_length = base_length;
    if (data[1] & 0x80U) {
        if (length < base_length + 1U) return false;
        additional_count = data[base_length];
        if (additional_count >= NFC_DESFIRE_ACCESS_RIGHTS_MAX) return false;
        expected_length += 1U + additional_count * sizeof(uint16_t);
    }
    if (length != expected_length) return false;

    memset(settings, 0, sizeof(*settings));
    settings->type = data[0];
    settings->comm = data[1];
    settings->access_rights = (uint16_t)data[2] | ((uint16_t)data[3] << 8);
    settings->access_rights_count = 1U + additional_count;
    for (uint8_t i = 0; i < additional_count; i++) {
        size_t offset = base_length + 1U + i * 2U;
        settings->additional_access_rights[i] =
            (uint16_t)data[offset] | ((uint16_t)data[offset + 1U] << 8);
    }
    if (settings->type == 2) {
        settings->size = (uint32_t)data[8] | ((uint32_t)data[9] << 8) |
                         ((uint32_t)data[10] << 16) | ((uint32_t)data[11] << 24);
    } else if (settings->type != 5) {
        settings->size = (uint32_t)data[4] | ((uint32_t)data[5] << 8) |
                         ((uint32_t)data[6] << 16);
        if (settings->type == 3 || settings->type == 4)
            settings->record_count = (uint32_t)data[10] | ((uint32_t)data[11] << 8) |
                                     ((uint32_t)data[12] << 16);
    }
    return true;
}

static bool nfc_desfire_read_access_right(uint16_t rights, bool key0_authenticated)
{
    return (rights >> 12) == 0x0EU || ((rights >> 4) & 0x0FU) == 0x0EU ||
           (key0_authenticated && ((rights >> 12) == 0 || ((rights >> 4) & 0x0FU) == 0));
}

bool nfc_desfire_file_data_readable(const nfc_desfire_file_settings_info_t *settings,
                                    bool key0_authenticated)
{
    if (!settings || (settings->comm & 0x03U) != 0 || settings->type > 4) return false;
    if (nfc_desfire_read_access_right(settings->access_rights, key0_authenticated)) return true;
    uint8_t count = settings->access_rights_count > 0 ?
                    settings->access_rights_count - 1U : 0;
    if (count > NFC_DESFIRE_ACCESS_RIGHTS_MAX - 1U)
        count = NFC_DESFIRE_ACCESS_RIGHTS_MAX - 1U;
    for (uint8_t i = 0; i < count; i++)
        if (nfc_desfire_read_access_right(settings->additional_access_rights[i], key0_authenticated)) return true;
    return false;
}

bool nfc_desfire_file_data_size_valid(const nfc_desfire_file_settings_info_t *settings,
                                      uint32_t length, uint32_t capacity)
{
    if (!settings || length == 0 || length > capacity) return false;
    if (settings->type == 2) return length == 4U;
    if (settings->type < 2) return length <= settings->size;
    if (settings->type > 4 || settings->size == 0) return false;
    return length % settings->size == 0 &&
           length / settings->size <= settings->record_count;
}

bool nfc_desfire_read_data_request(uint8_t file_id, uint32_t offset, uint16_t length,
                                   uint8_t request[7])
{
    if (!request || length == 0 || length > NFC_DESFIRE_READ_CHUNK || offset > 0xFFFFFFU)
        return false;
    request[0] = file_id;
    for (uint8_t i = 0; i < 3; i++) {
        request[1 + i] = (uint8_t)(offset >> (i * 8U));
        request[4 + i] = (uint8_t)(length >> (i * 8U));
    }
    return true;
}

uint16_t nfc_desfire_record_chunk(const nfc_desfire_file_settings_info_t *settings,
                                  uint16_t first_record, uint16_t capacity,
                                  uint16_t *record_count)
{
    if (!settings || !record_count || settings->size == 0 ||
        settings->size > NFC_DESFIRE_READ_CHUNK || first_record >= settings->record_count)
        return 0;
    if (capacity > NFC_DESFIRE_FILE_DATA_MAX) capacity = NFC_DESFIRE_FILE_DATA_MAX;
    uint16_t count = settings->record_count - first_record;
    uint16_t by_rf = NFC_DESFIRE_READ_CHUNK / settings->size;
    uint16_t by_capacity = capacity / settings->size;
    if (count > by_rf) count = by_rf;
    if (count > by_capacity) count = by_capacity;
    *record_count = count;
    return count * settings->size;
}

bool nfc_desfire_format_hex(char *out, size_t capacity,
                            const uint8_t *data, size_t length, size_t group)
{
    if (!out || group == 0 || (length > 0 && !data)) return false;
    size_t separators = length > 0 ? (length - 1U) / group : 0;
    if (length > (SIZE_MAX - separators - 1U) / 2U) return false;
    size_t needed = length * 2U + separators + 1U;
    if (needed > capacity) return false;
    static const char digits[] = "0123456789ABCDEF";
    size_t pos = 0;
    for (size_t i = 0; i < length; i++) {
        if (i > 0 && i % group == 0) out[pos++] = ' ';
        out[pos++] = digits[data[i] >> 4];
        out[pos++] = digits[data[i] & 0x0FU];
    }
    out[pos] = '\0';
    return true;
}

bool nfc_desfire_format_hex_line(char *out, size_t capacity, const char *key,
                                 const uint8_t *data, size_t length, size_t group)
{
    if (!out || !key) return false;
    size_t key_len = strlen(key);
    if (key_len > SIZE_MAX - 5U || capacity < key_len + 5U) return false;
    memcpy(out, key, key_len);
    out[key_len] = ':';
    out[key_len + 1U] = ' ';
    size_t pos = key_len + 2U;
    if (!nfc_desfire_format_hex(out + pos, capacity - pos - 2U, data, length, group)) return false;
    pos += strlen(out + pos);
    out[pos++] = '\r';
    out[pos++] = '\n';
    out[pos] = '\0';
    return true;
}

bool nfc_desfire_free_memory_parse(const uint8_t *data, size_t length,
                                   uint32_t *bytes_free)
{
    if (!data || !bytes_free || length != 3U) return false;
    *bytes_free = (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
                  ((uint32_t)data[2] << 16);
    return true;
}

bool nfc_desfire_key_settings_parse(const uint8_t *data, size_t length,
                                    uint8_t *flags, uint8_t *max_keys, uint8_t *key_type)
{
    if (!data || !flags || !max_keys || !key_type || length != 2U) return false;
    *flags = data[0];
    *max_keys = data[1] & 0x0FU;
    *key_type = data[1] >> 4;
    return true;
}

bool nfc_desfire_key_version_parse(const uint8_t *data, size_t length, uint8_t *version)
{
    if (!data || !version || length != 1U) return false;
    *version = data[0];
    return true;
}

static void nfc_desfire_aes_rotate_left(const uint8_t *input, uint8_t *output)
{
    memmove(output, input + 1, NFC_DESFIRE_AES_BLOCK_SIZE - 1U);
    output[NFC_DESFIRE_AES_BLOCK_SIZE - 1U] = input[0];
}

void nfc_desfire_aes_session_init(nfc_desfire_aes_session_t *session,
                                  const uint8_t random_a[NFC_DESFIRE_AES_BLOCK_SIZE])
{
    if (!session || !random_a) return;
    memset(session, 0, sizeof(*session));
    memcpy(session->random_a, random_a, sizeof(session->random_a));
}

bool nfc_desfire_aes_request(nfc_desfire_aes_session_t *session,
                             const uint8_t key[NFC_DESFIRE_AES_KEY_SIZE],
                             const uint8_t encrypted_random_b[NFC_DESFIRE_AES_BLOCK_SIZE],
                             uint8_t request[NFC_DESFIRE_AES_REQUEST_SIZE])
{
    if (!session || !key || !encrypted_random_b || !request) return false;

    struct AES_ctx context;
    uint8_t random_b[NFC_DESFIRE_AES_BLOCK_SIZE];
    const uint8_t zero_iv[NFC_DESFIRE_AES_BLOCK_SIZE] = {0};
    AES_init_ctx_iv(&context, key, zero_iv);
    memcpy(random_b, encrypted_random_b, sizeof(random_b));
    AES_CBC_decrypt_buffer(&context, random_b, sizeof(random_b));

    memcpy(request, session->random_a, NFC_DESFIRE_AES_BLOCK_SIZE);
    nfc_desfire_aes_rotate_left(random_b, request + NFC_DESFIRE_AES_BLOCK_SIZE);
    AES_init_ctx_iv(&context, key, encrypted_random_b);
    AES_CBC_encrypt_buffer(&context, request, NFC_DESFIRE_AES_REQUEST_SIZE);
    memcpy(session->response_iv, request + NFC_DESFIRE_AES_BLOCK_SIZE,
           sizeof(session->response_iv));
    memset(&context, 0, sizeof(context));
    memset(random_b, 0, sizeof(random_b));
    return true;
}

bool nfc_desfire_aes_verify(const nfc_desfire_aes_session_t *session,
                            const uint8_t key[NFC_DESFIRE_AES_KEY_SIZE],
                            const uint8_t encrypted_random_a[NFC_DESFIRE_AES_BLOCK_SIZE])
{
    if (!session || !key || !encrypted_random_a) return false;

    struct AES_ctx context;
    uint8_t decrypted[NFC_DESFIRE_AES_BLOCK_SIZE];
    uint8_t expected[NFC_DESFIRE_AES_BLOCK_SIZE];
    AES_init_ctx_iv(&context, key, session->response_iv);
    memcpy(decrypted, encrypted_random_a, sizeof(decrypted));
    AES_CBC_decrypt_buffer(&context, decrypted, sizeof(decrypted));
    nfc_desfire_aes_rotate_left(session->random_a, expected);

    uint8_t difference = 0;
    for (size_t i = 0; i < sizeof(expected); i++) difference |= decrypted[i] ^ expected[i];
    memset(&context, 0, sizeof(context));
    memset(decrypted, 0, sizeof(decrypted));
    return difference == 0;
}
