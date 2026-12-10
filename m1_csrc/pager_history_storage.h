/* See COPYING.txt for license details. */

#ifndef PAGER_HISTORY_STORAGE_H
#define PAGER_HISTORY_STORAGE_H

#include "pocsag_receiver.h"

#include <stdbool.h>

bool pager_history_storage_load(pocsag_history_t *history);
bool pager_history_storage_save(const pocsag_history_t *history);

#endif /* PAGER_HISTORY_STORAGE_H */
