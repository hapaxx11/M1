/* See COPYING.txt for license details. */

/* Elero FSK PCM codec adapted from KAT's rtl_433 port
 * (KAT BSD-3-Clause; rtl_433 reference GPL-2.0). */

#include "subghz_elero.h"
#include "subghz_blocks_math.h"
#include "subghz_pcm.h"
#include "subghz_manchester_row.h"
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
    memcpy(signal->raw, frame, total);
    return true;
}

bool elero_decode_pcm(const uint16_t *pulse_times, uint16_t pulse_count,
                      EleroSignal *signal)
{
    if (!pulse_times || !signal)
        return false;

    for (uint16_t bit_us = ELERO_BIT_US - 1u; bit_us <= ELERO_BIT_US + 1u; bit_us++) {
        for (uint8_t phase = 0; phase < 2u; phase++) {
            uint8_t frame[ELERO_MAX_FRAME_BYTES];
            const uint16_t bits = subghz_pcm_extract(
                pulse_times, pulse_count, bit_us, ELERO_DELTA_US,
                ELERO_RESET_US, ELERO_SYNC, ELERO_SYNC_BITS, phase != 0u,
                frame, ELERO_MAX_FRAME_BYTES * 8u);
            for (uint8_t count = ELERO_MIN_BYTES; count <= bits / 8u; count++) {
                if (elero_decode_frame(frame, count, signal))
                    return true;
            }
        }
    }
    return false;
}

static bool elero_raw(const SubGhzKeyParams *params, const uint8_t **raw,
                      uint8_t *count)
{
    if (!params || params->bit_count < ELERO_MIN_BYTES * 8u ||
        params->bit_count > ELERO_MAX_FRAME_BYTES * 8u ||
        (params->bit_count & 7u) != 0u || !params->extension ||
        !params->extension->raw)
        return false;
    *count = params->bit_count / 8u;
    if (params->extension->raw_len != *count)
        return false;
    uint8_t whitened[ELERO_MAX_FRAME_BYTES];
    memcpy(whitened, params->extension->raw, *count);
    elero_whiten(whitened, *count);
    EleroSignal signal;
    if (!elero_decode_frame(whitened, *count, &signal))
        return false;
    *raw = params->extension->raw;
    return true;
}

static uint32_t elero_write(const SubGhzKeyParams *params, SubGhzRawPair *out,
                            uint8_t repetitions)
{
    const uint8_t *raw;
    uint8_t count;
    if (!elero_raw(params, &raw, &count))
        return 0u;
    uint8_t frame[ELERO_MAX_FRAME_BYTES];
    memcpy(frame, raw, count);
    elero_whiten(frame, count);
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    subghz_manchester_row_add(out, &pos, &low, false, 20000u);
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 96u; i++)
            subghz_manchester_row_add(out, &pos, &low,
                                      ((0x55u >> (7u - i % 8u)) & 1u) != 0u, 13u);
        const uint32_t sync = 0xA723A723u;
        for (uint8_t i = 0; i < 31u; i++)
            subghz_manchester_row_add(out, &pos, &low,
                                      ((sync >> (31u - i)) & 1u) != 0u, 13u);
        for (uint16_t i = 0; i < (uint16_t)count * 8u; i++)
            subghz_manchester_row_add(out, &pos, &low,
                ((frame[i / 8u] >> (7u - i % 8u)) & 1u) != 0u, 13u);
        for (uint8_t i = 0; i < 16u; i++)
            subghz_manchester_row_add(out, &pos, &low,
                                      ((0x55u >> (7u - i % 8u)) & 1u) != 0u, 13u);
        subghz_manchester_row_add(out, &pos, &low, false, 80000u);
    }
    return pos + 1u;
}

uint32_t elero_required_pairs(const SubGhzKeyParams *params,
                              uint8_t repetitions)
{
    if (repetitions == 0u)
        return 0u;
    return elero_write(params, NULL, repetitions);
}

uint32_t elero_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                      uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = elero_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return elero_write(params, out, repetitions);
}
