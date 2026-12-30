/* See COPYING.txt for license details. */

#ifndef M1_OTA_ASSETS_H_
#define M1_OTA_ASSETS_H_

#include <stdbool.h>
#include <stddef.h>

bool m1_ota_assets_essential_url(const char *firmware_url, char *output, size_t output_size);
bool m1_ota_assets_install(const char *zip_path);

#endif
