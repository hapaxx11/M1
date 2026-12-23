/* See COPYING.txt for license details. */

#ifndef APP_FILE_BROWSER_H
#define APP_FILE_BROWSER_H

#include <stdbool.h>
#include <stdint.h>

bool app_file_browser_pick(const char *dir, const char *extension,
                           char *out_path, uint16_t out_max);

#endif
