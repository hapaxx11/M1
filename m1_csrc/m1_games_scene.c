/* See COPYING.txt for license details. */

/**
 * @file   m1_games_scene.c
 * @brief  Games Scene Manager — scene-based menu with blocking delegates.
 *
 * Submenu model: uses `subghz_submenu_model_t` + `m1_submenu_draw/event` for
 * consistent font-aware layout and automatic visible-count sync.
 */

#include "m1_compile_cfg.h"

#ifdef M1_APP_GAMES_ENABLE

#include <stdint.h>
#include <stdbool.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_scene.h"
#include "m1_submenu.h"
#include "m1_games.h"
#include "music_player.h"
#include "m1_lib.h"
#include "m1_tasks.h"

/* Scene IDs */
enum {
    GamesSceneMenu = 0,
    GamesSceneSnake,
    GamesSceneTetris,
    GamesSceneTRex,
    GamesScenePong,
    GamesSceneDice,
    GamesSceneMusic,
    GamesSceneHexViewer,
    GamesSceneClock,
    GamesScene2048,
    GamesSceneFlappy,
    GamesSceneCoinFlip,
    GamesSceneRPS,
    GamesSceneQueens,
    GamesSceneCount
};

/*--- Blocking delegates ---------------------------------------------------*/

static void music_on_enter(M1SceneApp *app)
{
    (void)app;
    music_player_run();
    app->running = true;
    m1_scene_pop(app);
}

static void hex_viewer_on_enter(M1SceneApp *app)
{
    app_hex_viewer_run();
    app->running = true;
    m1_scene_pop(app);
}

static void clock_on_enter(M1SceneApp *app)
{
    (void)app;
    app_clock_run();
    app->running = true;
    m1_scene_pop(app);
}

static void queens_on_enter(M1SceneApp *app)
{
    (void)app;
    game_queens_run();
    app->running = true;
    m1_scene_pop(app);
}

/*--- Handler tables -------------------------------------------------------*/

static const M1SceneHandlers music_handlers      = { .on_enter = music_on_enter      };
static const M1SceneHandlers hex_viewer_handlers = { .on_enter = hex_viewer_on_enter };
static const M1SceneHandlers clock_handlers      = { .on_enter = clock_on_enter      };
static const M1SceneHandlers queens_handlers      = { .on_enter = queens_on_enter      };

/*--- Menu scene -----------------------------------------------------------*/

#define MENU_ITEM_COUNT  4

static const char *const menu_labels[MENU_ITEM_COUNT] = {
    "Music Player",
    "Hex Viewer",
    "Clock",
    "Queens",
};

static const uint8_t menu_targets[MENU_ITEM_COUNT] = {
    GamesSceneMusic,
    GamesSceneHexViewer,
    GamesSceneClock,
    GamesSceneQueens,
};

static subghz_submenu_model_t s_games_menu_model;

static void menu_on_enter(M1SceneApp *app)
{
    (void)app;
    if (s_games_menu_model.item_count == 0)
        subghz_submenu_model_init(&s_games_menu_model, MENU_ITEM_COUNT,
                                  M1_MENU_VIS(MENU_ITEM_COUNT));
    app->need_redraw = true;
}

static bool menu_on_event(M1SceneApp *app, M1SceneEvent event)
{
    return m1_submenu_event(app, event, &s_games_menu_model, menu_targets);
}

static void menu_on_exit(M1SceneApp *app) { (void)app; }

static void menu_draw(M1SceneApp *app)
{
    (void)app;
    m1_submenu_draw(&s_games_menu_model, "Games", menu_labels);
}

static const M1SceneHandlers menu_handlers = {
    .on_enter = menu_on_enter,
    .on_event = menu_on_event,
    .on_exit  = menu_on_exit,
    .draw     = menu_draw,
};

/*--- Scene registry -------------------------------------------------------*/

static const M1SceneHandlers *const scene_registry[GamesSceneCount] = {
    [GamesSceneMenu]      = &menu_handlers,
    [GamesSceneMusic]     = &music_handlers,
    [GamesSceneHexViewer] = &hex_viewer_handlers,
    [GamesSceneClock]     = &clock_handlers,
    [GamesSceneQueens]    = &queens_handlers,
};

/*--- Entry point ----------------------------------------------------------*/

void games_scene_entry(void)
{
    m1_scene_run(scene_registry, GamesSceneCount, NULL, NULL);
    m1_app_send_q_message(main_q_hdl, Q_EVENT_MENU_EXIT);
}

#endif /* M1_APP_GAMES_ENABLE */
