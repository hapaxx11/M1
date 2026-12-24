/* See COPYING.txt for license details. */

#ifndef WIFI_BOOT_CONFIG_H
#define WIFI_BOOT_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WIFI_BOOT_PRIMARY_NONE UINT8_MAX

typedef struct
{
    uint8_t primary_index;
    bool auto_connect;
} wifi_boot_config_t;

typedef enum
{
    WIFI_BOOT_CONNECT_IDLE = 0,
    WIFI_BOOT_CONNECTING,
    WIFI_BOOT_CONNECTED,
    WIFI_BOOT_CONNECT_FAILED
} wifi_boot_connect_state_t;

typedef enum
{
    WIFI_BOOT_MENU_ICON_WIFI = 0,
    WIFI_BOOT_MENU_ICON_HOURGLASS,
    WIFI_BOOT_MENU_ICON_CLEAR
} wifi_boot_menu_icon_t;

static inline bool wifi_boot_resolve_connection(bool cached, bool query_ok,
                                                bool live_connected)
{
    return query_ok ? live_connected : cached;
}

static inline wifi_boot_menu_icon_t wifi_boot_menu_icon(
    wifi_boot_connect_state_t state)
{
    if (state == WIFI_BOOT_CONNECTING)
        return WIFI_BOOT_MENU_ICON_HOURGLASS;
    if (state == WIFI_BOOT_CONNECTED)
        return WIFI_BOOT_MENU_ICON_WIFI;
    if (state == WIFI_BOOT_CONNECT_FAILED)
        return WIFI_BOOT_MENU_ICON_CLEAR;
    return WIFI_BOOT_MENU_ICON_WIFI;
}

static inline wifi_boot_menu_icon_t wifi_boot_splash_icon(
    wifi_boot_connect_state_t state)
{
    if (state == WIFI_BOOT_CONNECTING)
        return WIFI_BOOT_MENU_ICON_HOURGLASS;
    if (state == WIFI_BOOT_CONNECTED)
        return WIFI_BOOT_MENU_ICON_WIFI;
    return WIFI_BOOT_MENU_ICON_CLEAR;
}

static inline void wifi_boot_config_reset(wifi_boot_config_t *config)
{
    if (config == NULL)
        return;
    config->primary_index = WIFI_BOOT_PRIMARY_NONE;
    config->auto_connect = false;
}

static inline bool wifi_boot_config_set_primary(wifi_boot_config_t *config,
                                                 uint8_t index,
                                                 uint8_t saved_count)
{
    if (config == NULL || index >= saved_count)
        return false;
    config->primary_index = index;
    config->auto_connect = true;
    return true;
}

static inline void wifi_boot_config_set_enabled(wifi_boot_config_t *config,
                                                bool enabled)
{
    if (config != NULL)
        config->auto_connect = enabled &&
                               config->primary_index != WIFI_BOOT_PRIMARY_NONE;
}

static inline bool wifi_boot_config_toggle(wifi_boot_config_t *config,
                                           uint8_t saved_count)
{
    if (config == NULL)
        return false;
    if (config->auto_connect)
    {
        config->auto_connect = false;
        return true;
    }
    if (config->primary_index >= saved_count)
        return false;
    config->auto_connect = true;
    return true;
}

static inline bool wifi_boot_config_target(const wifi_boot_config_t *config,
                                           uint8_t saved_count,
                                           uint8_t *out_index)
{
    if (config == NULL || out_index == NULL || !config->auto_connect ||
        config->primary_index >= saved_count)
        return false;
    *out_index = config->primary_index;
    return true;
}

static inline void wifi_boot_config_on_delete(wifi_boot_config_t *config,
                                              uint8_t deleted_index)
{
    if (config == NULL || config->primary_index == WIFI_BOOT_PRIMARY_NONE)
        return;
    if (config->primary_index == deleted_index)
    {
        wifi_boot_config_reset(config);
    }
    else if (config->primary_index > deleted_index)
    {
        config->primary_index--;
    }
}

#endif /* WIFI_BOOT_CONFIG_H */
