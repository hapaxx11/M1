/* See COPYING.txt for license details. */

/**
 * @file   m1_wifi_scene_general.c
 * @brief  WiFi General/Config sub-menu + general delegates.
 *
 * Scenes covered:
 *   WifiSceneGeneralMenu            — General sub-menu
 *   WifiSceneGeneralViewInfo        — View AP Info delegate
 *   WifiSceneGeneralSelectAps       — Select APs delegate
 *   WifiSceneGeneralSelectStas      — Select STAs delegate
 *   WifiSceneGeneralSaveAps         — Save APs delegate
 *   WifiSceneGeneralLoadAps         — Load APs delegate
 *   WifiSceneGeneralClearAps        — Clear APs delegate
 *   WifiSceneGeneralLoadSsids       — Load SSIDs delegate
 *   WifiSceneGeneralClearSsids      — Clear SSIDs delegate
 *   WifiSceneGeneralJoin            — Join WiFi delegate
 *   WifiSceneGeneralSetMacs         — Set MACs delegate
 *   WifiSceneGeneralSetChan         — Set Channel delegate
 *   WifiSceneGeneralShutdown        — Shutdown WiFi delegate
 *   WifiSceneGeneralSetEpSsid       — Set EP SSID delegate
 *   WifiSceneGeneralSelectEpHtml    — Select EP HTML delegate
 *   WifiSceneGeneralHotspot         — WiFi Hotspot delegate (native SoftAP/NAT)
 *
 * The AP/SSID list-management delegates (Save/Load/Clear APs, Load/Clear
 * SSIDs) are still implemented here but are now reached from the Wardrive
 * sub-menu's export flow (Phase 2 of the WiFi cleanup plan §3.5).  Saved
 * Networks, Status and Disconnect (connect delegates in
 * m1_wifi_scene_connect.c) are surfaced here when M1_APP_WIFI_CONNECT_ENABLE.
 *
 * Submenu model: uses `subghz_submenu_model_t` + `m1_submenu_draw/event` for
 * consistent font-aware layout and automatic visible-count sync.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_wifi_scene.h"
#include "m1_scene.h"
#include "m1_submenu.h"
#include "m1_wifi.h"
#include "m1_wifi_cred.h"
#include "m1_settings.h"
#include "m1_esp32_hal.h"
#include "m1_esp32_rpc.h"
#include "m1_lib.h"
#include "m1_tasks.h"
#include "m1_compile_cfg.h"
#include "esp32_feature_map.h"
#include "m1_esp32_caps.h"

/*==========================================================================*/
/* Blocking delegate macro                                                  */
/*==========================================================================*/

#define DELEGATE(name, fn) \
    static void name##_on_enter(M1SceneApp *app) { \
        (void)app; \
        m1_esp32_rpc_foreground_acquire(); \
        fn(); \
        m1_esp32_deinit(); \
        m1_esp32_rpc_foreground_release(); \
        app->running = true; m1_scene_pop(app); }

/* Capability-gated blocking delegate — shows a "not supported" screen and
 * pops immediately when the required ESP32 capability is absent.  See
 * esp32_feature_map.c for the required-capability table. */
#define DELEGATE_FEATURE(name, fn, fid) \
    static void name##_on_enter(M1SceneApp *app) { \
        (void)app; \
        m1_esp32_rpc_foreground_acquire(); \
        m1_esp32_ensure_init(); \
        if (m1_esp32_require_cap(esp32_feature_required_caps(fid), \
                                  esp32_feature_label(fid))) { fn(); } \
        m1_esp32_deinit(); \
        m1_esp32_rpc_foreground_release(); \
        app->running = true; m1_scene_pop(app); }

/*==========================================================================*/
/* General delegates                                                        */
/*==========================================================================*/

DELEGATE(gen_view_info,   wifi_general_view_ap_info)
DELEGATE(gen_select_aps,  wifi_general_select_aps)
DELEGATE(gen_select_stas, wifi_general_select_stations)
DELEGATE(gen_save_aps,    wifi_general_save_aps)
DELEGATE(gen_load_aps,    wifi_general_load_aps)
DELEGATE(gen_clear_aps,   wifi_general_clear_aps)
DELEGATE(gen_load_ssids,  wifi_general_load_ssids)
DELEGATE(gen_clear_ssids, wifi_general_clear_ssids)
static void gen_join_on_enter(M1SceneApp *app) {
    (void)app;
    m1_esp32_rpc_foreground_acquire();
#ifdef M1_APP_WIFI_CONNECT_ENABLE
    bool was_connected = wifi_is_connected();
#endif
    wifi_general_join_wifi();
    m1_esp32_deinit();
    m1_esp32_rpc_foreground_release();
    app->running = true;
#ifdef M1_APP_WIFI_CONNECT_ENABLE
    if (!was_connected && wifi_is_connected()) {
        m1_scene_replace(app, WifiSceneConnectedMenu);
        return;
    }
#endif
    m1_scene_pop(app);
}
DELEGATE_FEATURE(gen_set_macs,    wifi_general_set_macs,       ESP32_FEATURE_WIFI_SET_MAC)
DELEGATE_FEATURE(gen_set_chan,    wifi_general_set_channel,    ESP32_FEATURE_WIFI_SET_CHAN)
DELEGATE_FEATURE(gen_shutdown,   wifi_general_shutdown_wifi,  ESP32_FEATURE_WIFI_DISCONNECT)
DELEGATE(gen_ep_ssid,     wifi_general_set_ep_ssid)
DELEGATE(gen_ep_html,     wifi_general_select_ep_html)
DELEGATE_FEATURE(gen_hotspot,     wifi_general_hotspot,        ESP32_FEATURE_WIFI_HOTSPOT)

