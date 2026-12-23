/* See COPYING.txt for license details. */

#include "subghz_pcm.h"
#include "subghz_blocks_math.h"
#include <string.h>

uint16_t subghz_pcm_extract(const uint16_t *pulse_times, uint16_t pulse_count,
                            uint16_t bit_us, uint16_t delta_us,
                            uint16_t reset_us, uint64_t sync,
                            uint8_t sync_bits, bool first_high,
                            uint8_t *payload, uint16_t max_payload_bits)
{
    if (!pulse_times || !payload || bit_us == 0u || sync_bits == 0u ||
        sync_bits > 64u || max_payload_bits == 0u)
        return 0;
    const uint64_t mask = sync_bits == 64u ? UINT64_MAX : (1ULL << sync_bits) - 1u;
    uint64_t window = 0;
    uint16_t payload_bits = 0;
    bool active = false;

    for (uint16_t i = 0; i < pulse_count; i++) {
        const uint16_t duration = pulse_times[i];
        uint16_t units = bit_us == 0u ? 0u : (duration + bit_us / 2u) / bit_us;
        const uint32_t expected = (uint32_t)units * bit_us;
        if (duration >= reset_us || units == 0u ||
            DURATION_DIFF((uint32_t)duration, expected) >=
                (uint32_t)delta_us * units) {
            if (active)
                return payload_bits;
            window = 0;
            payload_bits = 0;
            continue;
        }
        const bool bit = ((i & 1u) == 0u) == first_high;
        while (units-- > 0u) {
            if (!active) {
                window = ((window << 1) | (bit ? 1u : 0u)) & mask;
                if (window == sync) {
                    active = true;
                    payload_bits = 0;
                    memset(payload, 0, (max_payload_bits + 7u) / 8u);
                }
                continue;
            }
            if (bit)
                payload[payload_bits / 8u] |= 1u << (7u - payload_bits % 8u);
            payload_bits++;
            if (payload_bits >= max_payload_bits)
                return payload_bits;
        }
    }
    return active ? payload_bits : 0u;
}
