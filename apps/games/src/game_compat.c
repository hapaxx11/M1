/* See COPYING.txt for license details. */

#include "m1_games.h"
#include "m1_button_bar.h"

const uint8_t arrowright_8x8[] = {0x03, 0x0f, 0x3f, 0xff, 0xff, 0x3f, 0x0f, 0x03};
const uint8_t arrowleft_8x8[] = {0xc0, 0xf0, 0xfc, 0xff, 0xff, 0xfc, 0xf0, 0xc0};
const uint8_t arrowdown_8x8[] = {0xff, 0xff, 0x7e, 0x7e, 0x3c, 0x3c, 0x18, 0x18};
const uint8_t ok_circle_8x8[] = {0x3c, 0x42, 0x81, 0x99, 0x99, 0x81, 0x42, 0x3c};
const uint8_t check_10x10[] = {
    0x00, 0x03, 0x00, 0x03, 0x80, 0x03, 0xc3, 0x01,
    0xe3, 0x00, 0x77, 0x00, 0x3e, 0x00, 0x1c, 0x00, 0x08, 0x00, 0x00, 0x00
};

static void game_draw_button(uint8_t x, uint8_t width,
                             const uint8_t *icon, const char *text,
                             bool icon_right)
{
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_DrawRBox(&m1_u8g2, x, 52, width, 12, 2);
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);

    const uint8_t icon_width = icon ? 8u : 0u;
    const uint8_t gap = icon && text ? 2u : 0u;
    const uint8_t text_width = text ? u8g2_GetStrWidth(&m1_u8g2, text) : 0u;
    const uint8_t content_width = icon_width + gap + text_width;
    uint8_t content_x = x + (content_width < width ? (width - content_width) / 2u : 1u);
    u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
    if (icon_right) {
        if (text)
            u8g2_DrawStr(&m1_u8g2, content_x, 61, text);
        if (icon)
            u8g2_DrawXBM(&m1_u8g2, content_x + text_width + gap, 54, 8, 8, icon);
    } else {
        if (icon)
            u8g2_DrawXBM(&m1_u8g2, content_x, 54, 8, 8, icon);
        if (text)
            u8g2_DrawStr(&m1_u8g2, content_x + icon_width + gap, 61, text);
    }
}

void m1_button_bar_draw(const uint8_t *left_icon, const char *left_text,
                        const uint8_t *center_icon, const char *center_text,
                        const uint8_t *right_icon, const char *right_text)
{
    if (left_icon || left_text)
        game_draw_button(0, 42, left_icon, left_text, false);
    if (center_icon || center_text)
        game_draw_button(43, 42, center_icon, center_text, false);
    if (right_icon || right_text)
        game_draw_button(86, 42, right_icon, right_text, true);
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
}

char *strrchr(const char *text, int c)
{
    const char *last = NULL;
    do {
        if (*text == (char)c)
            last = text;
    } while (*text++);
    return (char *)last;
}

unsigned long strtoul(const char *text, char **end, int base)
{
    const char *p = text;
    while (*p == ' ' || (*p >= '\t' && *p <= '\r'))
        p++;
    bool negative = false;
    if (*p == '+' || *p == '-') {
        negative = *p == '-';
        p++;
    }
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        p += 2;
        base = 16;
    } else if (base == 0) {
        base = 10;
    }
    unsigned long value = 0;
    const char *digits = p;
    for (;;) {
        unsigned digit;
        if (*p >= '0' && *p <= '9')
            digit = (unsigned)(*p - '0');
        else if (*p >= 'a' && *p <= 'z')
            digit = (unsigned)(*p - 'a' + 10);
        else if (*p >= 'A' && *p <= 'Z')
            digit = (unsigned)(*p - 'A' + 10);
        else
            break;
        if (digit >= (unsigned)base)
            break;
        value = value * (unsigned)base + digit;
        p++;
    }
    if (end)
        *end = (char *)(p == digits ? text : p);
    return negative ? 0ul - value : value;
}

char *strtok_r(char *text, const char *delimiters, char **saveptr)
{
    char *p = text ? text : *saveptr;
    if (!p)
        return NULL;
    while (*p && strchr(delimiters, *p))
        p++;
    if (!*p) {
        *saveptr = NULL;
        return NULL;
    }
    char *token = p;
    while (*p && !strchr(delimiters, *p))
        p++;
    if (*p) {
        *p = '\0';
        *saveptr = p + 1;
    } else {
        *saveptr = NULL;
    }
    return token;
}
