/* See COPYING.txt for license details. */

#include "m1_ota_assets.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ff.h"
#include "m1_file_util.h"
#include "m1_wdt_hw.h"

#define OTA_ZIP_LOCAL_SIZE 30U
#define OTA_ASSET_PATH_MAX 128U
#define OTA_ASSET_CHUNK_SIZE 256U
#define OTA_ASSET_MAX_ZIP_SIZE (1024UL * 1024UL)
#define OTA_ASSET_ROOT "0:/"
#define OTA_ASSET_TEMP_PATH OTA_ASSET_ROOT "t"
#define OTA_ASSET_BACKUP_PATH OTA_ASSET_ROOT "b"

extern uint32_t espnow_ft_crc32(uint32_t crc, const uint8_t *data, size_t len);

static uint16_t ota_le16(const uint8_t *data)
{
    return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
}

static uint32_t ota_le32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

bool m1_ota_assets_essential_url(const char *firmware_url, char *output, size_t output_size)
{
    static const char name[] = "m1-assets-essential.zip";
    if (!firmware_url || !output)
        return false;
    const char *slash = strrchr(firmware_url, '/');
    if (!slash)
        return false;
    size_t prefix = (size_t)(slash - firmware_url) + 1U;
    if (prefix + sizeof(name) > output_size)
        return false;
    memcpy(output, firmware_url, prefix);
    memcpy(output + prefix, name, sizeof(name));
    return true;
}

static int ota_asset_path_kind(const char *path)
{
    if (!path[0] || path[0] == '/' || path[strlen(path) - 1U] == '/')
        return -1;
    const char *part = path;
    for (const char *p = path;; p++) {
        if (*p == '\\' || *p == ':')
            return -1;
        if (*p == '/' || *p == '\0') {
            size_t length = (size_t)(p - part);
            if (length == 0U || (length == 1U && part[0] == '.') ||
                (length == 2U && part[0] == '.' && part[1] == '.'))
                return -1;
            if (*p == '\0')
                break;
            part = p + 1;
        }
    }
    if (strncmp(path, "SOURCES/", 8U) == 0)
        return 0;
    if (strncmp(path, "apps/", 5U) == 0 || strncmp(path, "NFC/", 4U) == 0 ||
        strncmp(path, "IR/Universal/", 13U) == 0 ||
        strcmp(path, "SubGHz/models_db/models.txt") == 0)
        return 1;
    return -1;
}

static bool ota_read(FIL *file, uint32_t offset, void *data, uint16_t size)
{
    UINT read = 0;
    m1_wdt_reset();
    return f_lseek(file, offset) == FR_OK && f_read(file, data, size, &read) == FR_OK &&
           read == size;
}

static bool ota_open(FIL *output, const char *path,
                     char *destination, size_t destination_size)
{
    if (snprintf(destination, destination_size, OTA_ASSET_ROOT "%s", path) >=
        (int)destination_size)
        return false;
    for (char *p = destination + sizeof(OTA_ASSET_ROOT) - 1U; *p; p++) {
        if (*p != '/')
            continue;
        *p = '\0';
        FRESULT result = f_mkdir(destination);
        *p = '/';
        if (result != FR_OK && result != FR_EXIST)
            return false;
    }
    return f_open(output, OTA_ASSET_TEMP_PATH, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
}

static bool ota_close(FIL *output, const char *temporary, const char *destination, bool commit)
{
    if (f_close(output) != FR_OK)
        commit = false;
    if (commit)
        return fs_replace_file(temporary, destination, OTA_ASSET_BACKUP_PATH);
    f_unlink(temporary);
    return false;
}

static bool ota_install_entry(FIL *archive, const char *path,
                              uint32_t offset, uint32_t size, uint32_t expected_crc)
{
    FIL output;
    char destination[OTA_ASSET_PATH_MAX + sizeof(OTA_ASSET_ROOT)];
    if (!ota_open(&output, path, destination, sizeof(destination)))
        return false;
    uint32_t crc = 0;
    uint32_t position = 0;
    bool valid = true;
    while (position < size) {
        uint8_t data[OTA_ASSET_CHUNK_SIZE];
        UINT written = 0;
        uint16_t chunk = size - position > sizeof(data) ?
                         sizeof(data) : (uint16_t)(size - position);
        if (!ota_read(archive, offset + position, data, chunk) ||
            f_write(&output, data, chunk, &written) != FR_OK || written != chunk) {
            valid = false;
            break;
        }
        crc = espnow_ft_crc32(crc, data, chunk);
        position += chunk;
    }
    valid = valid && crc == expected_crc;
    return ota_close(&output, OTA_ASSET_TEMP_PATH, destination, valid);
}

bool m1_ota_assets_install(const char *zip_path)
{
    FIL archive;
    uint8_t header[OTA_ZIP_LOCAL_SIZE];
    uint32_t offset = 0;
    uint8_t count = 0;
    if (f_open(&archive, zip_path, FA_READ) != FR_OK)
        return false;
    uint32_t zip_size = f_size(&archive);
    bool valid = zip_size >= OTA_ZIP_LOCAL_SIZE + 22U &&
                 zip_size <= OTA_ASSET_MAX_ZIP_SIZE;

    while (valid && offset <= zip_size && zip_size - offset >= OTA_ZIP_LOCAL_SIZE) {
        if (!ota_read(&archive, offset, header, sizeof(header))) {
            valid = false;
            break;
        }
        uint32_t signature = ota_le32(header);
        if (signature == 0x02014B50UL)
            break;
        if (signature != 0x04034B50UL || ota_le16(header + 6) != 0U ||
            ota_le16(header + 8) != 0U) {
            valid = false;
            break;
        }

        uint16_t name_size = ota_le16(header + 26);
        uint32_t size = ota_le32(header + 22);
        uint32_t data_relative = OTA_ZIP_LOCAL_SIZE + (uint32_t)name_size +
                                 ota_le16(header + 28);
        if (name_size == 0U || name_size >= OTA_ASSET_PATH_MAX ||
            size != ota_le32(header + 18) || data_relative > zip_size - offset) {
            valid = false;
            break;
        }
        uint32_t data_offset = offset + data_relative;
        if (size > zip_size - data_offset) {
            valid = false;
            break;
        }

        char path[OTA_ASSET_PATH_MAX];
        if (!ota_read(&archive, offset + OTA_ZIP_LOCAL_SIZE, path, name_size)) {
            valid = false;
            break;
        }
        path[name_size] = '\0';
        int kind = ota_asset_path_kind(path);
        if (kind < 0 || (kind > 0 &&
            !ota_install_entry(&archive, path, data_offset, size,
                               ota_le32(header + 14)))) {
            valid = false;
            break;
        }
        count |= (uint8_t)kind;
        offset = data_offset + size;
    }

    valid = valid && ota_le32(header) == 0x02014B50UL && count > 0U;
    f_close(&archive);
    f_unlink(zip_path);
    return valid;
}
