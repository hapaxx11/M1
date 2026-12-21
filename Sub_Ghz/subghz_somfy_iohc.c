/* See COPYING.txt for license details. */

/* Somfy io-homecontrol codec adapted from KAT's rtl_433 port
 * (KAT BSD-3-Clause; rtl_433 reference GPL-2.0). */

#include "subghz_somfy_iohc.h"
#include "subghz_blocks_math.h"
#include "subghz_pcm.h"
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
