/* See COPYING.txt for license details. */

#include "m1_submenu.h"
#include "m1_subghz_scene.h"
#include "m1_settings.h"

extern uint32_t subghz_get_user_custom_freq_ext(void);
extern void subghz_set_user_custom_freq_ext(uint32_t frequency_hz);
extern void subghz_set_freq_idx_ext(uint8_t idx);
extern void subghz_set_mod_idx_ext(uint8_t idx);
extern void subghz_apply_config_ext(uint8_t freq_idx, uint8_t mod_idx);

#define PAGER_ACTION_COUNT 3U

static const char *action_labels[PAGER_ACTION_COUNT] = {
    "Receive Messages",
    "Send Message",
    "Pager Config",
};
static const SubGhzSceneId action_targets[PAGER_ACTION_COUNT] = {
    SubGhzScenePocsag,
    SubGhzScenePocsagTx,
    SubGhzScenePocsagConfig,
};
static subghz_submenu_model_t action_model;

static void restore_session(SubGhzApp *app)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    if (state == NULL || !state->pager_session_active)
        return;
    subghz_pocsag_scene_stop_rx(app);
    subghz_set_user_custom_freq_ext(state->saved_custom_frequency_hz);
    app->freq_idx = state->saved_frequency_index;
    app->mod_idx = state->saved_modulation_index;
    subghz_set_freq_idx_ext(app->freq_idx);
    subghz_set_mod_idx_ext(app->mod_idx);
    subghz_apply_config_ext(app->freq_idx, app->mod_idx);
    settings_save_to_sd();
    state->pager_session_active = false;
}

static void scene_on_enter(SubGhzApp *app)
{
    (void)subghz_pocsag_scene_ensure_state(app);
    if (app->pocsag_state != NULL && !app->pocsag_state->pager_session_active)
    {
        pocsag_receiver_app_state_enter(app->pocsag_state, false,
                                        subghz_get_user_custom_freq_ext(),
                                        app->freq_idx, app->mod_idx);
        app->pocsag_state->pager_session_active = true;
    }
    subghz_pocsag_scene_stop_rx(app);
    subghz_submenu_model_init(&action_model, PAGER_ACTION_COUNT,
                              M1_MENU_VIS(PAGER_ACTION_COUNT));
    app->need_redraw = true;
}

static void default_tx_from_history(SubGhzApp *app)
{
    pocsag_receiver_app_state_t *state = app->pocsag_state;
    if (state == NULL || state->tx_config_customized)
        return;

    const pager_message_t *message = pocsag_history_get(&state->history, 0U);
    if (message == NULL || !pager_tx_config_from_message(&state->tx_config, message))
        return;

    int16_t channel = pocsag_pager_channel_find_hz(message->frequency_hz);
    if (channel >= 0)
        state->channel_index = (uint8_t)channel;
}

static bool scene_on_event(SubGhzApp *app, SubGhzEvent event)
{
    switch (event)
    {
        case SubGhzEventBack:
            restore_session(app);
            subghz_scene_pop(app);
            return true;
        case SubGhzEventUp:
            subghz_submenu_model_up(&action_model);
            break;
        case SubGhzEventDown:
            subghz_submenu_model_down(&action_model);
            break;
        case SubGhzEventOk:
            if (action_model.selected == 1U && app->pocsag_state != NULL)
            {
                default_tx_from_history(app);
                app->pocsag_state->tx_view = 0U;
            }
            subghz_scene_push(app, action_targets[action_model.selected]);
            return true;
        default:
            return false;
    }
    app->need_redraw = true;
    return true;
}

static void draw(SubGhzApp *app)
{
    (void)app;
    subghz_submenu_model_set_visible_count(&action_model,
                                           M1_MENU_VIS(PAGER_ACTION_COUNT));
    m1_submenu_draw(&action_model, "POCSAG / FLEX", action_labels);
}

static void scene_on_exit(SubGhzApp *app)
{
    if (!app->running)
        restore_session(app);
}

const SubGhzSceneHandlers subghz_scene_pocsag_actions_handlers = {
    .on_enter = scene_on_enter,
    .on_event = scene_on_event,
    .on_exit = scene_on_exit,
    .draw = draw,
};
