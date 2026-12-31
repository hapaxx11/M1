/* See COPYING.txt for license details. */

#include "text_scroll.h"

#include <stdio.h>
#include <string.h>

#define TEXT_SCROLL_KEY "text_scroll="
#define TEXT_SCROLL_KEY_LEN 12U

static bool s_marquee = true;

bool text_scroll_marquee(void)
{
    return s_marquee;
}

void text_scroll_set_marquee(bool enabled)
{
    s_marquee = enabled;
}

bool text_scroll_load(const char *text)
{
    const char *line = text;

    s_marquee = true;
    while (line != NULL && *line != '\0')
    {
        if (strncmp(line, TEXT_SCROLL_KEY, TEXT_SCROLL_KEY_LEN) == 0)
        {
            const char value = line[TEXT_SCROLL_KEY_LEN];
            const char end = (value == '0' || value == '1')
                ? line[TEXT_SCROLL_KEY_LEN + 1U] : '\0';
            if ((value == '0' || value == '1') &&
                (end == '\r' || end == '\n' || end == '\0'))
            {
                s_marquee = value == '1';
                return true;
            }
            return false;
        }
        line = strchr(line, '\n');
        if (line != NULL) line++;
    }
    return false;
}

bool text_scroll_save(char *buf, size_t buf_size)
{
    if (buf == NULL) return false;
    const int len = snprintf(buf, buf_size, TEXT_SCROLL_KEY "%d\n",
                             s_marquee ? 1 : 0);
    return len == (int)(SETTINGS_TEXT_SCROLL_LINE_SIZE - 1U) &&
           buf_size >= SETTINGS_TEXT_SCROLL_LINE_SIZE;
}

size_t text_scroll_hidden(const char *text, size_t width,
                          text_scroll_width_fn measure, void *context)
{
    if (text == NULL || measure == NULL)
        return 0;

    size_t hidden = 0;
    while (text[hidden] != '\0' && measure(&text[hidden], context) > width)
        hidden++;
    return hidden;
}

size_t text_scroll_offset(size_t position, size_t hidden, bool marquee)
{
    if (hidden == 0)
        return 0;

    if (!marquee)
        return position % (hidden + TEXT_SCROLL_PAUSE_STEPS);

    const size_t total = hidden * 2U + TEXT_SCROLL_PAUSE_STEPS * 2U;
    position %= total;
    if (position < hidden)
        return position;
    if (position < hidden + TEXT_SCROLL_PAUSE_STEPS)
        return hidden;
    if (position < hidden * 2U + TEXT_SCROLL_PAUSE_STEPS)
        return hidden - (position - hidden - TEXT_SCROLL_PAUSE_STEPS);
    return 0;
}

uint32_t text_scroll_advance(uint32_t counter, uint32_t elapsed_ms)
{
    return counter + elapsed_ms / TEXT_SCROLL_INTERVAL_MS;
}

uint8_t text_scroll_value_x(uint8_t area_width, uint8_t value_width)
{
    if (area_width <= value_width + 8U)
        return 4;
    return area_width - value_width - 8U;
}

bool text_scroll_compact_row(uint8_t area_width, uint8_t label_width,
                             uint8_t value_width)
{
    return (uint16_t)label_width + value_width + 16U > area_width;
}
