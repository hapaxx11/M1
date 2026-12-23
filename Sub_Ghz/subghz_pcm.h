/* See COPYING.txt for license details. */

#ifndef SUBGHZ_PCM_H
#define SUBGHZ_PCM_H

#include <stdbool.h>
#include <stdint.h>

uint16_t subghz_pcm_extract(const uint16_t *pulse_times, uint16_t pulse_count,
                            uint16_t bit_us, uint16_t delta_us,
                            uint16_t reset_us, uint64_t sync,
                            uint8_t sync_bits, bool first_high,
                            uint8_t *payload, uint16_t max_payload_bits);

#endif
