/* See COPYING.txt for license details. */

/*
 * m1_fw_download.c
 *
 * WiFi firmware download manager and UI.
 *
 * M1 Project
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "app_freertos.h"
#include "m1_fw_download.h"
#include "m1_fw_source.h"
#include "m1_ota_assets.h"
#include "m1_http_client.h"
#include "m1_esp32_rpc.h"
#include "m1_wifi.h"
#include "m1_fw_update.h"
#include "m1_fw_update_bl.h"
#include "m1_esp32_hal.h"
#include "esp_app_main.h"
#include "m1_display.h"
#include "m1_lcd.h"
#include "m1_system.h"
#include "m1_tasks.h"
#include "m1_watchdog.h"
#include "m1_file_browser.h"
#include "m1_log_debug.h"
#include "m1_scene.h"
#include "m1_submenu.h"
#include "m1_button_bar.h"
#include "text_scroll.h"

#define FW_DL_TAG "FW_DL"


/* Display layout constants */
#define DL_CONFIRM_TITLE_Y   10  /* Text baseline within the scene header */
#define DL_PROGRESS_BAR_X    4
#define DL_PROGRESS_BAR_Y   30
#define DL_PROGRESS_BAR_W  120
#define DL_PROGRESS_BAR_H   10
#define DL_PROGRESS_UPDATE_BYTES  8192  /* Update display every 8KB */

/* Forward declarations */
bool fw_download_ui_select_source(const fw_source_t *sources, uint8_t count,
                                  uint8_t *selected, const char *title);
static bool dl_progress_callback(uint32_t downloaded, uint32_t total);
__attribute__((noinline)) void fw_download_ui_show_message(const char *line1, const char *line2);
bool fw_download_ui_wait_ok_or_back(void);

/* State for progress callback (used by dl_progress_callback) */
static uint32_t s_dl_downloaded;

/*
 * Draw a two-line message on screen.
 */
__attribute__((noinline)) void fw_download_ui_show_message(const char *line1, const char *line2)
{
	m1_u8g2_firstpage();
	do {
		u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		if (line1)
			u8g2_DrawStr(&m1_u8g2, 4, 20, line1);
		if (line2)
			u8g2_DrawStr(&m1_u8g2, 4, 36, line2);
	} while (m1_u8g2_nextpage());
}

/*
 * Wait for OK or BACK button press.
 * Returns true if OK pressed, false if BACK pressed.
 */
bool fw_download_ui_wait_ok_or_back(void)
{
	S_M1_Main_Q_t q_item;
	S_M1_Buttons_Status btn;

	for (;;)
	{
		if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) == pdTRUE)
		{
			if (q_item.q_evt_type == Q_EVENT_KEYPAD)
			{
				xQueueReceive(button_events_q_hdl, &btn, 0);
				if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					xQueueReset(main_q_hdl);
					return true;
				}
				if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					xQueueReset(main_q_hdl);
					return false;
				}
			}
		}
	}
}

/*
 * Generic list selection with scrolling.
 * Returns true if user selected (index in *selected), false if BACK pressed.
 */
bool fw_download_ui_select_from_list(const char *title, const char **items, uint8_t count, uint8_t *selected)
{
	S_M1_Main_Q_t q_item;
	S_M1_Buttons_Status btn;
	subghz_submenu_model_t model;
	M1SceneApp app = {0};

	if (count == 0)
		return false;

	subghz_submenu_model_init(&model, count, M1_MENU_VIS(count));
	m1_submenu_draw(&model, title, items);

	for (;;)
	{
		TickType_t wait = m1_menu_text_scroll_active() ?
		                  pdMS_TO_TICKS(TEXT_SCROLL_INTERVAL_MS) : portMAX_DELAY;
		if (xQueueReceive(main_q_hdl, &q_item, wait) == pdTRUE)
		{
			if (q_item.q_evt_type == Q_EVENT_KEYPAD)
			{
				xQueueReceive(button_events_q_hdl, &btn, 0);

				if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
					m1_submenu_event(&app, M1SceneEventUp, &model, NULL);
				else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
					m1_submenu_event(&app, M1SceneEventDown, &model, NULL);
				else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					*selected = model.selected;
					xQueueReset(main_q_hdl);
					return true;
				}
				else if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					xQueueReset(main_q_hdl);
					return false;
				}
				m1_submenu_draw(&model, title, items);
			}
		}
		else if (m1_menu_text_scroll_tick())
		{
			m1_submenu_draw(&model, title, items);
		}
	}
}

/*
 * Show the source selection screen.
 */
