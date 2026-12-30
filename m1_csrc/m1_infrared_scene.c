/* See COPYING.txt for license details. */

/**
 * @file   m1_infrared_scene.c
 * @brief  Infrared Scene Manager — scene-based menu with blocking delegates.
 *
 * Submenu model: uses `subghz_submenu_model_t` + `m1_submenu_draw/event` for
 * consistent font-aware layout and automatic visible-count sync.
 */

#include <stdint.h>
#include <stdbool.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_scene.h"
#include "m1_submenu.h"
#include "m1_infrared.h"
#include "m1_ir_custom.h"
#include "m1_lib.h"
#include "m1_tasks.h"

/* Scene IDs */
enum {
    InfraredSceneMenu = 0,
    InfraredSceneUniversal,
    InfraredSceneLearn,
    InfraredSceneReplay,
    InfraredSceneEsl,
    InfraredSceneCustom,
    InfraredSceneDebug,
    InfraredSceneCount
};

/*--- Blocking delegates ---------------------------------------------------*/

static void universal_on_enter(M1SceneApp *app)
{
    (void)app;
    infrared_universal_remotes();
    app->running = true;
    m1_scene_pop(app);
}

static void learn_on_enter(M1SceneApp *app)
{
    (void)app;
    infrared_learn_new_remote();
    app->running = true;
    m1_scene_pop(app);
}

static void replay_on_enter(M1SceneApp *app)
{
    (void)app;
    infrared_saved_remotes();
    app->running = true;
    m1_scene_pop(app);
}

static void esl_on_enter(M1SceneApp *app)
{
    (void)app;
    esl_scene_entry();
    app->running = true;
    m1_scene_pop(app);
}

static void custom_on_enter(M1SceneApp *app)
{
    (void)app;
    infrared_custom_remotes();
    app->running = true;
    m1_scene_pop(app);
}

static void debug_on_enter(M1SceneApp *app)
{
    (void)app;
    infrared_debug_rx();
    app->running = true;
    m1_scene_pop(app);
}

/*--- Handler tables -------------------------------------------------------*/

static const M1SceneHandlers universal_handlers = { .on_enter = universal_on_enter };
static const M1SceneHandlers learn_handlers     = { .on_enter = learn_on_enter     };
static const M1SceneHandlers replay_handlers    = { .on_enter = replay_on_enter    };
static const M1SceneHandlers esl_handlers       = { .on_enter = esl_on_enter       };
static const M1SceneHandlers custom_handlers    = { .on_enter = custom_on_enter    };
static const M1SceneHandlers debug_handlers     = { .on_enter = debug_on_enter     };

/*--- Menu scene -----------------------------------------------------------*/

#define MENU_ITEM_COUNT  6

static const char *const menu_labels[MENU_ITEM_COUNT] = {
    "Universal Remotes",
    "Learn",
    "Replay",
    "Custom Remote",
    "ESL Tags",
    "Debug RX",
};

static const uint8_t menu_targets[MENU_ITEM_COUNT] = {
    InfraredSceneUniversal,
    InfraredSceneLearn,
    InfraredSceneReplay,
    InfraredSceneCustom,
    InfraredSceneEsl,
    InfraredSceneDebug,
};

static subghz_submenu_model_t s_ir_menu_model;

static void menu_on_enter(M1SceneApp *app)
{
    (void)app;
    if (s_ir_menu_model.item_count == 0)
        subghz_submenu_model_init(&s_ir_menu_model, MENU_ITEM_COUNT,
                                  M1_MENU_VIS(MENU_ITEM_COUNT));
    app->need_redraw = true;
}

static bool menu_on_event(M1SceneApp *app, M1SceneEvent event)
{
    return m1_submenu_event(app, event, &s_ir_menu_model, menu_targets);
}

static void menu_on_exit(M1SceneApp *app) { (void)app; }

static void menu_draw(M1SceneApp *app)
{
    (void)app;
    m1_submenu_draw(&s_ir_menu_model, "Infrared", menu_labels);
}

static const M1SceneHandlers menu_handlers = {
    .on_enter = menu_on_enter,
    .on_event = menu_on_event,
    .on_exit  = menu_on_exit,
    .draw     = menu_draw,
};

/*--- Scene registry -------------------------------------------------------*/

static const M1SceneHandlers *const scene_registry[InfraredSceneCount] = {
    [InfraredSceneMenu]      = &menu_handlers,
    [InfraredSceneUniversal] = &universal_handlers,
    [InfraredSceneLearn]     = &learn_handlers,
    [InfraredSceneReplay]    = &replay_handlers,
    [InfraredSceneEsl]       = &esl_handlers,
    [InfraredSceneCustom]    = &custom_handlers,
    [InfraredSceneDebug]     = &debug_handlers,
};

/*--- Entry point ----------------------------------------------------------*/

void infrared_scene_entry(void)
{
    m1_scene_run(scene_registry, InfraredSceneCount, menu_infrared_init, NULL);
    m1_app_send_q_message(main_q_hdl, Q_EVENT_MENU_EXIT);
}
