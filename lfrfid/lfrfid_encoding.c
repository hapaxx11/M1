/* See COPYING.txt for license details. */

#include "app_freertos.h"
#include "cmsis_os.h"
#include "main.h"
#include "lfrfid_encoding.h"
#include "lfrfid_bit_lib.h"
#include <string.h>

static bool wave_append(size_t *index, uint32_t bsrr, uint16_t duration)
{
    if (*index >= ENCODED_DATA_MAX) return false;
    lfrfid_encoded_data.data[*index].bsrr = bsrr;
    lfrfid_encoded_data.data[*index].time_us = duration;
    (*index)++;
    return true;
}

bool lfrfid_manchester_wave(const uint8_t *frame, size_t bits, uint16_t half_us)
{
    size_t index = 0;
    for (size_t bit = 0; bit < bits; bit++) {
        bool value = bl_get_bit(frame, bit);
        if (!wave_append(&index, value ? 0x00040000 : 0x00000004, half_us) ||
            !wave_append(&index, value ? 0x00000004 : 0x00040000, half_us)) {
            lfrfid_encoded_data.length = 0;
            return false;
        }
    }
    lfrfid_encoded_data.length = index;
    return true;
}

bool lfrfid_fsk_wave(const uint8_t *frame, size_t bits)
{
    size_t index = 0;
    for (size_t bit = 0; bit < bits; bit++) {
        bool value = bl_get_bit(frame, bit);
        size_t periods = value ? 5 : 6;
        uint16_t half = value ? 40 : 32;
        for (size_t period = 0; period < periods; period++) {
            if (!wave_append(&index, 0x00000004, half) ||
                !wave_append(&index, 0x00040000, half)) {
                lfrfid_encoded_data.length = 0;
                return false;
            }
        }
    }
    lfrfid_encoded_data.length = index;
    return true;
}

bool lfrfid_biphase_wave(const uint8_t *frame, size_t bits, bool ones_are_short)
{
    size_t index = 0;
    bool level = false;
    for (size_t bit = 0; bit < bits; bit++) {
        bool is_short = bl_get_bit(frame, bit) == ones_are_short;
        size_t pulses = is_short ? 2 : 1;
        for (size_t pulse = 0; pulse < pulses; pulse++) {
            level = !level;
            if (!wave_append(&index, level ? 0x00000004 : 0x00040000,
                             is_short ? 256 : 512)) {
                lfrfid_encoded_data.length = 0;
                return false;
            }
        }
    }
    lfrfid_encoded_data.length = index;
    return true;
}

bool lfrfid_direct_wave(const uint8_t *frame, size_t bits)
{
    size_t index = 0;
    size_t total = bits + 10;
    bool previous = true;
    uint16_t duration = 0;
    for (size_t pos = 0; pos < total; pos++) {
        bool level = pos < 9 || pos >= bits + 1 || bl_get_bit(frame, pos - 1);
        if (pos == 0) previous = level;
        if (level != previous) {
            if (!wave_append(&index, previous ? 0x00000004 : 0x00040000, duration)) {
                lfrfid_encoded_data.length = 0;
                return false;
            }
            duration = 0;
            previous = level;
        }
        duration += 256;
    }
    if (!wave_append(&index, previous ? 0x00000004 : 0x00040000, duration)) {
        lfrfid_encoded_data.length = 0;
        return false;
    }
    lfrfid_encoded_data.length = index;
    return true;
}

bool lfrfid_psk_wave(const uint8_t *frame, size_t bits, bool psk2)
{
    size_t index = 0;
    bool level = true;
    bool last = bl_get_bit(frame, bits - 1);
    for (size_t bit = 0; bit < bits; bit++) {
        bool current = bl_get_bit(frame, bit);
        if ((psk2 && current) || (!psk2 && current != last)) level = !level;
        last = current;
        for (uint8_t cycle = 0; cycle < 16; cycle++) {
            if (!wave_append(&index, level ? 0x00000004 : 0x00040000, 8) ||
                !wave_append(&index, level ? 0x00040000 : 0x00000004, 8)) {
                lfrfid_encoded_data.length = 0;
                return false;
            }
        }
    }
    lfrfid_encoded_data.length = index;
    return true;
}

void lfrfid_encoding_send(void *proto)
{
    (void)proto;
    lfrfid_encoded_data.index = 0;
    lfrfid_emul_hw_init();
}

bool lfrfid_write_blocks(LFRFIDProgram *write, uint32_t config,
                         const uint8_t *frame, size_t frame_bytes)
{
    if (!write || write->type != LFRFIDProgramTypeT5577 || !frame) return false;
    size_t blocks = (frame_bytes + 3) / 4;
    if (blocks > T5577_BLOCK_COUNT - 1) blocks = T5577_BLOCK_COUNT - 1;
    uint8_t padded[(T5577_BLOCK_COUNT - 1) * 4] = {0};
    size_t copy = frame_bytes < sizeof(padded) ? frame_bytes : sizeof(padded);
    memcpy(padded, frame, copy);
    memset(write->t5577.block_data, 0, sizeof(write->t5577.block_data));
    write->t5577.block_data[0] = config;
    bytes_to_u32_array(BIT_ORDER_MSB_FIRST, padded, &write->t5577.block_data[1], blocks);
    write->t5577.max_blocks = blocks + 1;
    return true;
}

void lfrfid_encoding_write_send(void *proto)
{
    (void)proto;
    t5577_execute_write(lfrfid_program, 0);
}
