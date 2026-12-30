/* See COPYING.txt for license details. */

#include "nfc_mfc_key_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "main.h"
#include "m1_button_bar.h"
#include "m1_display.h"
#include "m1_file_browser.h"
#include "m1_settings.h"
#include "m1_virtual_kb.h"
#include "mfc_layout.h"
#include "nfc_fileio.h"
#include "uiView.h"

#define MFC_USER_DICT_PATH   "NFC/system/mf_classic_dict_user.nfc"
#define MFC_USER_DICT_TEMP   "NFC/system/mf_classic_dict_user.tmp"
#define MFC_USER_DICT_BACKUP "NFC/system/mf_classic_dict_user.bak"
#define MFC_USER_KEY_LIMIT   512U

static bool mfc_user_dict_ensure_dirs(void)
{
    if (!m1_fb_check_existence("0:/NFC") && m1_fb_make_dir("0:/NFC") != 0) return false;
    return m1_fb_check_existence("0:/NFC/system") || m1_fb_make_dir("0:/NFC/system") == 0;
}

static bool mfc_prompt_key(uint8_t key[MFC_KEY_BYTES])
{
    char text[16] = "FFFFFFFFFFFF";
    if (m1_vkbs_get_data("MFC Key", text) == 0) return false;
    if (!mfc_parse_key_line(text, key)) {
        m1_message_box(&m1_u8g2, "Invalid MFC key", "Enter 6 hex bytes", NULL,
                       "BACK to return");
        return false;
    }
    return true;
}

static void mfc_user_key_add(void)
{
    uint8_t key[MFC_KEY_BYTES];
    if (!mfc_prompt_key(key)) return;
    if (!mfc_user_dict_ensure_dirs()) {
        m1_message_box(&m1_u8g2, "MFC Keys", "Cannot create NFC/system", NULL,
                       "BACK to return");
        return;
    }

    nfcfio_t io;
    char line[32];
    bool opened = nfcfio_open_read(&io, MFC_USER_DICT_PATH) != 0;
    while (opened && nfcfio_getline(&io, line, sizeof(line)) >= 0) {
        uint8_t existing[MFC_KEY_BYTES];
        if (mfc_parse_key_line(line, existing) &&
            memcmp(existing, key, sizeof(key)) == 0) {
            nfcfio_close(&io);
            m1_message_box(&m1_u8g2, "MFC Keys", "Key already saved", NULL,
                           "BACK to return");
            return;
        }
    }
    if (opened) nfcfio_close(&io);

    char text[MFC_KEY_BYTES * 2U + 1U];
    char record[MFC_KEY_BYTES * 2U + 3U];
    mfc_format_key_line(key, text);
    memcpy(record, text, MFC_KEY_BYTES * 2U);
    record[12] = '\r';
    record[13] = '\n';
    record[14] = '\0';
    FIL file;
    UINT written = 0;
    opened = f_open(&file, MFC_USER_DICT_PATH, FA_OPEN_APPEND | FA_WRITE) == FR_OK;
    bool ok = opened && f_write(&file, record, 14, &written) == FR_OK && written == 14;
    if (opened && f_close(&file) != FR_OK) ok = false;
    m1_message_box(&m1_u8g2, "MFC Keys", ok ? "Key saved" : "Could not save key",
                   ok ? "Used on next MFC read" : "Check SD card", "BACK to return");
}

