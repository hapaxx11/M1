/* See COPYING.txt for license details. */

#include <stdio.h>
#include <stdlib.h>

#include "m1_display.h"
#include "m1_scene.h"
#include "m1_subghz_scene.h"
#include "m1_virtual_kb.h"
#include "subghz_pager_modem_profile.h"
#include "pager_filter.h"
#include "pager_time_sync.h"

#define PAGER_CONFIG_FREQUENCY  0U
#define PAGER_CONFIG_MODULATION 1U
#define PAGER_CONFIG_ADDRESS    2U
#define PAGER_CONFIG_KIND       3U
#define PAGER_CONFIG_TIME_SYNC  4U
#define PAGER_CONFIG_ITEMS      5U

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
    else if (config_selection == PAGER_CONFIG_MODULATION)
    {
        state->profile_index = next_profile(state->profile_index, direction);
    }
    else if (config_selection == PAGER_CONFIG_KIND)
    {
        state->filter_kind = (state->filter_kind + PAGER_KIND_FILTER_COUNT +
                              (direction > 0 ? 1U : PAGER_KIND_FILTER_COUNT - 1U)) %
                             PAGER_KIND_FILTER_COUNT;
    }
    else if (config_selection == PAGER_CONFIG_TIME_SYNC)
    {
        state->time_sync_mode = (state->time_sync_mode + PAGER_TIME_SYNC_COUNT +
                                 (direction > 0 ? 1U : PAGER_TIME_SYNC_COUNT - 1U)) %
                                PAGER_TIME_SYNC_COUNT;
    }
}

static void edit_address(pocsag_receiver_app_state_t *state)
{
    char current[12];
    char updated[12] = "";
    (void)snprintf(current, sizeof(current), "%lu", (unsigned long)state->filter_address);
    if (!m1_vkb_get_text("RIC / CAP:", current, updated, sizeof(updated)))
        return;
    char *end = NULL;
    const unsigned long value = strtoul(updated, &end, 10);
    if (end == updated || end == NULL || *end != '\0' || value > UINT32_MAX)
        return;
    state->filter_address = (uint32_t)value;
    state->filter_address_enabled = true;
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
            if (config_selection == PAGER_CONFIG_ADDRESS)
                state->filter_address_enabled = false;
            else
                change_value(state, -1);
            break;
        case SubGhzEventRight:
        case SubGhzEventOk:
            if (config_selection == PAGER_CONFIG_ADDRESS)
                edit_address(state);
            else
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
    char address[12] = "All";
    if (state != NULL)
    {
        uint32_t hz = pocsag_pager_channel_hz(state->channel_index);
        (void)snprintf(frequency, sizeof(frequency), "%lu.%04lu MHz",
                       (unsigned long)(hz / 1000000UL),
                       (unsigned long)((hz % 1000000UL) / 100UL));
        if (state->filter_address_enabled)
        {
            (void)snprintf(address, sizeof(address), "%lu",
                           (unsigned long)state->filter_address);
        }
    }

    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    m1_draw_text(&m1_u8g2, 2, 9, 120, "Pager Config", TEXT_ALIGN_CENTER);
    u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);
    u8g2_SetFont(&m1_u8g2, m1_menu_font());

    const uint8_t visible = M1_MENU_VIS(PAGER_CONFIG_ITEMS);
    const uint8_t first = config_selection >= visible ? config_selection - visible + 1U : 0U;
    for (uint8_t row = 0; row < visible; row++)
    {
        const uint8_t index = first + row;
        uint8_t y = 12U + row * m1_menu_item_h();
        const char *label = index == PAGER_CONFIG_FREQUENCY ? "Freq:" :
                            index == PAGER_CONFIG_MODULATION ? "Mod:" :
                            index == PAGER_CONFIG_ADDRESS ? "RIC:" :
                            index == PAGER_CONFIG_KIND ? "Kind:" : "Clock:";
        const char *value = index == PAGER_CONFIG_FREQUENCY ? frequency :
                            index == PAGER_CONFIG_MODULATION ?
                                (profile != NULL ?
                                    subghz_pager_modem_profile_short_label(profile) : "POCSAG") :
                            index == PAGER_CONFIG_ADDRESS ? address :
                            index == PAGER_CONFIG_KIND ?
                                (state != NULL ? pager_kind_filter_name(state->filter_kind) : "All") :
                            state != NULL && state->time_sync_mode == PAGER_TIME_SYNC_FULL ? "Full" :
                            state != NULL && state->time_sync_mode == PAGER_TIME_SYNC_PARTIAL ? "MM:SS" : "Off";
        u8g2_uint_t value_x = 124U - u8g2_GetStrWidth(&m1_u8g2, value);
        if (index == config_selection)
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
