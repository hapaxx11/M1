/* See COPYING.txt for license details. */

#ifndef PAGER_FILTER_H
#define PAGER_FILTER_H

#include "pager_message.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    PAGER_KIND_FILTER_ALL = 0,
    PAGER_KIND_FILTER_ALPHA,
    PAGER_KIND_FILTER_NUMERIC,
    PAGER_KIND_FILTER_TONE,
    PAGER_KIND_FILTER_BINARY,
    PAGER_KIND_FILTER_COUNT,
} PagerKindFilter;

PagerKindFilter pager_message_kind(const pager_message_t *message);
const char *pager_kind_filter_name(PagerKindFilter kind);
bool pager_filter_accepts(const pager_message_t *message,
                          bool address_enabled, uint32_t address,
                          PagerKindFilter kind);

#endif /* PAGER_FILTER_H */
