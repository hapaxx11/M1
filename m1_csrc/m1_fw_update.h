/* See COPYING.txt for license details. */

/*
*
* m1_fw_update.h
*
* Firmware update functionality
*
* M1 Project
*
*/

#ifndef M1_FW_UPDATE_H_
#define M1_FW_UPDATE_H_

#include <stdbool.h>

#define FW_DOWNLOAD_DIR  "0:/Firmware"

void firmware_update_init(void);
void firmware_update_exit(void);
bool firmware_update_get_image_file(void);
bool firmware_update_select_image(const char *dir_name, const char *file_name);
void firmware_update_start(void);
void firmware_swap_banks(void);

#endif /* M1_FW_UPDATE_H_ */
