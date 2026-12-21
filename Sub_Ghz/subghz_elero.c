/* See COPYING.txt for license details. */

/* Elero FSK PCM codec adapted from KAT's rtl_433 port
 * (KAT BSD-3-Clause; rtl_433 reference GPL-2.0). */

#include "subghz_elero.h"
#include "subghz_blocks_math.h"
#include <string.h>

#define ELERO_BIT_US      13u
#define ELERO_DELTA_US    3u
#define ELERO_RESET_US    4000u
#define ELERO_SYNC_BITS   31u
#define ELERO_SYNC        0x5391D391u
#define ELERO_SYNC_MASK   0x7FFFFFFFu
#define ELERO_MIN_BYTES   29u

static const uint8_t nibble_table[16] = {
    0x0A, 0x03, 0x01, 0x0C, 0x0D, 0x07, 0x0F, 0x06,
    0x00, 0x08, 0x0B, 0x0E, 0x09, 0x02, 0x05, 0x04,
};

static void elero_whiten(uint8_t *data, uint8_t count)
{
    uint8_t key_msb = 0x01;
    uint8_t key_lsb = 0xFF;
    for (uint8_t i = 0; i < count; i++) {
        data[i] ^= key_lsb;
        for (uint8_t bit = 0; bit < 8u; bit++) {
            const uint8_t previous = key_msb;
            key_msb = (key_lsb & 1u) ^ ((key_lsb >> 5) & 1u);
            key_lsb = (key_lsb >> 1) | ((previous << 7) & 0x80u);
        }
    }
}

static void elero_decode_command(uint8_t msg[8])
{
    for (uint8_t i = 0; i < 8u; i++) {
        msg[i] = (uint8_t)((nibble_table[msg[i] >> 4] << 4) |
                           nibble_table[msg[i] & 0x0Fu]);
    }
    uint8_t key = 0xFE;
    for (uint8_t i = 0; i < 2u; i++) {
        const uint8_t low = (msg[i] - key) & 0x0Fu;
        const uint8_t high = (msg[i] & 0xF0u) - (key & 0xF0u);
        msg[i] = high | low;
        key -= 0x22u;
    }
    const uint8_t xor0 = msg[0];
    const uint8_t xor1 = msg[1];
    for (uint8_t i = 0; i < 8u; i += 2u) {
        msg[i] ^= xor0;
        msg[i + 1u] ^= xor1;
    }
    key = 0xBA;
    for (uint8_t i = 2; i < 8u; i++) {
        const uint8_t low = (msg[i] - key) & 0x0Fu;
        const uint8_t high = (msg[i] & 0xF0u) - (key & 0xF0u);
        msg[i] = high | low;
        key -= 0x22u;
    }
}

bool elero_decode_frame(const uint8_t *whitened, uint8_t byte_count,
                        EleroSignal *signal)
{
    uint8_t frame[ELERO_MAX_FRAME_BYTES];
    if (!whitened || !signal || byte_count < ELERO_MIN_BYTES ||
        byte_count > ELERO_MAX_FRAME_BYTES)
        return false;
    memcpy(frame, whitened, byte_count);
    elero_whiten(frame, byte_count);

    const uint8_t total = frame[0] + 3u;
    if (total < ELERO_MIN_BYTES || total > ELERO_MAX_FRAME_BYTES ||
        total > byte_count)
        return false;
    const uint16_t crc = ((uint16_t)frame[total - 2u] << 8) |
                         frame[total - 1u];
    if (subghz_protocol_blocks_crc16(frame, total - 2u, 0x8005u, 0xFFFFu) != crc)
        return false;

    const uint8_t destinations = frame[16];
    if ((uint16_t)ELERO_MIN_BYTES + destinations > total)
        return false;
    uint8_t command[8];
    memcpy(command, &frame[19u + destinations], sizeof(command));
    elero_decode_command(command);

    signal->data = 0;
    signal->extra = 0;
    for (uint8_t i = 0; i < 8u; i++) {
        signal->data = (signal->data << 8) | frame[i];
        signal->extra = (signal->extra << 8) | frame[total - 8u + i];
    }
    signal->serial = ((uint32_t)frame[7] << 16) |
                     ((uint32_t)frame[8] << 8) | frame[9];
    signal->counter = frame[1];
    signal->button = command[2];
    signal->bit_count = (uint16_t)total * 8u;
    return true;
}

bool elero_decode_pcm(const uint16_t *pulse_times, uint16_t pulse_count,
                      EleroSignal *signal)
{
    if (!pulse_times || !signal)
        return false;

    for (uint16_t bit_us = ELERO_BIT_US - 1u; bit_us <= ELERO_BIT_US + 1u; bit_us++) {
        for (uint8_t phase = 0; phase < 2u; phase++) {
            uint8_t frame[ELERO_MAX_FRAME_BYTES] = {0};
            uint64_t window = 0;
            uint16_t payload_bits = 0;
            bool active = false;
            for (uint16_t i = 0; i < pulse_count; i++) {
                const uint16_t duration = pulse_times[i];
                uint16_t units = (duration + bit_us / 2u) / bit_us;
                const uint32_t expected = (uint32_t)units * bit_us;
                if (duration >= ELERO_RESET_US || units == 0u ||
                    DURATION_DIFF((uint32_t)duration, expected) >=
                        (uint32_t)ELERO_DELTA_US * units) {
                    window = 0;
                    payload_bits = 0;
                    active = false;
                    continue;
                }
                const bool bit = ((i & 1u) == 0u) == (phase != 0u);
                while (units-- > 0u) {
                    if (!active) {
                        window = ((window << 1) | (bit ? 1u : 0u)) & ELERO_SYNC_MASK;
                        if ((uint32_t)window == ELERO_SYNC) {
                            active = true;
                            payload_bits = 0;
                            memset(frame, 0, sizeof(frame));
                        }
                        continue;
                    }
                    if (bit)
                        frame[payload_bits / 8u] |= 1u << (7u - payload_bits % 8u);
                    payload_bits++;
                    if ((payload_bits & 7u) == 0u &&
                        payload_bits >= ELERO_MIN_BYTES * 8u &&
                        elero_decode_frame(frame, payload_bits / 8u, signal))
                        return true;
                    if (payload_bits >= ELERO_MAX_FRAME_BYTES * 8u) {
                        window = 0;
                        payload_bits = 0;
                        active = false;
                    }
                }
            }
        }
    }
    return false;
}
