/* See COPYING.txt for license details. */

#ifndef SUBGHZ_LIVE_CAPTURE_H_
#define SUBGHZ_LIVE_CAPTURE_H_

#include <stdbool.h>
#include <stdint.h>

typedef bool (*SubGhzLiveDecodeFn)(uint16_t pulse_count, void *ctx);

uint8_t subghz_live_capture_feed(uint16_t duration, uint16_t *pulse_times,
                                 uint16_t *pulse_count, uint32_t *gap_total,
                                 bool weather_only, SubGhzLiveDecodeFn decode,
                                 void *ctx);
uint8_t subghz_live_capture_feed_ext(uint16_t duration, uint16_t *pulse_times,
                                     uint16_t *pulse_count, uint32_t *gap_total,
                                     bool weather_only, uint16_t min_pulse,
                                     SubGhzLiveDecodeFn decode, void *ctx);

#endif
