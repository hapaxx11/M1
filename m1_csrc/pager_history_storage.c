/* See COPYING.txt for license details. */

#include "pager_history_storage.h"

#include "ff.h"
#include "pager_history_format.h"

#include <string.h>

#ifndef PAGER_HISTORY_PATH
#define PAGER_HISTORY_PATH "0:/SUBGHZ/pager_history.dat"
#define PAGER_HISTORY_TEMP_PATH "0:/SUBGHZ/pager_history.tmp"
#define PAGER_HISTORY_BACKUP_PATH "0:/SUBGHZ/pager_history.bak"
#endif

static bool history_read_file(FIL *file, pocsag_history_t *history)
{
    pocsag_history_t loaded;
    pocsag_history_reset(&loaded);
    char line[PAGER_HISTORY_LINE_MAX];
    bool valid = f_gets(line, sizeof(line), file) != NULL &&
                 strcmp(line, PAGER_HISTORY_HEADER) == 0;
    while (valid && f_gets(line, sizeof(line), file) != NULL)
    {
        const size_t length = strlen(line);
        if ((length == sizeof(line) - 1U && line[length - 1U] != '\n') ||
            length == 0U)
        {
            valid = false;
            break;
        }
        pager_message_t message;
        if (!pager_history_parse_entry(line, &message))
        {
            valid = false;
            break;
        }
        const uint8_t restored_index = loaded.next;
        if (pocsag_history_add(&loaded, &message, message.frequency_hz))
            loaded.entries[restored_index].repeat_count = message.repeat_count;
    }
    const bool read_ok = f_error(file) == 0;
    if (f_close(file) != FR_OK || !read_ok)
        valid = false;
    if (valid && history != NULL)
        *history = loaded;
    return valid;
}

static bool history_recover_backup(void)
{
    FIL file;
    FRESULT result = f_open(&file, PAGER_HISTORY_PATH, FA_READ);
    if (result == FR_OK)
        return f_close(&file) == FR_OK;
    if (result != FR_NO_FILE)
        return false;
    result = f_open(&file, PAGER_HISTORY_BACKUP_PATH, FA_READ);
    if (result == FR_NO_FILE)
        return true;
    if (result != FR_OK || !history_read_file(&file, NULL))
        return false;
    return f_rename(PAGER_HISTORY_BACKUP_PATH, PAGER_HISTORY_PATH) == FR_OK;
}

bool pager_history_storage_load(pocsag_history_t *history)
{
    if (history == NULL || !history_recover_backup())
        return false;
    FIL file;
    if (f_open(&file, PAGER_HISTORY_PATH, FA_READ) != FR_OK)
        return false;
    return history_read_file(&file, history);
}

bool pager_history_storage_save(const pocsag_history_t *history)
{
    if (history == NULL || history->count > POCSAG_HISTORY_CAPACITY ||
        !history_recover_backup())
        return false;
    (void)f_unlink(PAGER_HISTORY_TEMP_PATH);
    FIL file;
    if (f_open(&file, PAGER_HISTORY_TEMP_PATH, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
        return false;

    bool valid = f_puts(PAGER_HISTORY_HEADER, &file) >= 0;
    for (uint8_t oldest = 0; valid && oldest < history->count; oldest++)
    {
        const uint8_t newest_index = (uint8_t)(history->count - 1U - oldest);
        const pocsag_message_t *message = pocsag_history_get(history, newest_index);
        char line[PAGER_HISTORY_LINE_MAX];
        valid = message != NULL &&
                pager_history_format_entry(message, line, sizeof(line)) &&
                f_puts(line, &file) >= 0;
    }
    if (valid && f_sync(&file) != FR_OK)
        valid = false;
    if (f_close(&file) != FR_OK)
        valid = false;
    if (!valid)
    {
        (void)f_unlink(PAGER_HISTORY_TEMP_PATH);
        return false;
    }

    FRESULT previous = f_open(&file, PAGER_HISTORY_PATH, FA_READ);
    if (previous != FR_OK && previous != FR_NO_FILE)
    {
        (void)f_unlink(PAGER_HISTORY_TEMP_PATH);
        return false;
    }
    const bool had_previous = previous == FR_OK;
    if (had_previous && f_close(&file) != FR_OK)
    {
        (void)f_unlink(PAGER_HISTORY_TEMP_PATH);
        return false;
    }
    (void)f_unlink(PAGER_HISTORY_BACKUP_PATH);
    if (had_previous && f_rename(PAGER_HISTORY_PATH, PAGER_HISTORY_BACKUP_PATH) != FR_OK)
    {
        (void)f_unlink(PAGER_HISTORY_TEMP_PATH);
        return false;
    }
    if (f_rename(PAGER_HISTORY_TEMP_PATH, PAGER_HISTORY_PATH) != FR_OK)
    {
        if (had_previous)
            (void)f_rename(PAGER_HISTORY_BACKUP_PATH, PAGER_HISTORY_PATH);
        (void)f_unlink(PAGER_HISTORY_TEMP_PATH);
        return false;
    }
    (void)f_unlink(PAGER_HISTORY_BACKUP_PATH);
    return true;
}
