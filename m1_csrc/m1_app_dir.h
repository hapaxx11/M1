/* See COPYING.txt for license details. */

#ifndef M1_APP_DIR_H
#define M1_APP_DIR_H

#include <stdbool.h>
#include <stdint.h>

bool m1app_dir_read(const char *path, uint16_t index, char *name,
                    uint16_t name_max, uint8_t *attrib, uint32_t *size);

#endif
