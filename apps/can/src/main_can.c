/* See COPYING.txt for license details. */

#include "can.h"
#include "m1_games.h"

M1_APP_MANIFEST("CAN Bus", 2048);

static void can_draw_menu(uint8_t selected)
{
    static const char *const labels[] = {"Sniffer", "Send Frame", "Saved"};
    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
    u8g2_DrawStr(&m1_u8g2, 2, 10, "CAN Bus");
    u8g2_DrawHLine(&m1_u8g2, 0, 12, 128);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    for (uint8_t i = 0; i < 3u; i++) {
        const uint8_t y = 27u + i * 12u;
        if (i == selected)
            u8g2_DrawStr(&m1_u8g2, 4, y, ">");
        u8g2_DrawStr(&m1_u8g2, 14, y, labels[i]);
    }
    m1_u8g2_nextpage();
}

int32_t app_main(void *context)
{
    (void)context;
    uint8_t selected = 0;
    menu_can_init();
    for (;;) {
        can_draw_menu(selected);
        const game_button_t btn = game_poll_button(250);
        if (btn == GAME_BTN_BACK)
            break;
        if (btn == GAME_BTN_UP)
            selected = selected == 0u ? 2u : selected - 1u;
        else if (btn == GAME_BTN_DOWN)
            selected = (selected + 1u) % 3u;
        else if (btn == GAME_BTN_OK) {
            if (selected == 0u)
                can_sniffer();
            else if (selected == 1u)
                can_send();
            else
                can_saved();
        }
    }
    menu_can_deinit();
    return 0;
}
