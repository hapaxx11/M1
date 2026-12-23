/* See COPYING.txt for license details. */

#include "subghz_live_capture.h"

#include "m1_sub_ghz_decenc.h"
#include "subghz_pulse_buffer.h"

uint8_t subghz_live_capture_feed(uint16_t duration, uint16_t *pulse_times,
                                 uint16_t *pulse_count, uint32_t *gap_total,
                                 bool weather_only, SubGhzLiveDecodeFn decode,
                                 void *ctx)
{
    return subghz_live_capture_feed_ext(duration, pulse_times, pulse_count,
                                        gap_total, weather_only,
                                        PACKET_PULSE_TIME_MIN, decode, ctx);
}

uint8_t subghz_live_capture_feed_ext(uint16_t duration, uint16_t *pulse_times,
                                     uint16_t *pulse_count, uint32_t *gap_total,
                                     bool weather_only, uint16_t min_pulse,
                                     SubGhzLiveDecodeFn decode, void *ctx)
{
    const uint32_t gap_min = weather_only ? WEATHER_INTERPACKET_GAP_MIN : INTERPACKET_GAP_MIN;

    if (duration < min_pulse)
    {
        *pulse_count = 0;
        *gap_total += duration;
        if (*gap_total > INTERPACKET_GAP_MAX)
        {
            *gap_total = 0;
            return PULSE_DET_IDLE;
        }
        return PULSE_DET_NORMAL;
    }

    if (duration >= gap_min)
    {
        subghz_pulse_buffer_append(pulse_times, pulse_count, PACKET_PULSE_COUNT_MAX, duration);
        bool decoded = false;
        if (*pulse_count >= PACKET_PULSE_COUNT_MIN)
            decoded = decode(*pulse_count, ctx);
        *gap_total = duration;

        if (!decoded)
        {
            if (*pulse_count < PACKET_PULSE_COUNT_MIN ||
                (!weather_only && duration < INTERPACKET_REOPEN_MAX))
                return PULSE_DET_NORMAL;

            if (*pulse_count >= 2u)
            {
                pulse_times[0] = pulse_times[*pulse_count - 2u];
                pulse_times[1] = pulse_times[*pulse_count - 1u];
                *pulse_count = 2u;
            }
            else
                *pulse_count = 0;
            return PULSE_DET_NORMAL;
        }

        *pulse_count = 0;
        return PULSE_DET_EOP;
    }

    if (*pulse_count >= PACKET_PULSE_COUNT_MAX)
    {
        if (weather_only)
            (void)decode(*pulse_count, ctx);
        *pulse_count = 0;
        return PULSE_DET_IDLE;
    }

    subghz_pulse_buffer_append(pulse_times, pulse_count, PACKET_PULSE_COUNT_MAX, duration);
    return PULSE_DET_NORMAL;
}