bool fw_download_ui_select_source(const fw_source_t *sources, uint8_t count,
                                  uint8_t *selected, const char *title)
{
	const char *names[FW_SOURCE_MAX];
	for (uint8_t i = 0; i < count; i++)
		names[i] = sources[i].name;

	return fw_download_ui_select_from_list(title, names, count, selected);
}

/*
 * Show the release selection screen.
 */
bool fw_download_ui_select_release(const fw_release_t *releases, uint8_t count,
                                   uint8_t *selected)
{
	const char *names[FW_RELEASE_MAX];
	char display_names[FW_RELEASE_MAX][FW_RELEASE_NAME_LEN];

	for (uint8_t i = 0; i < count; i++)
	{
		/* Show tag (version) - more concise than full name */
		if (releases[i].tag[0])
			snprintf(display_names[i], sizeof(display_names[i]), "%s", releases[i].tag);
		else
			snprintf(display_names[i], sizeof(display_names[i]), "%s", releases[i].name);
		names[i] = display_names[i];
	}

	return fw_download_ui_select_from_list("Select Release", names, count, selected);
}

/*
 * Show the download confirmation screen.
 */
bool fw_download_ui_confirm_download(const fw_release_t *release, const char *title)
{
	char size_str[24];

	/* Format file size */
	if (release->asset_size > 0)
	{
		if (release->asset_size >= 1024 * 1024)
			snprintf(size_str, sizeof(size_str), "Size: %lu.%02lu MB",
			         (unsigned long)(release->asset_size / (1024 * 1024)),
			         (unsigned long)((release->asset_size % (1024 * 1024)) * 100 / (1024 * 1024)));
		else
			snprintf(size_str, sizeof(size_str), "Size: %lu KB",
			         (unsigned long)(release->asset_size / 1024));
	}
	else
	{
		strncpy(size_str, "Size: unknown", sizeof(size_str));
	}

	/* Truncate asset name for display (max 22 chars + 2 for ".." + NUL) */
	char name_str[25];
	strncpy(name_str, release->asset_name, 22);
	name_str[22] = '\0';
	if (strlen(release->asset_name) > 22)
		strcpy(name_str + 20, "..");

	m1_u8g2_firstpage();
	do {
		u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);

		/* Title */
		u8g2_DrawStr(&m1_u8g2, 2, DL_CONFIRM_TITLE_Y, title);
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		/* File info */
		u8g2_DrawStr(&m1_u8g2, 4, 24, name_str);
		u8g2_DrawStr(&m1_u8g2, 4, 34, size_str);
		u8g2_DrawStr(&m1_u8g2, 4, 44, release->tag);

		/* Bottom bar: OK to download */
		m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Fetch", NULL, NULL);
	} while (m1_u8g2_nextpage());

	return fw_download_ui_wait_ok_or_back();
}

/*
 * Draw download progress screen.
 */
static void dl_draw_progress(uint32_t downloaded, uint32_t total)
{
	char status_str[24];
	char size_str[24];
	uint8_t pct = 0;
	uint8_t bar_fill;

	if (total > 0)
		pct = (uint8_t)((uint64_t)downloaded * 100 / total);

	bar_fill = (uint8_t)((uint32_t)pct * DL_PROGRESS_BAR_W / 100);

	/* Format status strings */
	snprintf(status_str, sizeof(status_str), "Downloading... %u%%", pct);

	if (total > 0)
		snprintf(size_str, sizeof(size_str), "%lu / %lu KB",
		         (unsigned long)(downloaded / 1024),
		         (unsigned long)(total / 1024));
	else
		snprintf(size_str, sizeof(size_str), "%lu KB",
		         (unsigned long)(downloaded / 1024));

	m1_u8g2_firstpage();
	do {
		u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);

		/* Title */
		u8g2_DrawStr(&m1_u8g2, 4, 14, status_str);

		/* Progress bar outline */
		u8g2_DrawRFrame(&m1_u8g2, DL_PROGRESS_BAR_X, DL_PROGRESS_BAR_Y,
		                DL_PROGRESS_BAR_W, DL_PROGRESS_BAR_H, 2);

		/* Progress bar fill */
		if (bar_fill > 2)
			u8g2_DrawRBox(&m1_u8g2, DL_PROGRESS_BAR_X + 1, DL_PROGRESS_BAR_Y + 1,
			              bar_fill - 2, DL_PROGRESS_BAR_H - 2,
			              bar_fill > 4 ? 1 : 0);

		/* Size info */
		u8g2_DrawStr(&m1_u8g2, 4, 52, size_str);
	} while (m1_u8g2_nextpage());
}

/*
 * Progress callback for http_download_to_file.
 * Updates the display and checks for cancel (BACK button).
 */
