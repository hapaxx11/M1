/* See COPYING.txt for license details. */

#include "nfc_mfu_info.h"
#include "nfc_card_info.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static bool nfc_mfu_append(char *out, size_t capacity, size_t *used, const char *format, ...)
{
    if (*used >= capacity) return false;
    va_list args;
    va_start(args, format);
    int written = vsnprintf(out + *used, capacity - *used, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= capacity - *used) return false;
    *used += (size_t)written;
    return true;
}

static const char *nfc_mfu_access(uint8_t value, bool read)
{
    if (value == 0U) return "access fully granted";
    if (value >= 8U && value <= 0x0EU) return "proprietary";
    if (value == 0x0FU && !read) return "no access granted at all";
    return "RFU";
}

bool nfc_mfu_version_capabilities(const uint8_t *version, size_t length,
                                  nfc_mfu_caps_t *caps)
{
    if (!version || !caps || length < 8U) return false;
    memset(caps, 0, sizeof(*caps));
    caps->type = "MIFARE Ultralight / NTAG";
    switch (version[6]) {
    case 0x00:
    case 0x0B:
        caps->type = "Mifare Ultralight 11";
        break;
    case 0x0E:
        caps->type = "Mifare Ultralight 21";
        break;
    case 0x0F:
        caps->type = "NTAG213";
        caps->counter_first = 2U;
        caps->counter_count = 1U;
        break;
    case 0x11:
        caps->type = "NTAG215";
        caps->counter_first = 2U;
        caps->counter_count = 1U;
        break;
    case 0x13:
    case 0x15:
        if (version[3] == 5U && version[4] == 2U) {
            bool plus = version[5] == 2U;
            caps->type = version[6] == 0x13U ?
                         (plus ? "NTAG I2C Plus 1K" : "NTAG I2C 1K") :
                         (plus ? "NTAG I2C Plus 2K" : "NTAG I2C 2K");
            caps->signature = plus;
            caps->password_auth = plus;
            return true;
        }
        if (version[6] == 0x13U) {
            caps->type = "NTAG216";
            caps->counter_first = 2U;
            caps->counter_count = 1U;
        }
        break;
    default:
        return true;
    }
    if (version[6] >= 0x13U && caps->counter_count == 0U) return true;
    caps->counter_count = caps->counter_count == 0U ? 3U : 1U;
    caps->tearing = true;
    caps->signature = true;
    caps->password_auth = true;
    return true;
}

bool nfc_mfu_counter_add(uint32_t *counter, const uint8_t increment[4])
{
    if (!counter || !increment || *counter > 0x00FFFFFFUL) return false;
    uint32_t value = (uint32_t)increment[0] | ((uint32_t)increment[1] << 8U) |
                     ((uint32_t)increment[2] << 16U) | ((uint32_t)increment[3] << 24U);
    if (*counter == 0x00FFFFFFUL) return true;
    if (value > 0x00FFFFFFUL - *counter) return false;
    *counter += value;
    return true;
}

__attribute__((noinline)) nfc_mfu_auth_result_t nfc_mfu_authenticate(const uint8_t expected[4],
    const uint8_t supplied[4], uint8_t authlim, bool plus, uint32_t *attempts,
    bool *authenticated)
{
    if (authenticated) *authenticated = false;
    if (!attempts || !authenticated) return NFC_MFU_AUTH_NAK;
    bool match = expected && supplied && memcmp(expected, supplied, 4U) == 0;
    uint32_t limit = plus ? (1UL << authlim) : authlim;
    if (authlim != 0U) {
        if (*attempts >= limit) return NFC_MFU_AUTH_LIMIT;
        if (match) *attempts = 0;
        else (*attempts)++;
        if (*attempts >= limit) return NFC_MFU_AUTH_LIMIT;
    }
    if (!match) return NFC_MFU_AUTH_NAK;
    *authenticated = true;
    return NFC_MFU_AUTH_SUCCESS;
}

__attribute__((noinline)) bool nfc_mfu_page_access(const nfc_mfu_access_t *state, uint16_t page, bool write)
{
    if (!state) return false;
    if (!state->enabled) return true;
    if (!state->authenticated && state->auth0 <= page &&
        (write || (state->access & 0x80U) != 0U))
        return false;
    if (write && (state->access & 0x40U) != 0U &&
        (page == state->config_page || page == state->config_page + 1U))
        return false;
    return true;
}

