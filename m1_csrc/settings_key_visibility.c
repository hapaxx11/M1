/* See COPYING.txt for license details. */

#include "settings_key_visibility.h"

#include <stdio.h>
#include <string.h>

#define SHOW_KEY_BLOCKS_KEY "show_keyblocks="
#define SHOW_KEY_BLOCKS_KEY_LEN 15U

static bool s_show_key_blocks;

bool settings_show_key_blocks(void)
{
    return s_show_key_blocks;
}

void settings_set_show_key_blocks(bool enabled)
{
    s_show_key_blocks = enabled;
}

bool settings_show_key_blocks_load(const char *text)
{
    const char *line = text;

    s_show_key_blocks = false;
    while (line != NULL && *line != '\0')
    {
        if (strncmp(line, SHOW_KEY_BLOCKS_KEY, SHOW_KEY_BLOCKS_KEY_LEN) == 0)
        {
            const char value = line[SHOW_KEY_BLOCKS_KEY_LEN];
            const char end = (value == '0' || value == '1')
                ? line[SHOW_KEY_BLOCKS_KEY_LEN + 1U] : '\0';
            if ((value == '0' || value == '1') &&
                (end == '\r' || end == '\n' || end == '\0'))
            {
                s_show_key_blocks = value == '1';
                return true;
            }
            return false;
        }
        line = strchr(line, '\n');
        if (line != NULL) line++;
    }
    return false;
}

bool settings_show_key_blocks_save(char *buf, size_t buf_size)
{
    if (buf == NULL) return false;
    const int len = snprintf(buf, buf_size, SHOW_KEY_BLOCKS_KEY "%d\n",
                             s_show_key_blocks ? 1 : 0);
    return len == (int)(SETTINGS_SHOW_KEY_BLOCKS_LINE_SIZE - 1U) &&
           buf_size >= SETTINGS_SHOW_KEY_BLOCKS_LINE_SIZE;
}