static bool dl_progress_callback(uint32_t downloaded, uint32_t total)
{
	s_dl_downloaded = downloaded;

	m1_wdt_reset();

	/* Update display periodically to avoid excessive redraws */
	static uint32_t last_display_update = 0;
	if (downloaded == 0)
		last_display_update = 0; /* reset on new download */
	if (downloaded - last_display_update >= DL_PROGRESS_UPDATE_BYTES
	    || downloaded == 0 || (total > 0 && downloaded >= total))
	{
		dl_draw_progress(downloaded, total);
		last_display_update = downloaded;
	}

	/* Non-blocking check for BACK button to cancel */
	S_M1_Main_Q_t q_item;
	S_M1_Buttons_Status btn;
	if (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE)
	{
		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				return false; /* cancel download */
			}
		}
	}

	return true; /* continue */
}

/*
 * Perform the actual download of a firmware release.
 */
http_status_t fw_download_ui_fetch(const char *url, const char *directory,
                                   const char *name, uint32_t size,
                                   uint32_t *downloaded)
{
	char sd_path[128];

	m1_fb_make_dir(directory);
	snprintf(sd_path, sizeof(sd_path), "%s/%s", directory, name);

	s_dl_downloaded = 0;
	dl_draw_progress(0, size);

	http_status_t status = http_download_to_file(url, sd_path, dl_progress_callback, 60);
	if (downloaded)
		*downloaded = s_dl_downloaded;
	return status;
}

#define DL_OTA_ZIP_PATH FW_DOWNLOAD_DIR "/m1-assets-essential.zip"

/*
 * Show download result and offer to flash.
 */
bool fw_download_ui_offer_update(const fw_release_t *release, uint32_t downloaded)
{
	char msg[32];
	snprintf(msg, sizeof(msg), "%lu KB downloaded", (unsigned long)(downloaded / 1024));

	m1_u8g2_firstpage();
	do {
		u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_DrawStr(&m1_u8g2, 4, 16, "Download complete!");
		u8g2_DrawStr(&m1_u8g2, 4, 28, msg);
		u8g2_DrawStr(&m1_u8g2, 4, 38, release->asset_name);
		u8g2_DrawStr(&m1_u8g2, 4, 48, "Ready to update");
		m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Update", NULL, NULL);
	} while (m1_u8g2_nextpage());
	return fw_download_ui_wait_ok_or_back();
}

void fw_download_ui_show_error(http_status_t status)
{
	if (status == HTTP_ERR_CANCELLED)
	{
		fw_download_ui_show_message("Download cancelled", NULL);
		vTaskDelay(pdMS_TO_TICKS(2000));
		return;
	}
	const char *err_msg;
	switch (status)
	{
		case HTTP_ERR_NO_WIFI:        err_msg = "WiFi not connected"; break;
		case HTTP_ERR_DNS_FAIL:       err_msg = "DNS lookup failed"; break;
		case HTTP_ERR_CONNECT_FAIL:   err_msg = "Connection failed"; break;
		case HTTP_ERR_TIMEOUT:        err_msg = "Download timed out"; break;
		case HTTP_ERR_HTTP_ERROR:     err_msg = "Server error"; break;
		case HTTP_ERR_SD_WRITE_FAIL:  err_msg = "SD write error"; break;
		case HTTP_ERR_SD_OPEN_FAIL:   err_msg = "Cannot create file"; break;
		case HTTP_ERR_REDIRECT_LOOP:  err_msg = "Too many redirects"; break;
		case HTTP_ERR_PARSE_FAIL:     err_msg = "Bad server response"; break;
		case HTTP_ERR_NO_MEM:         err_msg = "ESP32 out of memory"; break;
		case HTTP_ERR_UNSUPPORTED_TRANSPORT: err_msg = "Update ESP32 firmware"; break;
		default:                       err_msg = "Download failed"; break;
	}
	fw_download_ui_show_message("Error:", err_msg);
	m1_wdt_reset();
	vTaskDelay(pdMS_TO_TICKS(3000));
}

uint8_t fw_download_ui_load_sources(fw_source_t *sources, const char *category)
{
	fw_download_ui_show_message("Loading sources...", NULL);
	uint8_t count = fw_source_load_config_filtered(sources, category);
	if (count == 0)
	{
		fw_source_append_category_defaults(category);
		count = fw_source_load_config_filtered(sources, category);
	}
	if (count == 0)
	{
		fw_download_ui_show_message(strcmp(category, "esp32") == 0 ?
		                            "No ESP32 sources" : "No sources found",
		                            "Check fw_sources.txt");
		m1_wdt_reset();
		vTaskDelay(pdMS_TO_TICKS(2500));
	}
	return count;
}