__attribute__((noinline)) void nfc_mfu_single_counter_read(nfc_mfu_access_t *state, uint8_t counter_first,
    uint32_t *counter)
{
    if (!state || !counter || counter_first != 2U ||
        (state->access & 0x10U) == 0U || state->counter_read)
        return;
    if (*counter < 0x00FFFFFFUL) (*counter)++;
    state->counter_read = true;
}

void nfc_mfu_mirror_start(nfc_mfu_access_t *state, uint8_t counter_first,
    const uint8_t *uid, uint8_t uid_len, uint16_t start_page, uint32_t counter)
{
    if (!state) return;
    state->mirror_enabled = false;
    if (counter_first != 2U || !uid || uid_len == 0U || uid_len > 10U ||
        state->config_page < 4U)
        return;
    uint8_t mode = state->mirror_config >> 6U;
    if (mode >= 2U && ((state->access & 0x10U) == 0U ||
        ((state->access & 0x08U) != 0U && !state->authenticated)))
        mode = mode == 2U ? 0U : 1U;
    if (mode == 0U) return;

    uint8_t mirror_byte = (state->mirror_config >> 4U) & 3U;
    uint8_t max_offset = mode == 1U ? 3U : mode == 2U ? 1U : 5U;
    uint16_t last_user = state->config_page - 2U;
    if (last_user <= max_offset || state->mirror_page <= 3U) return;
    uint16_t boundary = last_user - max_offset;
    if (state->mirror_page > boundary ||
        (state->mirror_page == boundary && mirror_byte > (mode == 3U ? 3U : 2U))) {
        if (mode == 3U && state->mirror_page > boundary) {
            mode = 1U;
            max_offset = 3U;
            boundary = last_user - max_offset;
            if (state->mirror_page > boundary ||
                (state->mirror_page == boundary && mirror_byte > 2U))
                return;
        } else {
            return;
        }
    }

    size_t used = 0;
    static const char hex[] = "0123456789ABCDEF";
    for (uint8_t i = 0; i < uid_len; i++) {
        state->mirror_data[used++] = hex[uid[i] >> 4U];
        state->mirror_data[used++] = hex[uid[i] & 0x0FU];
    }
    state->mirror_data[used++] = 'x';
    for (int8_t shift = 16; shift >= 0; shift -= 8) {
        uint8_t value = (uint8_t)(counter >> shift);
        state->mirror_data[used++] = hex[value >> 4U];
        state->mirror_data[used++] = hex[value & 0x0FU];
    }
    state->mirror_data[used] = '\0';

    uint8_t data_size = mode == 1U ? 14U : mode == 2U ? 6U : 21U;
    state->mirror_last = state->mirror_page + 1U + data_size / 4U;
    state->mirror_end = mode == 1U ? 14U : 21U;
    uint16_t offset = mode == 2U ? 15U : 0U;
    if (start_page > state->mirror_page)
        offset += (start_page - state->mirror_page) * 4U - mirror_byte;
    state->mirror_offset = offset > UINT8_MAX ? UINT8_MAX : (uint8_t)offset;
    state->mirror_enabled = true;
}

__attribute__((noinline)) void nfc_mfu_mirror_page(nfc_mfu_access_t *state, uint16_t page, uint8_t data[4])
{
    if (!state || !data || !state->mirror_enabled || page < state->mirror_page ||
        page > state->mirror_last)
        return;
    uint8_t output = page == state->mirror_page ?
                     (state->mirror_config >> 4U) & 3U : 0U;
    while (output < 4U && state->mirror_offset < state->mirror_end)
        data[output++] = state->mirror_data[state->mirror_offset++];
}

uint16_t nfc_mfu_dynamic_lock_page(uint16_t page_count, uint16_t config_page)
{
    if (config_page == 0U) return UINT16_MAX;
    if (page_count == 485U) return 480U;
    switch (page_count) {
    case 41U:
    case 45U:
    case 135U:
    case 231U:
    case 236U:
    case 492U:
        return config_page - 1U;
    default:
        return UINT16_MAX;
    }
}

