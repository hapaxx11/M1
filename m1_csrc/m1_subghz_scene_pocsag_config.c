/* See COPYING.txt for license details. */

#include <stdio.h>

#include "m1_display.h"
#include "m1_scene.h"
#include "m1_subghz_scene.h"
#include "subghz_pager_modem_profile.h"

#define PAGER_CONFIG_FREQUENCY  0U
#define PAGER_CONFIG_MODULATION 1U
#define PAGER_CONFIG_ITEMS      2U

static uint8_t config_selection;

static uint8_t next_profile(uint8_t index, int8_t direction)
{
    const uint8_t count = SUBGHZ_PAGER_MODEM_TX;
    if (index >= count)
        index = SUBGHZ_PAGER_MODEM_POCSAG;
    if (direction > 0)
        return (uint8_t)((index + 1U) % count);
    return index > 0U ? (uint8_t)(index - 1U) : (uint8_t)(count - 1U);
}

static void change_value(pocsag_receiver_app_state_t *state, int8_t direction)
{
    if (config_selection == PAGER_CONFIG_FREQUENCY)
    {
        state->channel_index = pocsag_pager_channel_next(state->channel_index, direction);
        state->tx_config_customized = true;
    }
    else
    {
        state->profile_index = next_profile(state->profile_index, direction);
    }
}

static void scene_on_enter(SubGhzApp *app)
{
    config_selection = 0;
    app->need_redraw = true;
}

static bool scene_on_event(SubGhzApp *app, SubGhzEvent event)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    if (state == NULL)
    {
        if (event == SubGhzEventBack)
            subghz_scene_pop(app);
        return true;
    }

    switch (event)
    {
        case SubGhzEventBack:
            subghz_scene_pop(app);
            return true;
        case SubGhzEventUp:
            config_selection = (config_selection + PAGER_CONFIG_ITEMS - 1U) % PAGER_CONFIG_ITEMS;
            break;
        case SubGhzEventDown:
            config_selection = (config_selection + 1U) % PAGER_CONFIG_ITEMS;
            break;
        case SubGhzEventLeft:
            change_value(state, -1);
            break;
        case SubGhzEventRight:
        case SubGhzEventOk:
            change_value(state, 1);
            break;
        default:
            return false;
    }
    app->need_redraw = true;
    return true;
}

static void draw(SubGhzApp *app)
{
    const pocsag_receiver_app_state_t *state = app->pocsag_state;
    const SubGhzModemProfile *profile = state == NULL ? NULL :
        subghz_pager_modem_profile_get(state->profile_index);
    char frequency[20] = "—";
    if (state != NULL)
    {
        uint32_t hz = pocsag_pager_channel_hz(state->channel_index);
        (void)snprintf(frequency, sizeof(frequency), "%lu.%04lu MHz",
                       (unsigned long)(hz / 1000000UL),
                       (unsigned long)((hz % 1000000UL) / 100UL));
    }

    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    m1_draw_text(&m1_u8g2, 2, 9, 120, "Pager Config", TEXT_ALIGN_CENTER);
    u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);
    u8g2_SetFont(&m1_u8g2, m1_menu_font());

    for (uint8_t row = 0; row < PAGER_CONFIG_ITEMS; row++)
    {
        uint8_t y = 12U + row * m1_menu_item_h();
        const char *label = row == PAGER_CONFIG_FREQUENCY ? "Freq:" : "Mod:";
        const char *value = row == PAGER_CONFIG_FREQUENCY ? frequency :
                            profile != NULL ?
                                subghz_pager_modem_profile_short_label(profile) : "POCSAG";
        u8g2_uint_t value_x = 124U - u8g2_GetStrWidth(&m1_u8g2, value);
        if (row == config_selection)
        {
            u8g2_DrawRBox(&m1_u8g2, 1, y, 124, m1_menu_item_h(), 2);
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
        }
        u8g2_DrawStr(&m1_u8g2, 4, y + m1_menu_item_h() - 1, label);
        u8g2_DrawStr(&m1_u8g2, value_x, y + m1_menu_item_h() - 1, value);
        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    }
    m1_u8g2_nextpage();
}

const SubGhzSceneHandlers subghz_scene_pocsag_config_handlers = {
    .on_enter = scene_on_enter,
    .on_event = scene_on_event,
    .draw = draw,
};
