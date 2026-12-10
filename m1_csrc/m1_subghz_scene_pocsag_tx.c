/* See COPYING.txt for license details. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ff.h"
#include "m1_display.h"
#include "m1_scene.h"
#include "m1_sub_ghz.h"
#include "m1_subghz_button_bar.h"
#include "m1_subghz_scene.h"
#include "m1_system.h"
#include "m1_virtual_kb.h"
#include "subghz_pager_modem_profile.h"
#include "pager_tx_waveform.h"

#define PAGER_TX_PATH "0:/SUBGHZ/_pager_tx.sgh"
#define PAGER_TX_VIEW_CONFIG 0U
#define PAGER_TX_VIEW_REVIEW 1U
#define PAGER_TX_VIEW_SENDING 2U
#define PAGER_TX_VIEW_RESULT 3U
#define PAGER_TX_RESULT_SUCCESS 0
#define PAGER_TX_RESULT_ERROR (-1)
#define PAGER_TX_RESULT_CANCELLED (-2)
#define PAGER_TX_RESULT_INVALID (-3)
#define PAGER_TX_CONFIG_ROWS 7U
#define PAGER_TX_REVIEW_LINES 2U
#define PAGER_TX_REVIEW_COLUMNS 21U

static const char *config_labels[PAGER_TX_CONFIG_ROWS] = {
    "Proto:", "RIC:", "Text:", "Func:", "Baud:", "Polar:", "Review:",
};

static uint32_t tx_frequency(const pocsag_receiver_app_state_t *state)
{
    return pocsag_pager_channel_hz(state->channel_index);
}

static void tx_finish(SubGhzApp *app, int16_t result)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    f_unlink(PAGER_TX_PATH);
    state->tx_result = result;
    state->tx_view = PAGER_TX_VIEW_RESULT;
    subghz_pocsag_scene_start_rx(app);
    app->need_redraw = true;
}

static int file_write(void *context, const char *text)
{
    return f_puts(text, (FIL *)context);
}

static bool prepare_encoder(pocsag_receiver_app_state_t *state)
{
    m1_time_t now;
    m1_get_datetime(&now);
    const uint8_t cycle = now.minute / 4U;
    const uint8_t frame = (state->tx_config.ric / 16U) % 128U;
    const uint8_t message_number = (now.second + now.minute * 7U + now.hour) & 0x3FU;
    return pager_tx_encoder_prepare(&state->tx_encoder, &state->tx_config,
                                    cycle, frame, message_number);
}

static bool write_waveform(SubGhzApp *app)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    FIL file;
    if (f_open(&file, PAGER_TX_PATH, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
        return false;

    bool ok = pager_tx_waveform_write(file_write, &file, &state->tx_encoder,
                                      tx_frequency(state));
    ok = f_close(&file) == FR_OK && ok;
    if (!ok)
        f_unlink(PAGER_TX_PATH);
    return ok;
}

static uint8_t flex4_tx_start_phase(SubGhzApp *app)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    const FlexTxEncoder *encoder = &state->tx_encoder.u.flex;
    if (state->tx_phase == 0U)
    {
        return subghz_flex4_tx_start_ext(
            subghz_pager_modem_profile_get(SUBGHZ_PAGER_MODEM_FLEX_SYNC_1600),
            tx_frequency(state), encoder->bytes, FLEX_TX_HEADER_BYTES);
    }
    const uint8_t profile = state->tx_config.baud == 3200U ?
        SUBGHZ_PAGER_MODEM_FLEX4_TX_3200 : SUBGHZ_PAGER_MODEM_FLEX4_TX_6400;
    return subghz_flex4_tx_start_ext(subghz_pager_modem_profile_get(profile),
        tx_frequency(state), encoder->bytes + FLEX_TX_HEADER_BYTES,
        encoder->byte_count - FLEX_TX_HEADER_BYTES);
}

static void tx_start(SubGhzApp *app)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    subghz_pocsag_scene_stop_rx(app);
    if (!pager_tx_config_validate(&state->tx_config) || !prepare_encoder(state))
    {
        tx_finish(app, PAGER_TX_RESULT_ERROR);
        return;
    }

    if (pager_tx_config_is_flex4(&state->tx_config))
    {
        state->tx_phase = 0U;
        const uint8_t result = flex4_tx_start_phase(app);
        if (result != 0U)
        {
            tx_finish(app, PAGER_TX_RESULT_ERROR);
            return;
        }
        state->tx_view = PAGER_TX_VIEW_SENDING;
        app->need_redraw = true;
        return;
    }

    if (!write_waveform(app))
    {
        tx_finish(app, PAGER_TX_RESULT_ERROR);
        return;
    }
    uint8_t result = sub_ghz_replay_prepare_datafile(PAGER_TX_PATH,
                                                     tx_frequency(state), MODULATION_FSK);
    if (result == 0U)
    {
        sub_ghz_replay_set_modem_profile_once_ext(
            subghz_pager_modem_profile_get(SUBGHZ_PAGER_MODEM_TX));
        result = sub_ghz_replay_start_async();
        sub_ghz_replay_set_modem_profile_once_ext(NULL);
    }
    if (result != 0U)
    {
        tx_finish(app, PAGER_TX_RESULT_ERROR);
        return;
    }
    state->tx_view = PAGER_TX_VIEW_SENDING;
    app->need_redraw = true;
}

static void edit_address(SubGhzApp *app)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    state->tx_config_customized = true;
    char current[12];
    char updated[12] = "";
    (void)snprintf(current, sizeof(current), "%lu", (unsigned long)state->tx_config.ric);
    if (!m1_vkb_get_text("RIC / CAP:", current, updated, sizeof(updated)))
        return;

    char *end = NULL;
    unsigned long value = strtoul(updated, &end, 10);
    if (end == updated || (end != NULL && *end != '\0'))
    {
        state->tx_result = PAGER_TX_RESULT_INVALID;
        state->tx_view = PAGER_TX_VIEW_RESULT;
        return;
    }
    uint32_t previous = state->tx_config.ric;
    state->tx_config.ric = value;
    if (!pager_tx_config_validate(&state->tx_config))
    {
        state->tx_config.ric = previous;
        state->tx_result = PAGER_TX_RESULT_INVALID;
        state->tx_view = PAGER_TX_VIEW_RESULT;
    }
}

static void edit_message(SubGhzApp *app)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    state->tx_config_customized = true;
    char updated[PAGER_TX_MESSAGE_MAX + 1U] = "";
    if (!m1_vkb_get_text("Message:", state->tx_config.message, updated, sizeof(updated)))
        return;
    if (updated[0] == '\0')
    {
        state->tx_result = PAGER_TX_RESULT_INVALID;
        state->tx_view = PAGER_TX_VIEW_RESULT;
        return;
    }
    (void)snprintf(state->tx_config.message, sizeof(state->tx_config.message), "%s", updated);
}

static void change_value(SubGhzApp *app, int8_t direction)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    if (state->tx_selection <= 5U)
        state->tx_config_customized = true;
    switch (state->tx_selection)
    {
        case 0U:
            if (state->tx_config.protocol == PAGER_TX_PROTOCOL_POCSAG)
            {
                state->tx_config.protocol = PAGER_TX_PROTOCOL_FLEX;
                state->tx_config.baud = 1600U;
            }
            else if (state->tx_config.baud == 1600U)
            {
                state->tx_config.baud = 3200U;
            }
            else if (state->tx_config.baud == 3200U)
            {
                state->tx_config.baud = 6400U;
            }
            else
            {
                state->tx_config.protocol = PAGER_TX_PROTOCOL_POCSAG;
                state->tx_config.baud = 1200U;
            }
            break;
        case 3U:
            if (state->tx_config.protocol == PAGER_TX_PROTOCOL_POCSAG)
                state->tx_config.function = (state->tx_config.function + (direction > 0 ? 1U : 3U)) % 4U;
            break;
        case 4U:
            if (state->tx_config.protocol == PAGER_TX_PROTOCOL_POCSAG)
            {
                static const uint16_t rates[] = { 512U, 1200U, 2400U };
                uint8_t index = state->tx_config.baud == 512U ? 0U :
                                state->tx_config.baud == 1200U ? 1U : 2U;
                index = (index + (direction > 0 ? 1U : 2U)) % 3U;
                state->tx_config.baud = rates[index];
            }
            else
            {
                static const uint16_t rates[] = { 1600U, 3200U, 6400U };
                uint8_t index = state->tx_config.baud == 1600U ? 0U :
                                state->tx_config.baud == 3200U ? 1U : 2U;
                index = (index + (direction > 0 ? 1U : 2U)) % 3U;
                state->tx_config.baud = rates[index];
            }
            break;
        case 5U:
            state->tx_config.inverted = !state->tx_config.inverted;
            break;
        case 6U:
            state->tx_review_offset = 0U;
            state->tx_view = PAGER_TX_VIEW_REVIEW;
            break;
        default:
            break;
    }
}

static void config_event(SubGhzApp *app, SubGhzEvent event)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    switch (event)
    {
        case SubGhzEventBack:
            subghz_scene_pop(app);
            return;
        case SubGhzEventUp:
            state->tx_selection = (state->tx_selection + PAGER_TX_CONFIG_ROWS - 1U) % PAGER_TX_CONFIG_ROWS;
            break;
        case SubGhzEventDown:
            state->tx_selection = (state->tx_selection + 1U) % PAGER_TX_CONFIG_ROWS;
            break;
        case SubGhzEventLeft:
            change_value(app, -1);
            break;
        case SubGhzEventRight:
            change_value(app, 1);
            break;
        case SubGhzEventOk:
            if (state->tx_selection == 1U)
                edit_address(app);
            else if (state->tx_selection == 2U)
                edit_message(app);
            else
                change_value(app, 1);
            break;
        default:
            return;
    }
    app->need_redraw = true;
}

static void review_event(SubGhzApp *app, SubGhzEvent event)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    const size_t length = strlen(state->tx_config.message);
    const uint8_t lines = (length + PAGER_TX_REVIEW_COLUMNS - 1U) / PAGER_TX_REVIEW_COLUMNS;
    switch (event)
    {
        case SubGhzEventBack:
        case SubGhzEventLeft:
            state->tx_view = PAGER_TX_VIEW_CONFIG;
            break;
        case SubGhzEventUp:
            if (state->tx_review_offset > 0U)
                state->tx_review_offset--;
            break;
        case SubGhzEventDown:
            if (state->tx_review_offset + PAGER_TX_REVIEW_LINES < lines)
                state->tx_review_offset++;
            break;
        case SubGhzEventOk:
            tx_start(app);
            return;
        default:
            return;
    }
    app->need_redraw = true;
}

static void result_event(SubGhzApp *app, SubGhzEvent event)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    if (event == SubGhzEventBack || event == SubGhzEventOk)
    {
        if (state->tx_result == PAGER_TX_RESULT_INVALID)
        {
            state->tx_view = PAGER_TX_VIEW_CONFIG;
            app->need_redraw = true;
        }
        else
        {
            subghz_scene_pop(app);
        }
    }
}

static void scene_on_enter(SubGhzApp *app)
{
    (void)subghz_pocsag_scene_ensure_state(app);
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

    if (state->tx_view == PAGER_TX_VIEW_SENDING)
    {
        const bool flex4 = pager_tx_config_is_flex4(&state->tx_config);
        if (event == SubGhzEventBack)
        {
            if (flex4)
                subghz_flex4_tx_abort_ext();
            else
                sub_ghz_replay_abort();
            tx_finish(app, PAGER_TX_RESULT_CANCELLED);
        }
        else if (event == SubGhzEventTxComplete)
        {
            if (flex4)
            {
                subghz_flex4_tx_abort_ext();
                if (state->tx_phase == 0U)
                {
                    state->tx_phase = 1U;
                    if (flex4_tx_start_phase(app) == 0U)
                        return true;
                }
                else
                {
                    tx_finish(app, PAGER_TX_RESULT_SUCCESS);
                    return true;
                }
                tx_finish(app, PAGER_TX_RESULT_ERROR);
            }
            else
            {
                sub_ghz_replay_async_status_t status = sub_ghz_replay_continue_async(false);
                if (status != SUBGHZ_REPLAY_ASYNC_RUNNING)
                    tx_finish(app, status == SUBGHZ_REPLAY_ASYNC_DONE ?
                                  PAGER_TX_RESULT_SUCCESS : PAGER_TX_RESULT_ERROR);
            }
        }
        return true;
    }
    if (state->tx_view == PAGER_TX_VIEW_REVIEW)
        review_event(app, event);
    else if (state->tx_view == PAGER_TX_VIEW_RESULT)
        result_event(app, event);
    else
        config_event(app, event);
    return true;
}

static void scene_on_exit(SubGhzApp *app)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    if (state != NULL && state->tx_view == PAGER_TX_VIEW_SENDING)
    {
        if (pager_tx_config_is_flex4(&state->tx_config))
            subghz_flex4_tx_abort_ext();
        else
            sub_ghz_replay_abort();
        f_unlink(PAGER_TX_PATH);
    }
    subghz_pocsag_scene_stop_rx(app);
}

static void value_text(const pocsag_receiver_app_state_t *state, uint8_t row,
                       char *buffer, size_t size)
{
    switch (row)
    {
        case 0U:
            (void)snprintf(buffer, size, "%s",
                           state->tx_config.protocol == PAGER_TX_PROTOCOL_POCSAG ? "POCSAG" :
                           pager_tx_config_is_flex4(&state->tx_config) ? "FLEX4" : "FLEX2");
            break;
        case 1U:
            (void)snprintf(buffer, size, "%lu", (unsigned long)state->tx_config.ric);
            break;
        case 2U:
            (void)snprintf(buffer, size, "%u chars", (unsigned)strlen(state->tx_config.message));
            break;
        case 3U:
            (void)snprintf(buffer, size, "F%u", state->tx_config.function);
            break;
        case 4U:
            (void)snprintf(buffer, size, "%u", state->tx_config.baud);
            break;
        case 5U:
            (void)snprintf(buffer, size, "%s", state->tx_config.inverted ? "Inverted" : "Standard");
            break;
        default:
            (void)snprintf(buffer, size, "Open");
            break;
    }
}

static void draw_config(SubGhzApp *app)
{
    const pocsag_receiver_app_state_t *state = app->pocsag_state;
    const uint8_t item_h = m1_menu_item_h();
    const uint8_t visible = M1_MENU_VIS(PAGER_TX_CONFIG_ROWS);
    const uint8_t first = state->tx_selection >= visible ? state->tx_selection - visible + 1U : 0U;
    m1_u8g2_firstpage();
    do
    {
        u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
        m1_draw_text(&m1_u8g2, 2, 9, 120, "Compose Page", TEXT_ALIGN_CENTER);
        u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);
        u8g2_SetFont(&m1_u8g2, m1_menu_font());
        for (uint8_t row = 0; row < visible; row++)
        {
            uint8_t index = first + row;
            uint8_t y = 12U + row * item_h;
            char value[20];
            value_text(state, index, value, sizeof(value));
            if (index == state->tx_selection)
            {
                u8g2_DrawRBox(&m1_u8g2, 1, y, 124, item_h, 2);
                u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
            }
            u8g2_DrawStr(&m1_u8g2, 4, y + item_h - 1, config_labels[index]);
            u8g2_DrawStr(&m1_u8g2, 124U - u8g2_GetStrWidth(&m1_u8g2, value),
                         y + item_h - 1, value);
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
        }
    } while (m1_u8g2_nextpage());
}

static void draw_review(SubGhzApp *app)
{
    const pocsag_receiver_app_state_t *state = app->pocsag_state;
    char line[32];
    m1_u8g2_firstpage();
    do
    {
        u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
        m1_draw_text(&m1_u8g2, 2, 9, 120, "Review Page", TEXT_ALIGN_CENTER);
        u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);
        u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
        (void)snprintf(line, sizeof(line), "%s %u", pager_tx_protocol_name(state->tx_config.protocol),
                       state->tx_config.baud);
        u8g2_DrawStr(&m1_u8g2, 0, 20, line);
        (void)snprintf(line, sizeof(line), "RIC %lu F%u %s", (unsigned long)state->tx_config.ric,
                       state->tx_config.function, state->tx_config.inverted ? "Inv" : "Std");
        u8g2_DrawStr(&m1_u8g2, 0, 28, line);
        if (state->tx_config.protocol == PAGER_TX_PROTOCOL_POCSAG &&
            state->tx_config.function == 1U)
        {
            u8g2_DrawStr(&m1_u8g2, 0, 36, "Tone only");
        }
        else
        {
            for (uint8_t row = 0; row < PAGER_TX_REVIEW_LINES; row++)
            {
                size_t offset = (state->tx_review_offset + row) * PAGER_TX_REVIEW_COLUMNS;
                if (offset >= strlen(state->tx_config.message))
                    break;
                (void)snprintf(line, sizeof(line), "%.*s", PAGER_TX_REVIEW_COLUMNS,
                               state->tx_config.message + offset);
                u8g2_DrawStr(&m1_u8g2, 0, 36 + row * 8, line);
            }
        }
        subghz_button_bar_draw(NULL, "EDIT", NULL, "SEND", NULL, NULL);
    } while (m1_u8g2_nextpage());
}

static void draw_status(SubGhzApp *app)
{
    const pocsag_receiver_app_state_t *state = app->pocsag_state;
    const char *text = "Sending...";
    if (state->tx_view == PAGER_TX_VIEW_RESULT)
    {
        if (state->tx_result == PAGER_TX_RESULT_SUCCESS)
            text = "Page sent";
        else if (state->tx_result == PAGER_TX_RESULT_CANCELLED)
            text = "TX cancelled";
        else if (state->tx_result == PAGER_TX_RESULT_INVALID)
            text = "Invalid input";
        else
            text = "TX failed/blocked";
    }
    m1_u8g2_firstpage();
    do
    {
        u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
        m1_draw_text(&m1_u8g2, 2, 9, 120, "Pager TX", TEXT_ALIGN_CENTER);
        u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);
        u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
        u8g2_DrawStr(&m1_u8g2, 0, 28, text);
        if (state->tx_view == PAGER_TX_VIEW_SENDING)
            u8g2_DrawStr(&m1_u8g2, 0, 40, "BACK: cancel");
        else
            u8g2_DrawStr(&m1_u8g2, 0, 40, "OK/BACK: continue");
    } while (m1_u8g2_nextpage());
}

static void draw(SubGhzApp *app)
{
    if (app->pocsag_state == NULL)
        return;
    if (app->pocsag_state->tx_view == PAGER_TX_VIEW_REVIEW)
        draw_review(app);
    else if (app->pocsag_state->tx_view == PAGER_TX_VIEW_CONFIG)
        draw_config(app);
    else
        draw_status(app);
}

const SubGhzSceneHandlers subghz_scene_pocsag_tx_handlers = {
    .on_enter = scene_on_enter,
    .on_event = scene_on_event,
    .on_exit = scene_on_exit,
    .draw = draw,
};