static uint8_t *mfc_user_keys_load(uint16_t *count)
{
    *count = 0;
    nfcfio_t io;
    if (!nfcfio_open_read(&io, MFC_USER_DICT_PATH)) return NULL;
    uint16_t total = 0;
    uint8_t key[MFC_KEY_BYTES];
    char line[32];
    while (nfcfio_getline(&io, line, sizeof(line)) >= 0) {
        if (!mfc_parse_key_line(line, key)) continue;
        if (total >= MFC_USER_KEY_LIMIT) {
            nfcfio_close(&io);
            return NULL;
        }
        total++;
    }
    nfcfio_close(&io);
    if (total == 0) return NULL;

    /* At most 3,072 heap bytes for the bounded 512-key picker. */
    uint8_t *keys = malloc((size_t)total * MFC_KEY_BYTES);
    if (!keys) return NULL;
    if (!nfcfio_open_read(&io, MFC_USER_DICT_PATH)) {
        free(keys);
        return NULL;
    }
    uint16_t loaded = 0;
    while (loaded < total && nfcfio_getline(&io, line, sizeof(line)) >= 0) {
        if (!mfc_parse_key_line(line, key)) continue;
        memcpy(keys + (size_t)loaded * MFC_KEY_BYTES, key, MFC_KEY_BYTES);
        loaded++;
    }
    nfcfio_close(&io);
    if (loaded != total) {
        free(keys);
        return NULL;
    }
    *count = total;
    return keys;
}

static void mfc_user_key_draw(bool deleting, uint16_t index, uint16_t count,
                              const uint8_t key[MFC_KEY_BYTES])
{
    char line[32];
    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
    u8g2_DrawStr(&m1_u8g2, 4, 12, deleting ? "Delete MFC Key" : "MFC User Keys");
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    snprintf(line, sizeof(line), "Key %u of %u", (unsigned)(index + 1U), (unsigned)count);
    u8g2_DrawStr(&m1_u8g2, 4, 28, line);
    if (settings_show_key_blocks()) {
        char text[MFC_KEY_BYTES * 2U + 1U];
        mfc_format_key_line(key, text);
        u8g2_DrawStr(&m1_u8g2, 4, 42, text);
    } else {
        u8g2_DrawStr(&m1_u8g2, 4, 42, "Key text hidden");
    }
    if (deleting) m1_draw_bottom_bar(&m1_u8g2, NULL, NULL, "Delete", arrowright_8x8);
    m1_u8g2_nextpage();
}

static bool mfc_user_key_pick(uint8_t selected[MFC_KEY_BYTES])
{
    uint16_t count;
    uint8_t *keys = mfc_user_keys_load(&count);
    if (!keys) {
        m1_message_box(&m1_u8g2, "MFC Keys", "No user keys found", "Add a key first",
                       "BACK to return");
        return false;
    }
    uint16_t index = 0;
    bool picked = false;
    mfc_user_key_draw(true, index, count, keys);
    for (;;) {
        S_M1_Main_Q_t q_item;
        S_M1_Buttons_Status bs;
        if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) != pdTRUE ||
            q_item.q_evt_type != Q_EVENT_KEYPAD ||
            xQueueReceive(button_events_q_hdl, &bs, 0) != pdTRUE)
            continue;
        if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) break;
        if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK) {
            index = (index + count - 1U) % count;
            mfc_user_key_draw(true, index, count, keys + (size_t)index * MFC_KEY_BYTES);
        } else if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK) {
            index = (index + 1U) % count;
            mfc_user_key_draw(true, index, count, keys + (size_t)index * MFC_KEY_BYTES);
        } else if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK ||
                   bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK) {
            char line[24];
            snprintf(line, sizeof(line), "Key %u of %u", (unsigned)(index + 1U),
                     (unsigned)count);
            if (m1_message_box_choice(&m1_u8g2, "Delete MFC key?", line, NULL,
                                      "Cancel\nDelete") != 2) {
                mfc_user_key_draw(true, index, count, keys + (size_t)index * MFC_KEY_BYTES);
                continue;
            }
            memcpy(selected, keys + (size_t)index * MFC_KEY_BYTES, MFC_KEY_BYTES);
            picked = true;
            break;
        }
    }
    memset(keys, 0, (size_t)count * MFC_KEY_BYTES);
    free(keys);
    return picked;
}

