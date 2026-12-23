/* See COPYING.txt for license details. */

/* Somfy io-homecontrol codec adapted from KAT's rtl_433 port
 * (KAT BSD-3-Clause; rtl_433 reference GPL-2.0). */

#include "subghz_somfy_iohc.h"
#include "subghz_blocks_math.h"
#include "subghz_pcm.h"
#include "subghz_manchester_row.h"
#include <string.h>

#define SOMFY_IOHC_SYNC       0x57FD99u
#define SOMFY_IOHC_RESET_US   300u
#define SOMFY_IOHC_DELTA_US   6u
#define SOMFY_IOHC_UART_BITS  10u

static bool pcm_bit(const uint8_t *data, uint16_t bit)
{
    return ((data[bit / 8u] >> (7u - bit % 8u)) & 1u) != 0u;
}

static uint8_t somfy_iohc_uart(const uint8_t *bits, uint16_t bit_count,
                               uint8_t *message)
{
    uint8_t count = 0;
    uint16_t offset = 0;
    while (offset + SOMFY_IOHC_UART_BITS <= bit_count &&
           count < SOMFY_IOHC_MAX_MESSAGE_BYTES) {
        if (pcm_bit(bits, offset))
            break;
        uint8_t value = 0;
        for (uint8_t i = 0; i < 8u; i++) {
            if (pcm_bit(bits, offset + 1u + i))
                value |= 1u << i;
        }
        if (!pcm_bit(bits, offset + 9u))
            break;
        message[count++] = value;
        offset += SOMFY_IOHC_UART_BITS;
    }
    return count;
}

bool somfy_iohc_decode_message(const uint8_t *message, uint8_t byte_count,
                               SomfyIohcSignal *signal)
{
    if (!message || !signal || byte_count < 11u)
        return false;
    const uint8_t msg_len = message[0] & 0x1Fu;
    const uint8_t total = msg_len + 3u;
    if (msg_len < 8u || total > byte_count ||
        total > SOMFY_IOHC_MAX_MESSAGE_BYTES)
        return false;
    if (subghz_protocol_blocks_crc16lsb(message, total, 0x8408u, 0) != 0)
        return false;

    signal->data = 0;
    signal->extra = 0;
    for (uint8_t i = 0; i < 8u; i++) {
        signal->data = (signal->data << 8) | message[i];
        signal->extra = (signal->extra << 8) | message[total - 8u + i];
    }
    signal->serial = ((uint32_t)message[5] << 16) |
                     ((uint32_t)message[6] << 8) | message[7];
    signal->button = message[8];
    signal->counter = 0;
    const uint8_t data_length = msg_len - 8u;
    if ((message[0] & 0x20u) != 0u && data_length >= 8u) {
        const uint8_t offset = 9u + data_length - 8u;
        signal->counter = ((uint16_t)message[offset] << 8) | message[offset + 1u];
    }
    signal->bit_count = (uint16_t)total * 8u;
    memcpy(signal->raw, message, total);
    return true;
}

bool somfy_iohc_decode_pcm(const uint16_t *pulse_times, uint16_t pulse_count,
                           SomfyIohcSignal *signal)
{
    if (!pulse_times || !signal)
        return false;
    for (uint16_t bit_us = 25u; bit_us <= 27u; bit_us++) {
        for (uint8_t phase = 0; phase < 2u; phase++) {
            uint8_t bits[(SOMFY_IOHC_MAX_MESSAGE_BYTES * SOMFY_IOHC_UART_BITS + 7u) / 8u];
            uint8_t message[SOMFY_IOHC_MAX_MESSAGE_BYTES];
            const uint16_t bit_count = subghz_pcm_extract(
                pulse_times, pulse_count, bit_us, SOMFY_IOHC_DELTA_US,
                SOMFY_IOHC_RESET_US, SOMFY_IOHC_SYNC, 24, phase != 0u,
                bits, SOMFY_IOHC_MAX_MESSAGE_BYTES * SOMFY_IOHC_UART_BITS);
            const uint8_t byte_count = somfy_iohc_uart(bits, bit_count, message);
            if (somfy_iohc_decode_message(message, byte_count, signal))
                return true;
        }
    }
    return false;
}

static bool somfy_iohc_raw(const SubGhzKeyParams *params, const uint8_t **raw,
                           uint8_t *count)
{
    if (!params || params->bit_count < 88u ||
        params->bit_count > SOMFY_IOHC_MAX_MESSAGE_BYTES * 8u ||
        (params->bit_count & 7u) != 0u || !params->extension ||
        !params->extension->raw)
        return false;
    *count = params->bit_count / 8u;
    if (params->extension->raw_len != *count)
        return false;
    SomfyIohcSignal signal;
    if (!somfy_iohc_decode_message(params->extension->raw, *count, &signal))
        return false;
    *raw = params->extension->raw;
    return true;
}

static void somfy_iohc_uart_write(SubGhzRawPair *out, uint32_t *pos, bool *low,
                            uint8_t value)
{
    subghz_manchester_row_add(out, pos, low, false, 26u);
    for (uint8_t i = 0; i < 8u; i++)
        subghz_manchester_row_add(out, pos, low, ((value >> i) & 1u) != 0u, 26u);
    subghz_manchester_row_add(out, pos, low, true, 26u);
}

static uint32_t somfy_iohc_write(const SubGhzKeyParams *params, SubGhzRawPair *out,
                                 uint8_t repetitions)
{
    const uint8_t *raw;
    uint8_t count;
    if (!somfy_iohc_raw(params, &raw, &count))
        return 0u;
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    subghz_manchester_row_add(out, &pos, &low, false, 20000u);
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        for (uint8_t i = 0; i < 64u; i++)
            subghz_manchester_row_add(out, &pos, &low,
                                      ((0x55u >> (7u - i % 8u)) & 1u) != 0u, 26u);
        somfy_iohc_uart_write(out, &pos, &low, 0xFFu);
        somfy_iohc_uart_write(out, &pos, &low, 0x33u);
        for (uint8_t i = 0; i < count; i++)
            somfy_iohc_uart_write(out, &pos, &low, raw[i]);
        subghz_manchester_row_add(out, &pos, &low, false, 80000u);
    }
    return pos + 1u;
}

uint32_t somfy_iohc_required_pairs(const SubGhzKeyParams *params,
                                   uint8_t repetitions)
{
    if (repetitions == 0u)
        return 0u;
    return somfy_iohc_write(params, NULL, repetitions);
}

uint32_t somfy_iohc_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                           uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = somfy_iohc_required_pairs(params, repetitions);
    if (!out || required == 0u || required > max_pairs)
        return 0u;
    return somfy_iohc_write(params, out, repetitions);
}