__attribute__((noinline)) bool nfc_mfu_prepare_write(const nfc_mfu_access_t *state, uint16_t page_count,
    uint8_t sector, uint16_t page, const uint8_t static_page[4],
    const uint8_t dynamic_page[4], const uint8_t current[4],
    const uint8_t input[4], uint8_t output[4])
{
    if (!state || !input || !output || page >= page_count ||
        (sector == 0U && page < 2U) ||
        !nfc_mfu_page_access(state, page, true))
        return false;
    if (sector == 0U && page >= 3U && page <= 15U) {
        if (!static_page) return false;
        uint16_t locks = (uint16_t)static_page[2] | ((uint16_t)static_page[3] << 8U);
        if ((locks & (1U << page)) != 0U) return false;
    }

    uint16_t config_page = state->enabled ? state->config_page : page_count - 4U;
    uint16_t lock_page = nfc_mfu_dynamic_lock_page(page_count, config_page);
    if (lock_page != UINT16_MAX) {
        uint16_t linear = page + (uint16_t)sector * 256U;
        uint16_t upper = page_count == 492U ? 511U :
                         page_count == 485U ? 479U : config_page - 2U;
        if (linear >= 16U && linear <= upper) {
            if (!dynamic_page) return false;
            uint8_t granularity = (page_count == 41U || page_count == 45U) ? 2U :
                (page_count == 485U || page_count == 492U) ? 32U : 16U;
            uint8_t bit = (linear - 16U) / granularity;
            uint32_t locks = (uint32_t)dynamic_page[0] |
                ((uint32_t)dynamic_page[1] << 8U) | ((uint32_t)dynamic_page[2] << 16U);
            if ((locks & (1UL << bit)) != 0U) return false;
        }
    }

    if (sector == 0U && page == 2U) {
        if (!static_page || !current) return false;
        memcpy(output, current, 4U);
        uint16_t old_locks = (uint16_t)static_page[2] | ((uint16_t)static_page[3] << 8U);
        uint16_t new_locks = (uint16_t)input[2] | ((uint16_t)input[3] << 8U);
        if ((old_locks & 1U) != 0U) new_locks &= ~(1U << 3U);
        if ((old_locks & 2U) != 0U) new_locks &= ~0x03F0U;
        if ((old_locks & 4U) != 0U) new_locks &= ~0xFC00U;
        old_locks |= new_locks;
        output[2] = (uint8_t)old_locks;
        output[3] = (uint8_t)(old_locks >> 8U);
    } else if (sector == 0U && page == 3U) {
        if (!current) return false;
        for (uint8_t i = 0; i < 4U; i++) output[i] = current[i] | input[i];
    } else if (page == lock_page) {
        if (!dynamic_page || !current) return false;
        uint32_t old_locks = (uint32_t)dynamic_page[0] |
            ((uint32_t)dynamic_page[1] << 8U) | ((uint32_t)dynamic_page[2] << 16U) |
            ((uint32_t)dynamic_page[3] << 24U);
        uint32_t new_locks = (uint32_t)input[0] | ((uint32_t)input[1] << 8U) |
            ((uint32_t)input[2] << 16U);
        for (uint8_t i = 0; i < 8U; i++) {
            if ((old_locks & (1UL << (i + 16U))) != 0U)
                new_locks &= ~(3UL << (i * 2U));
        }
        old_locks |= new_locks;
        for (uint8_t i = 0; i < 4U; i++) output[i] = (uint8_t)(old_locks >> (i * 8U));
    } else {
        memcpy(output, input, 4U);
    }
    return true;
}