uint8_t fw_download_ui_load_releases(const fw_source_t *source, fw_release_t *releases)
{
	fw_download_ui_show_message("Fetching releases...", source->name);
	m1_wdt_reset();
	http_status_t status = HTTP_OK;
	uint8_t count = fw_source_fetch_releases(source, releases, &status);
	if (count == 0)
	{
		const char *reason = http_status_str(status);
		if (!reason && status == HTTP_OK)
			reason = "No matching assets";
		fw_download_ui_show_message("No releases found", reason);
		vTaskDelay(pdMS_TO_TICKS(2000));
	}
	return count;
}

bool fw_download_ui_finish(bool ready)
{
	xQueueReset(main_q_hdl);
	m1_esp32_deinit();
	m1_esp32_rpc_foreground_release();
	return ready;
}

bool fw_download_ui_begin(void)
{
	m1_esp32_rpc_foreground_acquire();
#ifdef M1_APP_WIFI_CONNECT_ENABLE
	if (wifi_is_connected())
	{
		if (!m1_esp32_get_init_status())
			m1_esp32_init();
		if (m1_esp32_active_transport() != ESP32_TRANSPORT_RPC &&
		    !get_esp32_main_init_status())
			esp32_main_init();
	}
#endif
	if (http_is_ready())
		return true;
	fw_download_ui_show_message("WiFi not connected", "Connect first");
	m1_wdt_reset();
	vTaskDelay(pdMS_TO_TICKS(2500));
	return fw_download_ui_finish(false);
}

/*
 * Main entry point for firmware download UI.
 */
bool fw_download_start(void)
{
	fw_source_t sources[FW_SOURCE_MAX];
	fw_release_t releases[FW_RELEASE_MAX];
	uint8_t source_count, release_count;
	uint8_t selected;
	http_status_t dl_status;

	/* Step 1: Acquire ESP32 and check WiFi. */
	if (!fw_download_ui_begin())
		return false;

	/* Step 2: Load source configuration (M1 firmware sources only) */
	source_count = fw_download_ui_load_sources(sources, "firmware");
	if (source_count == 0)
		return fw_download_ui_finish(false);

source_selection:
	/* Step 3: Show source list */
	if (!fw_download_ui_select_source(sources, source_count, &selected, "Select Source"))
	{
		return fw_download_ui_finish(false); /* BACK pressed */
	}

	/* Step 4: Fetch releases for selected source */
	release_count = fw_download_ui_load_releases(&sources[selected], releases);
	if (release_count == 0)
		goto source_selection;

	/* Step 5: Show release list */
	uint8_t rel_sel;
	if (!fw_download_ui_select_release(releases, release_count, &rel_sel))
		goto source_selection; /* BACK → return to source list */

	/* Step 6: Confirm download */
	if (!fw_download_ui_confirm_download(&releases[rel_sel], "Confirm Download"))
		goto source_selection; /* BACK → return to source list */

	/* Step 7: Download Hapax firmware and its essential assets. */
	uint32_t firmware_downloaded = 0;
	dl_status = fw_download_ui_fetch(releases[rel_sel].download_url, FW_DOWNLOAD_DIR,
	                                 releases[rel_sel].asset_name,
	                                 releases[rel_sel].asset_size, &firmware_downloaded);
	if (dl_status == HTTP_OK &&
	    strcmp(sources[selected].github.owner, "hapaxx11") == 0 &&
	    strcmp(sources[selected].github.repo, "M1") == 0)
	{
		char asset_url[FW_RELEASE_URL_LEN];
		if (!m1_ota_assets_essential_url(releases[rel_sel].download_url,
		                                 asset_url, sizeof(asset_url)))
			dl_status = HTTP_ERR_INVALID_ARG;
		else
			dl_status = fw_download_ui_fetch(asset_url, FW_DOWNLOAD_DIR,
			                                 "m1-assets-essential.zip", 0, NULL);
		if (dl_status == HTTP_OK && !m1_ota_assets_install(DL_OTA_ZIP_PATH))
			dl_status = HTTP_ERR_SD_WRITE_FAIL;
	}

	/* Step 8: Show result and load the downloaded image when Update is chosen. */
	bool ready = false;
	if (dl_status == HTTP_OK)
		ready = fw_download_ui_offer_update(&releases[rel_sel], firmware_downloaded) &&
		        firmware_update_select_image(FW_DOWNLOAD_DIR, releases[rel_sel].asset_name);
	else
		fw_download_ui_show_error(dl_status);

	return fw_download_ui_finish(ready);
}
