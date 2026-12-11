/* See COPYING.txt for license details. */

#include "subghz_hitag2_key_store.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>

#define STORE_TMP_PATH "0:/SUBGHZ/assets/hitag2_keys.tmp"
#define STORE_BAK_PATH "0:/SUBGHZ/assets/hitag2_keys.bak"
#define STORE_LINE_MAX 96u

static bool store_recover_backup(void)
{
    FIL file;
    FRESULT result = f_open(&file, SUBGHZ_HITAG2_KEY_STORE_PATH, FA_READ);
    if (result == FR_OK)
        return f_close(&file) == FR_OK;
    if (result != FR_NO_FILE)
        return false;
    result = f_open(&file, STORE_BAK_PATH, FA_READ);
    if (result == FR_NO_FILE)
        return true;
    if (result != FR_OK)
        return false;
    if (f_close(&file) != FR_OK)
        return false;
    return f_rename(STORE_BAK_PATH, SUBGHZ_HITAG2_KEY_STORE_PATH) == FR_OK;
}

bool subghz_hitag2_key_store_lookup(const char *protocol, uint32_t uid,
                                    uint32_t counter, uint8_t button,
                                    uint32_t hop, uint8_t key_out[6],
                                    uint32_t *epoch_out)
{
    const SubGhzHitag2KeyOrder order = subghz_hitag2_key_protocol_order(protocol);
    if (order == HITAG2_KEY_ORDER_UNKNOWN || !store_recover_backup())
        return false;
    FIL file;
    if (f_open(&file, SUBGHZ_HITAG2_KEY_STORE_PATH, FA_READ) != FR_OK)
        return false;

    bool found = false;
    char line[STORE_LINE_MAX];
    while (f_gets(line, sizeof(line), &file))
    {
        uint32_t record_uid;
        SubGhzHitag2KeyRecord record;
        if (!subghz_hitag2_key_parse_line(line, &record_uid, &record) ||
            record_uid != uid)
            continue;
        found = subghz_hitag2_key_verify(
            &record, order, uid, counter, button, hop,
            order == HITAG2_KEY_ORDER_STANDARD ? 8u : 1u,
            key_out, epoch_out);
        break;
    }
    f_close(&file);
    return found;
}

static bool store_puts(FIL *file, const char *text)
{
    const size_t len = strlen(text);
    if (f_puts(text, file) < 0)
        return false;
    return (len > 0 && text[len - 1] == '\n') || f_puts("\r\n", file) >= 0;
}

bool subghz_hitag2_key_store_save(uint32_t uid, const uint8_t standard_key[6],
                                  uint32_t epoch,
                                  SubGhzHitag2KeyOrder order)
{
    if (!standard_key || uid == 0 || uid == UINT32_MAX ||
        order == HITAG2_KEY_ORDER_UNKNOWN)
        return false;
    FRESULT dir = f_mkdir("0:/SUBGHZ/assets");
    if (dir != FR_OK && dir != FR_EXIST)
        return false;
    if (!store_recover_backup())
        return false;

    SubGhzHitag2KeyRecord replacement = {.has_key = true,
                                         .epoch = epoch & HITAG2_KEY_EPOCH_MASK};
    if (order == HITAG2_KEY_ORDER_FIAT_BCM)
        subghz_hitag2_key_rotate(standard_key, replacement.key);
    else
        memcpy(replacement.key, standard_key, 6);

    FIL input;
    const FRESULT input_result = f_open(&input, SUBGHZ_HITAG2_KEY_STORE_PATH, FA_READ);
    if (input_result != FR_OK && input_result != FR_NO_FILE)
        return false;
    const bool have_input = input_result == FR_OK;
    FIL output;
    if (f_open(&output, STORE_TMP_PATH, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
    {
        if (have_input)
            f_close(&input);
        return false;
    }

    bool ok = true;
    bool written = false;
    char line[STORE_LINE_MAX];
    if (!have_input)
        ok = store_puts(&output, "# Flipper Hitag2 UID keys\n# UID KEY EPOCH SEED\n");
    while (ok && have_input && f_gets(line, sizeof(line), &input))
    {
        uint32_t record_uid;
        SubGhzHitag2KeyRecord record;
        if (subghz_hitag2_key_parse_line(line, &record_uid, &record) &&
            record_uid == uid)
        {
            if (!replacement.has_seed && record.has_seed)
            {
                replacement.has_seed = true;
                replacement.seed = record.seed;
            }
            if (!written)
            {
                char formatted[64];
                subghz_hitag2_key_format_line(formatted, sizeof(formatted), uid,
                                              &replacement);
                ok = store_puts(&output, formatted);
                written = true;
            }
            continue;
        }
        ok = store_puts(&output, line);
    }
    if (ok && !written)
    {
        char formatted[64];
        subghz_hitag2_key_format_line(formatted, sizeof(formatted), uid,
                                      &replacement);
        ok = store_puts(&output, formatted);
    }
    if (have_input && f_error(&input) != 0)
        ok = false;
    if (have_input)
    {
        const bool read_ok = f_error(&input) == 0;
        ok = f_close(&input) == FR_OK && read_ok && ok;
    }
    ok = f_close(&output) == FR_OK && ok;
    if (ok)
    {
        (void)f_unlink(STORE_BAK_PATH);
        if (have_input)
            ok = f_rename(SUBGHZ_HITAG2_KEY_STORE_PATH, STORE_BAK_PATH) == FR_OK;
        if (ok)
            ok = f_rename(STORE_TMP_PATH, SUBGHZ_HITAG2_KEY_STORE_PATH) == FR_OK;
        if (ok)
            (void)f_unlink(STORE_BAK_PATH);
        else if (have_input)
            (void)f_rename(STORE_BAK_PATH, SUBGHZ_HITAG2_KEY_STORE_PATH);
    }
    if (!ok)
        (void)f_unlink(STORE_TMP_PATH);
    return ok;
}