static void mfc_user_keys_view(void)
{
    uint16_t count;
    uint8_t *keys = mfc_user_keys_load(&count);
    if (!keys) {
        m1_message_box(&m1_u8g2, "MFC Keys", "No user keys found", "Add a key first",
                       "BACK to return");
        return;
    }
    uint16_t index = 0;
    mfc_user_key_draw(false, index, count, keys);
    for (;;) {
        S_M1_Main_Q_t q_item;
        S_M1_Buttons_Status bs;
        if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) != pdTRUE ||
            q_item.q_evt_type != Q_EVENT_KEYPAD ||
            xQueueReceive(button_events_q_hdl, &bs, 0) != pdTRUE)
            continue;
        if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) break;
        if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
            index = (index + count - 1U) % count;
        else if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
            index = (index + 1U) % count;
        else
            continue;
        mfc_user_key_draw(false, index, count, keys + (size_t)index * MFC_KEY_BYTES);
    }
    memset(keys, 0, (size_t)count * MFC_KEY_BYTES);
    free(keys);
}

static bool mfc_user_key_delete(const uint8_t target[MFC_KEY_BYTES])
{
    FIL input, output;
    bool input_open = f_open(&input, MFC_USER_DICT_PATH, FA_READ) == FR_OK;
    if (!input_open) return false;
    bool output_open = f_open(&output, MFC_USER_DICT_TEMP,
                              FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
    bool ok = output_open;
    char line[32];
    while (ok && f_gets(line, sizeof(line), &input)) {
        uint8_t key[MFC_KEY_BYTES];
        if (mfc_parse_key_line(line, key) && memcmp(key, target, MFC_KEY_BYTES) == 0)
            continue;
        ok = f_puts(line, &output) >= 0;
    }
    if (f_close(&input) != FR_OK) ok = false;
    if (output_open && f_close(&output) != FR_OK) ok = false;
    if (!ok) {
        f_unlink(MFC_USER_DICT_TEMP);
        return false;
    }

    f_unlink(MFC_USER_DICT_BACKUP);
    ok = f_rename(MFC_USER_DICT_PATH, MFC_USER_DICT_BACKUP) == FR_OK;
    if (ok) ok = f_rename(MFC_USER_DICT_TEMP, MFC_USER_DICT_PATH) == FR_OK;
    if (!ok) {
        f_rename(MFC_USER_DICT_BACKUP, MFC_USER_DICT_PATH);
        f_unlink(MFC_USER_DICT_TEMP);
        return false;
    }
    f_unlink(MFC_USER_DICT_BACKUP);
    return true;
}

void nfc_tool_mfc_keys(void)
{
    static const char *options[] = {"Add Key", "View Keys", "Delete Key"};
    m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
    m1_gui_submenu_update(options, 3, 0, X_MENU_UPDATE_RESET);
    for (;;) {
        S_M1_Main_Q_t q_item;
        S_M1_Buttons_Status bs;
        if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) != pdTRUE ||
            q_item.q_evt_type != Q_EVENT_KEYPAD ||
            xQueueReceive(button_events_q_hdl, &bs, 0) != pdTRUE)
            continue;
        if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) break;
        if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK) {
            m1_gui_submenu_update(options, 3, 0, X_MENU_UPDATE_MOVE_UP);
            continue;
        }
        if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK) {
            m1_gui_submenu_update(options, 3, 0, X_MENU_UPDATE_MOVE_DOWN);
            continue;
        }
        if (bs.event[BUTTON_OK_KP_ID] != BUTTON_EVENT_CLICK) continue;
        uint8_t selected = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE);
        if (selected == 0) {
            mfc_user_key_add();
        } else if (selected == 1) {
            mfc_user_keys_view();
        } else {
            uint8_t key[MFC_KEY_BYTES];
            if (mfc_user_key_pick(key)) {
                m1_message_box(&m1_u8g2, "MFC Keys",
                               mfc_user_key_delete(key) ? "Key deleted" : "Delete failed",
                               NULL, "BACK to return");
            }
            memset(key, 0, sizeof(key));
        }
        m1_gui_submenu_update(options, 3, 0, X_MENU_UPDATE_REFRESH);
    }
}
