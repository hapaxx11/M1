/* See COPYING.txt for license details. */

/* RojaFlex codec adapted from KAT's rtl_433 port
 * (KAT BSD-3-Clause; rtl_433 reference GPL-2.0). */

#include "subghz_rojaflex.h"
#include "subghz_blocks_math.h"
#include "subghz_pcm.h"
#include <string.h>

#define ROJAFLEX_SYNC      0xAAAAD391D391ULL
#define ROJAFLEX_RESET_US  4000u
#define ROJAFLEX_DELTA_US  25u

bool rojaflex_decode_frame(const uint8_t *message, uint16_t bit_count,
                           RojaFlexSignal *signal)
{
    if (!message || !signal || (bit_count != 72u && bit_count != 88u))
        return false;
    const bool has_crc = bit_count == 88u;
    if (has_crc) {
        const uint16_t received = ((uint16_t)message[9] << 8) | message[10];
        if (subghz_protocol_blocks_crc16(message, 9, 0x8005u, 0xFFFFu) != received)
            return false;
    } else {
        uint8_t sum = 0;
        for (uint8_t i = 1; i < 8u; i++)
            sum += message[i];
        if (message[8] != sum)
            return false;
    }

    signal->data = 0;
    signal->extra = 0;
    const uint8_t count = bit_count / 8u;
    for (uint8_t i = 0; i < count; i++) {
        if (i < 8u)
            signal->data = (signal->data << 8) | message[i];
        else
            signal->extra = (signal->extra << 8) | message[i];
    }
    signal->serial = ((uint32_t)message[1] << 20) |
                     ((uint32_t)message[2] << 12) |
                     ((uint32_t)message[3] << 4) | (message[4] >> 4);
    signal->button = message[5];
    signal->bit_count = bit_count;
    switch (message[5] & 0x0Fu) {
    case 0x5:
        signal->model = RojaFlexModelShutter;
        break;
    case 0xA:
        signal->model = has_crc ? RojaFlexModelRemote : RojaFlexModelBridge;
        break;
    default:
        signal->model = RojaFlexModelOther;
        break;
    }
    return true;
}

bool rojaflex_decode_pcm(const uint16_t *pulse_times, uint16_t pulse_count,
                         RojaFlexSignal *signal)
{
    if (!pulse_times || !signal)
        return false;
    static const uint16_t clocks[] = {96, 100, 104};
    for (uint8_t clock = 0; clock < 3u; clock++) {
        for (uint8_t phase = 0; phase < 2u; phase++) {
            uint8_t message[11];
            const uint16_t bits = subghz_pcm_extract(
                pulse_times, pulse_count, clocks[clock], ROJAFLEX_DELTA_US,
                ROJAFLEX_RESET_US, ROJAFLEX_SYNC, 48, phase != 0u,
                message, 88);
            if (rojaflex_decode_frame(message, bits, signal))
                return true;
            if (bits >= 40u && bits < 72u &&
                rojaflex_decode_frame(message, 72, signal))
                return true;
            if (bits >= 72u && bits < 88u &&
                rojaflex_decode_frame(message, 88, signal))
                return true;
        }
    }
    return false;
}
