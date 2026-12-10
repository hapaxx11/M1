/* See COPYING.txt for license details. */

/**
 * @file   m1_button_bar.c
 * @brief  Standardized 3-column bottom bar renderer, shared across all M1
 *         scenes and modules.
 *
 * Extracted from m1_subghz_button_bar.c (Phase 3 of the UI/UX consistency
 * overhaul) since this renderer has no Sub-GHz-specific logic and is used by
 * non-Sub-GHz modules (WiFi, CAN, NFC, Infrared, etc.).
 */

#include <stdint.h>
#include <stdbool.h>
#include "m1_display.h"
#include "m1_lcd.h"
#include "m1_button_bar.h"

/*============================================================================*/
/* Layout constants                                                           */
/*============================================================================*/

#define BAR_H          12
#define BTN_W          42
#define BTN_GAP         1
#define BTN_R           2

/*============================================================================*/
/* Bottom bar                                                                 */
/*============================================================================*/

/* Draw one Momentum-style button: filled rounded box, white content inside.
 * The combined icon+text block is centred horizontally within the button.
 * icon_on_right: false = icon left of text (left/center slots),
 *                true  = text left of icon (right slot). */
static void draw_btn(uint8_t bx, uint8_t bw, u8g2_uint_t bar_y,
                     const uint8_t *icon, const char *text,
                     bool icon_on_right, bool compact)
{
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_DrawRBox(&m1_u8g2, bx, bar_y, bw, BAR_H, BTN_R);
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);

    u8g2_uint_t text_w    = text ? u8g2_GetStrWidth(&m1_u8g2, text) : 0u;
    u8g2_uint_t icon_w    = (icon && !compact) ? 8u : 0u;
    u8g2_uint_t gap       = (icon && text && !compact) ? 2u : 0u;
    u8g2_uint_t content_w = icon_w + gap + text_w;
    u8g2_uint_t cx = (u8g2_uint_t)bx + (content_w < bw ? (bw - content_w) / 2u : 1u);
    u8g2_uint_t icon_y = bar_y + 2;
    u8g2_uint_t text_y = bar_y + 9;

    if (!icon_on_right)
    {
        if (icon && !compact)
            u8g2_DrawXBMP(&m1_u8g2, cx, icon_y, 8, 8, icon);
        if (text)
            u8g2_DrawStr(&m1_u8g2, cx + icon_w + gap, text_y, text);
    }
    else
    {
        if (text)
            u8g2_DrawStr(&m1_u8g2, cx, text_y, text);
        if (icon && !compact)
            u8g2_DrawXBMP(&m1_u8g2, cx + text_w + gap, icon_y, 8, 8, icon);
    }
}

void m1_button_bar_draw(
    const uint8_t *left_icon,   const char *left_text,
    const uint8_t *center_icon, const char *center_text,
    const uint8_t *right_icon,  const char *right_text)
{
    u8g2_uint_t disp_w = u8g2_GetDisplayWidth(&m1_u8g2);
    u8g2_uint_t disp_h = u8g2_GetDisplayHeight(&m1_u8g2);
    bool compact = disp_w < 96;
    uint8_t btn_w = compact ? (disp_w - 2 * BTN_GAP) / 3 : BTN_W;
    uint8_t btn_0_x = 0;
    uint8_t btn_1_x = btn_w + BTN_GAP;
    uint8_t btn_2_x = btn_1_x + btn_w + BTN_GAP;
    u8g2_uint_t bar_y = disp_h - BAR_H;

    u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);

    if (left_icon   || left_text)
        draw_btn(btn_0_x, btn_w, bar_y, left_icon, left_text, false, compact);
    if (center_icon || center_text)
        draw_btn(btn_1_x, btn_w, bar_y, center_icon, center_text, false, compact);
    if (right_icon  || right_text)
        draw_btn(btn_2_x, disp_w - btn_2_x, bar_y, right_icon, right_text, true, compact);

    /* Restore draw color */
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
}
