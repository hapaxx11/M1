/* See COPYING.txt for license details. */

#ifndef FW_UPDATE_FLOW_H_
#define FW_UPDATE_FLOW_H_

#include <stdbool.h>
#include <stdint.h>

#define FW_UPDATE_PATH_CAPACITY(directory_limit, filename_limit) \
    ((directory_limit) + (filename_limit) + 2u)

static inline bool fw_update_confirmation_is_flash(uint8_t choice)
{
    return choice == 2u;
}

#endif /* FW_UPDATE_FLOW_H_ */
