/* See COPYING.txt for license details. */

#include "app_file_browser.h"
#include "m1_games.h"
#include "m1_button_bar.h"
#include <stdio.h>
#include <string.h>

#define APP_FILE_MAX_ENTRIES 256u
#define APP_FILE_NAME_MAX 192u
#define APP_FILE_HIDDEN_SYSTEM_ATTRIB 0x06u

static bool app_file_extension_matches(const char *name, const char *extensions)
{
    if (!extensions || !extensions[0])
        return true;
    const size_t name_len = strlen(name);
    const char *extension = extensions;
    for (;;) {
        const char *end = strchr(extension, '|');
        const size_t ext_len = end ? (size_t)(end - extension) : strlen(extension);
        if (name_len >= ext_len) {
            const char *tail = name + name_len - ext_len;
            size_t i = 0;
            while (i < ext_len) {
                char a = tail[i];
                char b = extension[i];
                if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
                if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
                if (a != b)
                    break;
                i++;
            }
            if (i == ext_len)
                return true;
        }
        if (!end)
            return false;
        extension = end + 1;
    }
}

static uint16_t app_file_count(const char *dir, const char *extension)
{
    char name[APP_FILE_NAME_MAX];
    uint16_t index = 0;
    uint16_t count = 0;
    uint8_t attrib = 0;
    while (index < APP_FILE_MAX_ENTRIES &&
           m1app_dir_read(dir, index++, name, sizeof(name), &attrib, NULL)) {
        if ((attrib & APP_FILE_HIDDEN_SYSTEM_ATTRIB) == 0 &&
            app_file_extension_matches(name, extension))
            count++;
    }
    return count;
}

static bool app_file_at(const char *dir, const char *extension,
                        uint16_t wanted, char *name, uint16_t name_max)
{
    uint16_t index = 0;
    uint16_t matched = 0;
    uint8_t attrib = 0;
    while (index < APP_FILE_MAX_ENTRIES &&
           m1app_dir_read(dir, index++, name, name_max, &attrib, NULL)) {
        if ((attrib & APP_FILE_HIDDEN_SYSTEM_ATTRIB) != 0 ||
            !app_file_extension_matches(name, extension))
            continue;
        if (matched++ == wanted)
            return true;
    }
    return false;
}

static void app_file_draw(const char *dir, const char *name,
                          uint16_t selected, uint16_t count)
{
    char position[20];
    snprintf(position, sizeof(position), "%u/%u", selected + 1u, count);
    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    u8g2_DrawStr(&m1_u8g2, 2, 10, dir ? dir : "0:/");
    u8g2_DrawStr(&m1_u8g2, 2, 26, name);
    u8g2_DrawStr(&m1_u8g2, 2, 42, position);
    m1_button_bar_draw(arrowleft_8x8, "Prev", ok_circle_8x8, "Open",
                       arrowright_8x8, "Next");
    m1_u8g2_nextpage();
}

bool app_file_browser_pick(const char *dir, const char *extension,
                           char *out_path, uint16_t out_max)
{
    if (!out_path || out_max == 0u)
        return false;
    if (!dir)
        dir = "0:/";
    const uint16_t count = app_file_count(dir, extension);
    if (count == 0u) {
        app_file_draw(dir, "No files", 0, 0);
        while (game_poll_button(250) != GAME_BTN_BACK) {}
        return false;
    }

    uint16_t selected = 0;
    char name[APP_FILE_NAME_MAX];
    for (;;) {
        if (!app_file_at(dir, extension, selected, name, sizeof(name)))
            return false;
        app_file_draw(dir, name, selected, count);
        const game_button_t btn = game_poll_button(250);
        if (btn == GAME_BTN_BACK)
            return false;
        if (btn == GAME_BTN_UP)
            selected = selected == 0u ? count - 1u : selected - 1u;
        else if (btn == GAME_BTN_DOWN || btn == GAME_BTN_RIGHT)
            selected = (selected + 1u) % count;
        else if (btn == GAME_BTN_LEFT)
            selected = selected == 0u ? count - 1u : selected - 1u;
        else if (btn == GAME_BTN_OK) {
            const int written = snprintf(out_path, out_max, "%s/%s", dir, name);
            return written >= 0 && (uint16_t)written < out_max;
        }
    }
}