bool nfc_mfu_info_format(const nfc_mfu_info_t *info, char *out, size_t capacity)
{
    if (!info || !out || capacity == 0U || !info->uid || info->uid_len == 0U ||
        info->uid_len > 10U || !info->pages || info->pages_len < 16U)
        return false;
    size_t used = 0;
    out[0] = '\0';
    char uid[31];
    nfc_uid_fmt(info->uid, info->uid_len, uid, sizeof(uid));
    if (!nfc_mfu_append(out, capacity, &used, "\r\nTag information\r\nType: %s\r\nUID: %s\r\n",
                        info->type ? info->type : "MIFARE Ultralight / NTAG", uid) ||
        !nfc_mfu_append(out, capacity, &used, "Vendor ID: %02X, %s\r\n",
                        info->uid[0], nfc_manufacturer_name(info->uid[0])) ||
        !nfc_mfu_append(out, capacity, &used, "BCC0: %02X\r\nBCC1: %02X\r\n",
                        info->pages[3], info->pages[8]))
        return false;

    const uint8_t *cc = info->pages + 12U;
    if (cc[0] == 0xE1U) {
        uint8_t read = cc[3] >> 4U;
        uint8_t write = cc[3] & 0x0FU;
        if (!nfc_mfu_append(out, capacity, &used,
                "\r\nNDEF Message\r\nCapability container: %02X %02X %02X %02X\r\n"
                "Magic number: %02X\r\nVersion %u.%u\r\nSize: [%02X] - %u bytes\r\n",
                cc[0], cc[1], cc[2], cc[3], cc[0], cc[1] >> 4U, cc[1] & 0x0FU,
                cc[2], (unsigned int)cc[2] * 8U) ||
            !nfc_mfu_append(out, capacity, &used, "Access read: [%02X] - %s\r\n",
                            read, nfc_mfu_access(read, true)) ||
            !nfc_mfu_append(out, capacity, &used, "Access write: [%02X] - %s\r\n",
                            write, nfc_mfu_access(write, false)))
            return false;
    }

    if (info->counters && info->counter_count > 0U) {
        if (!nfc_mfu_append(out, capacity, &used, "\r\nTag counters\r\n")) return false;
        for (uint8_t i = 0; i < info->counter_count && i < 3U; i++) {
            const uint8_t *counter = info->counters + (size_t)i * 3U;
            uint32_t value = (uint32_t)counter[0] | ((uint32_t)counter[1] << 8U) |
                             ((uint32_t)counter[2] << 16U);
            uint8_t index = info->counter_first + i;
            if (!nfc_mfu_append(out, capacity, &used,
                    "Counter [%u]: %02X%02X%02X Value: %lu\r\n", index,
                    counter[0], counter[1], counter[2], (unsigned long)value)) return false;
            if (info->tearing && !nfc_mfu_append(out, capacity, &used,
                    "Tearing [%u]: [%02X] %s\r\n", index, info->tearing[i],
                    info->tearing[i] == 0xBDU ? "(ok)" : "")) return false;
        }
    }
    if (info->signature && info->signature_len >= 32U) {
        if (!nfc_mfu_append(out, capacity, &used, "\r\nTag signature\r\nECC signature: "))
            return false;
        for (uint8_t i = 0; i < 32U; i++) {
            if (!nfc_mfu_append(out, capacity, &used, "%02X", info->signature[i]))
                return false;
        }
        if (!nfc_mfu_append(out, capacity, &used, "\r\n")) return false;
    }
    if (info->version && info->version_len >= 8U) {
        const uint8_t *v = info->version;
        if (v[6] > 0x1FU) return false;
        uint32_t min_size = 1UL << (v[6] >> 1U);
        uint32_t max_size = 1UL << ((v[6] >> 1U) + 1U);
        if (!nfc_mfu_append(out, capacity, &used,
                "\r\nTag Version\r\nVendor ID: %02X, %s\r\nProduct type: %02X\r\n",
                v[1], nfc_manufacturer_name(v[1]), v[2]) ||
            !nfc_mfu_append(out, capacity, &used, "Protocol type: %02X%s\r\n",
                            v[7], v[7] == 3U ? ", ISO14443-3 Compliant" : "") ||
            !nfc_mfu_append(out, capacity, &used, "Product subtype: [%02X], %s\r\n",
                            v[3], v[3] == 1U ? "17 pF" : "50pF") ||
            !nfc_mfu_append(out, capacity, &used,
                            "Major version: %02X\r\nMinor version: %02X\r\nSize: ", v[4], v[5]))
            return false;
        if ((v[6] & 1U) == 0U) {
            if (!nfc_mfu_append(out, capacity, &used, "[%02X], (%lu bytes)\r\n",
                                v[6], (unsigned long)min_size)) return false;
        } else if (!nfc_mfu_append(out, capacity, &used, "[%02X], (%lu <-> %lu bytes)\r\n",
                                   v[6], (unsigned long)min_size, (unsigned long)max_size))
            return false;
    }
    return true;
}
