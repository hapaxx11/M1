/* See COPYING.txt for license details. */

/*
 * m1_esp32_fw_download.c
 *
 * ESP32-C6 firmware download manager.
 * Downloads firmware images (.bin + .md5) from GitHub Releases to SD card.
 *
 * The key difference from M1 firmware download (m1_fw_download.c) is that
 * ESP32 firmware requires BOTH a .bin and a .md5 sidecar file.  The .md5
 * URL is constructed from the .bin URL by replacing the extension.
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
#include "m1_esp32_fw_download.h"
#include "m1_fw_download.h"
#include "m1_esp32_fw_update.h"
#include "m1_fw_source.h"
#include "m1_http_client.h"
#include "m1_esp32_rpc.h"
#include "m1_wifi.h"
#include "m1_esp32_hal.h"
#include "esp_app_main.h"
#include "m1_display.h"
#include "m1_lcd.h"
#include "m1_system.h"
#include "m1_tasks.h"
#include "m1_watchdog.h"
#include "m1_file_browser.h"
#include "m1_log_debug.h"

#define ESP32_DL_TAG "ESP32_DL"


#define EDL_SD_PATH_SIZE 128

/* Large buffers in static storage to avoid stack overflow in menu task.
 * Safe: only one blocking delegate runs at a time. */
static fw_source_t  s_edl_sources[FW_SOURCE_MAX];
static fw_release_t s_edl_releases[FW_RELEASE_MAX];
static char         s_edl_sd_path[EDL_SD_PATH_SIZE];
static char         s_edl_md5_url[FW_RELEASE_URL_LEN];
static char         s_edl_md5_name[FW_RELEASE_ASSET_LEN];

/*
 * Draw download progress screen.
 */
/*
 * Construct the .md5 URL from the .bin URL by replacing the extension.
 */
static bool build_md5_name(const char *bin_url, char *md5_url, size_t md5_url_size)
{
	size_t len = strlen(bin_url);

	/* Must end with ".bin" */
	if (len < 4 || strcmp(bin_url + len - 4, ".bin") != 0)
		return false;
	/* Output is same length as input (".md5" == ".bin") + NUL */
	if (len + 1 > md5_url_size)
		return false;

	memcpy(md5_url, bin_url, len - 4);
	memcpy(md5_url + len - 4, ".md5", 5); /* includes NUL */
	return true;
}

/*
 * Construct the .md5 filename from the .bin filename.
 */
/*
 * Main entry point for ESP32 firmware download UI.
 */
bool esp32_fw_download_start(void)
{
	fw_source_t  *sources  = s_edl_sources;
	fw_release_t *releases = s_edl_releases;
	char         *sd_path  = s_edl_sd_path;
	char         *md5_url  = s_edl_md5_url;
	char         *md5_name = s_edl_md5_name;
	uint8_t source_count, release_count;
	uint8_t selected;
	http_status_t dl_status;
	bool ready = false;
	uint32_t downloaded = 0;

	/* Step 1: Acquire ESP32 and check WiFi. */
	if (!fw_download_ui_begin())
		return false;

	/* Step 2: Load ESP32 firmware sources */
	source_count = fw_download_ui_load_sources(sources, "esp32");
	if (source_count == 0)
		return fw_download_ui_finish(false);

source_selection:
	;
	/* Step 3: Show source list */
	if (!fw_download_ui_select_source(sources, source_count, &selected, "ESP32 FW Source"))
	{
		return fw_download_ui_finish(false);
	}

	/* Step 4: Fetch releases */
	release_count = fw_download_ui_load_releases(&sources[selected], releases);
	if (release_count == 0)
		goto source_selection;

	/* Step 5: Show release list */
	uint8_t rel_sel;
	if (!fw_download_ui_select_release(releases, release_count, &rel_sel))
		goto source_selection;

	/* Step 6: Confirm download */
	if (!fw_download_ui_confirm_download(&releases[rel_sel], "Download ESP32 FW"))
		goto source_selection;

	/* Step 7: Download .bin */
	{
		const fw_release_t *rel = &releases[rel_sel];

		dl_status = fw_download_ui_fetch(rel->download_url, ESP32_FW_DOWNLOAD_DIR,
		                                 rel->asset_name, rel->asset_size, &downloaded);

		if (dl_status != HTTP_OK)
		{
			fw_download_ui_show_error(dl_status);
			return fw_download_ui_finish(false);
		}

		/* Step 8: Download .md5 sidecar */
		if (!build_md5_name(rel->download_url, md5_url, FW_RELEASE_URL_LEN) ||
		    !build_md5_name(rel->asset_name, md5_name, FW_RELEASE_ASSET_LEN))
		{
			fw_download_ui_show_message("BIN downloaded", "MD5 name error");
			m1_wdt_reset();
			vTaskDelay(pdMS_TO_TICKS(3000));
			return fw_download_ui_finish(false);
		}

		snprintf(sd_path, EDL_SD_PATH_SIZE, "%s/%s",
		         ESP32_FW_DOWNLOAD_DIR, md5_name);

		fw_download_ui_show_message("Downloading MD5...", md5_name);
		m1_wdt_reset();

		dl_status = http_download_to_file(md5_url, sd_path, NULL, 30);

		if (dl_status != HTTP_OK)
		{
			fw_download_ui_show_message("BIN OK, MD5 failed", "Flash manually");
			m1_wdt_reset();
			vTaskDelay(pdMS_TO_TICKS(3000));
			return fw_download_ui_finish(false);
		}

		/* Step 9: Show success */
		if (fw_download_ui_offer_update(rel, downloaded))
			ready = setting_esp32_select_image(ESP32_FW_DOWNLOAD_DIR, rel->asset_name);
	}

	return fw_download_ui_finish(ready);
}