const M1SceneHandlers wifi_scene_gen_view_info_handlers   = { .on_enter = gen_view_info_on_enter   };
const M1SceneHandlers wifi_scene_gen_select_aps_handlers  = { .on_enter = gen_select_aps_on_enter  };
const M1SceneHandlers wifi_scene_gen_select_stas_handlers = { .on_enter = gen_select_stas_on_enter };
const M1SceneHandlers wifi_scene_gen_save_aps_handlers    = { .on_enter = gen_save_aps_on_enter    };
const M1SceneHandlers wifi_scene_gen_load_aps_handlers    = { .on_enter = gen_load_aps_on_enter    };
const M1SceneHandlers wifi_scene_gen_clear_aps_handlers   = { .on_enter = gen_clear_aps_on_enter   };
const M1SceneHandlers wifi_scene_gen_load_ssids_handlers  = { .on_enter = gen_load_ssids_on_enter  };
const M1SceneHandlers wifi_scene_gen_clear_ssids_handlers = { .on_enter = gen_clear_ssids_on_enter };
const M1SceneHandlers wifi_scene_gen_join_handlers        = { .on_enter = gen_join_on_enter        };
const M1SceneHandlers wifi_scene_gen_set_macs_handlers    = { .on_enter = gen_set_macs_on_enter    };
const M1SceneHandlers wifi_scene_gen_set_chan_handlers     = { .on_enter = gen_set_chan_on_enter     };
const M1SceneHandlers wifi_scene_gen_shutdown_handlers    = { .on_enter = gen_shutdown_on_enter    };
const M1SceneHandlers wifi_scene_gen_ep_ssid_handlers     = { .on_enter = gen_ep_ssid_on_enter     };
const M1SceneHandlers wifi_scene_gen_ep_html_handlers     = { .on_enter = gen_ep_html_on_enter     };
const M1SceneHandlers wifi_scene_gen_hotspot_handlers     = { .on_enter = gen_hotspot_on_enter     };

/*==========================================================================*/
/* General sub-menu                                                         */
/*==========================================================================*/

#ifdef M1_APP_WIFI_CONNECT_ENABLE
#define GENERAL_ITEM_COUNT  14
#define GENERAL_BOOT_WIFI_INDEX 13
#else
#define GENERAL_ITEM_COUNT  10
#endif

static const char *const general_labels[GENERAL_ITEM_COUNT] = {
    "View AP Info", "Select APs", "Select STAs",
    "Join WiFi", "Set MACs", "Set Channel",
    "Shutdown WiFi", "Set EP SSID", "Select EP HTML", "WiFi Hotspot",
#ifdef M1_APP_WIFI_CONNECT_ENABLE
    "Saved Networks", "Status", "Disconnect", "Boot WiFi [ ]",
#endif
};

static const uint8_t general_targets[GENERAL_ITEM_COUNT] = {
    WifiSceneGeneralViewInfo, WifiSceneGeneralSelectAps, WifiSceneGeneralSelectStas,
    WifiSceneGeneralJoin, WifiSceneGeneralSetMacs, WifiSceneGeneralSetChan,
    WifiSceneGeneralShutdown, WifiSceneGeneralSetEpSsid, WifiSceneGeneralSelectEpHtml,
    WifiSceneGeneralHotspot,
#ifdef M1_APP_WIFI_CONNECT_ENABLE
    WifiSceneSaved, WifiSceneStatus, WifiSceneDisconnect, WifiSceneSaved,
#endif
};

static subghz_submenu_model_t s_general_model;

static void general_menu_enter(M1SceneApp *app)
{
    (void)app;
    if (s_general_model.item_count == 0)
        subghz_submenu_model_init(&s_general_model, GENERAL_ITEM_COUNT,
                                  M1_MENU_VIS(GENERAL_ITEM_COUNT));
    app->need_redraw = true;
}

static bool general_menu_event(M1SceneApp *app, M1SceneEvent ev)
{
#ifdef M1_APP_WIFI_CONNECT_ENABLE
    if (ev == M1SceneEventOk &&
        s_general_model.selected == GENERAL_BOOT_WIFI_INDEX)
    {
        wifi_boot_config_t config = wifi_boot_config_get();
        wifi_credential_t creds[WIFI_CRED_MAX_STORED];
        uint8_t saved_count = wifi_cred_load_all(creds, WIFI_CRED_MAX_STORED);
        memset(creds, 0, sizeof(creds));

        if (!wifi_boot_config_toggle(&config, saved_count))
        {
            m1_scene_push(app, WifiSceneSaved);
            return true;
        }

        wifi_boot_config_set(config);
        settings_save_to_sd();
        app->need_redraw = true;
        return true;
    }
#endif
    return m1_submenu_event(app, ev, &s_general_model, general_targets);
}

static void general_menu_draw(M1SceneApp *app)
{
    (void)app;
#ifdef M1_APP_WIFI_CONNECT_ENABLE
    const char *labels[GENERAL_ITEM_COUNT];
    for (uint8_t i = 0; i < GENERAL_ITEM_COUNT; i++)
        labels[i] = general_labels[i];

    wifi_boot_config_t config = wifi_boot_config_get();
    labels[GENERAL_BOOT_WIFI_INDEX] = config.auto_connect
        ? "Boot WiFi [x]"
        : "Boot WiFi [ ]";
    m1_submenu_draw(&s_general_model, "General", labels);
#else
    m1_submenu_draw(&s_general_model, "General", general_labels);
#endif
}

const M1SceneHandlers wifi_scene_general_menu_handlers = {
    .on_enter = general_menu_enter,
    .on_event = general_menu_event,
    .on_exit  = NULL,
    .draw     = general_menu_draw,
};
