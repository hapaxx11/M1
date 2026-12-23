/* See COPYING.txt for license details. */

#include "m1_app_dir.h"
#include "ff.h"
#include <string.h>

bool m1app_dir_read(const char *path, uint16_t index, char *name,
                    uint16_t name_max, uint8_t *attrib, uint32_t *size)
{
    if (!path || !name || name_max == 0u)
        return false;

    DIR dir;
    FILINFO info;
    if (f_opendir(&dir, path) != FR_OK)
        return false;

    bool found = false;
    for (;;) {
        const FRESULT result = f_readdir(&dir, &info);
        if (result != FR_OK || info.fname[0] == '\0')
            break;
        if ((info.fattrib & AM_DIR) != 0u)
            continue;
        if (index-- != 0u)
            continue;
        strncpy(name, info.fname, name_max - 1u);
        name[name_max - 1u] = '\0';
        if (attrib)
            *attrib = info.fattrib;
        if (size)
            *size = info.fsize;
        found = true;
        break;
    }
    f_closedir(&dir);
    return found;
}
