/* See COPYING.txt for license details. */

/*
 * m1_fw_download.h
 *
 * WiFi firmware download manager and UI.
 * Allows users to browse and download firmware images from
 * configured Internet sources (e.g., GitHub Releases).
 *
 * M1 Project
 */

#ifndef M1_FW_DOWNLOAD_H_
#define M1_FW_DOWNLOAD_H_

#include <stdbool.h>
#include <stdint.h>
#include "m1_fw_source.h"

void fw_download_ui_show_message(const char *line1, const char *line2);
bool fw_download_ui_wait_ok_or_back(void);
bool fw_download_ui_select_from_list(const char *title, const char **items,
                                     uint8_t count, uint8_t *selected);
bool fw_download_ui_select_source(const fw_source_t *sources, uint8_t count,
                                  uint8_t *selected, const char *title);
bool fw_download_ui_select_release(const fw_release_t *releases, uint8_t count,
                                   uint8_t *selected);
bool fw_download_ui_confirm_download(const fw_release_t *release, const char *title);
bool fw_download_ui_offer_update(const fw_release_t *release, uint32_t downloaded);
void fw_download_ui_show_error(http_status_t status);
bool fw_download_ui_begin(void);
bool fw_download_ui_finish(bool ready);
uint8_t fw_download_ui_load_sources(fw_source_t *sources, const char *category);
uint8_t fw_download_ui_load_releases(const fw_source_t *source, fw_release_t *releases);
http_status_t fw_download_ui_fetch(const char *url, const char *directory,
                                   const char *name, uint32_t size,
                                   uint32_t *downloaded);

/*
 * Entry point for the "Download from Internet" firmware update sub-menu.
 * Called as a menu sub_func from the firmware update menu.
 *
 * Flow:
 *   1. Check WiFi connected → prompt if not
 *   2. Show source selection list
 *   3. Fetch and show available releases
 *   4. Confirm download
 *   5. Download firmware and Hapax essential assets with progress display
 *   6. Validate/install essentials, then offer the downloaded firmware image
 * Returns true only when the image is validated and the update scene should open.
 */
bool fw_download_start(void);

#endif /* M1_FW_DOWNLOAD_H_ */
