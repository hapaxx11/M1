/* See COPYING.txt for license details. */

#ifndef PAGER_TIME_SYNC_H
#define PAGER_TIME_SYNC_H

#include "flex_receiver.h"
#include "m1_clock_util.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    PAGER_TIME_SYNC_OFF = 0,
    PAGER_TIME_SYNC_PARTIAL,
    PAGER_TIME_SYNC_FULL,
    PAGER_TIME_SYNC_COUNT,
} PagerTimeSyncMode;

bool pager_time_sync_adjust(PagerTimeSyncMode mode,
                            const FlexFrameTiming *timing, uint32_t now_ms,
                            const clock_time_t *current, clock_time_t *target);

#endif /* PAGER_TIME_SYNC_H */
