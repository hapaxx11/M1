/* See COPYING.txt for license details. */

#include "pager_time_sync.h"

#define PAGER_TIME_SYNC_MAX_AGE_MS 5000U
#define PAGER_TIME_SYNC_MIN_ADJUST_S 2
#define PAGER_GPS_UTC_OFFSET_S 18U
#define PAGER_SECONDS_PER_DAY 86400

bool pager_time_sync_adjust(PagerTimeSyncMode mode,
                            const FlexFrameTiming *timing, uint32_t now_ms,
                            const clock_time_t *current, clock_time_t *target)
{
    if (mode == PAGER_TIME_SYNC_OFF || mode >= PAGER_TIME_SYNC_COUNT ||
        timing == NULL || current == NULL || target == NULL || timing->chase ||
        now_ms - timing->tick_ms > PAGER_TIME_SYNC_MAX_AGE_MS ||
        (mode == PAGER_TIME_SYNC_FULL && !timing->clock_valid))
        return false;

    const uint32_t age_ms = now_ms - timing->tick_ms;
    const uint32_t gps_seconds =
        ((uint32_t)timing->cycle * 240000U + (uint32_t)timing->frame * 1875U +
         age_ms + 500U) / 1000U;
    const uint32_t gps_second = gps_seconds % 3600U;
    const int32_t second = (int32_t)((gps_second + 3600U - PAGER_GPS_UTC_OFFSET_S) % 3600U);
    int32_t adjustment = second - ((int32_t)current->minute * 60 + current->second);
    uint8_t hour = current->hour;
    if (mode == PAGER_TIME_SYNC_FULL)
    {
        hour = (timing->hour + gps_seconds / 3600U + 24U - timing->standard_time -
                (gps_second < PAGER_GPS_UTC_OFFSET_S)) % 24U;
        adjustment += ((int32_t)hour - current->hour) * 3600;
    }
    else
    {
        if (adjustment > 1800)
            adjustment -= 3600;
        if (adjustment < -1800)
            adjustment += 3600;
    }
    if (adjustment > -PAGER_TIME_SYNC_MIN_ADJUST_S &&
        adjustment < PAGER_TIME_SYNC_MIN_ADJUST_S)
        return false;

    *target = *current;
    if (mode == PAGER_TIME_SYNC_FULL)
    {
        target->hour = hour;
        target->minute = (uint8_t)(second / 60);
        target->second = (uint8_t)(second % 60);
        return true;
    }

    int32_t day_seconds = (int32_t)current->hour * 3600 + current->minute * 60 +
                          current->second + adjustment;
    int8_t day_adjustment = 0;
    while (day_seconds < 0)
    {
        day_seconds += PAGER_SECONDS_PER_DAY;
        day_adjustment--;
    }
    while (day_seconds >= PAGER_SECONDS_PER_DAY)
    {
        day_seconds -= PAGER_SECONDS_PER_DAY;
        day_adjustment++;
    }
    clock_adjust_days(target, day_adjustment);
    target->hour = (uint8_t)(day_seconds / 3600);
    target->minute = (uint8_t)((day_seconds % 3600) / 60);
    target->second = (uint8_t)(day_seconds % 60);
    return true;
}
