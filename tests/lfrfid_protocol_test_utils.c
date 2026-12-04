/* See COPYING.txt for license details. */

#include "lfrfid_protocol_test_utils.h"

static bool frame_bit(const uint8_t *frame, size_t pos)
{
    return (frame[pos / 8] >> (7 - pos % 8)) & 1U;
}

size_t lfrfid_test_fsk_events(const uint8_t *frame, size_t bit_count,
                              lfrfid_evt_t *events, size_t capacity)
{
    size_t count = 0;
    for(size_t bit = 0; bit < bit_count; bit++) {
        bool value = frame_bit(frame, bit);
        size_t periods = value ? 5 : 6;
        uint16_t half = value ? 40 : 32;
        for(size_t period = 0; period < periods; period++) {
            for(size_t edge = 0; edge < 2; edge++) {
                if(count >= capacity) return count;
                events[count].t_us = half;
                events[count].edge = count & 1;
                count++;
            }
        }
    }
    return count;
}

size_t lfrfid_test_manch_events(const uint8_t *frame, size_t bit_count,
                                uint16_t half_us, lfrfid_evt_t *events, size_t capacity)
{
    size_t count = 0;
    for(size_t bit = 0; bit < bit_count; bit++) {
        bool value = frame_bit(frame, bit);
        if(count + 2 > capacity) return count;
        events[count].t_us = half_us;
        events[count++].edge = value ? 0 : 1;
        events[count].t_us = half_us;
        events[count++].edge = value ? 1 : 0;
    }
    return count;
}

bool lfrfid_test_execute_manch(const LFRFIDProtocolBase *protocol,
                               const uint8_t *frame, size_t bit_count,
                               uint16_t half_us, lfrfid_evt_t *events, size_t capacity)
{
    size_t count = lfrfid_test_manch_events(frame, bit_count, half_us, events, capacity);
    bool detected = false;
    for(size_t offset = 0; offset < count; offset += 30) {
        size_t chunk = count - offset < 30 ? count - offset : 30;
        detected |= protocol->decoder.execute(events + offset, chunk);
    }
    return detected;
}

size_t lfrfid_test_psk_events(const uint8_t *frame, size_t bit_count,
                              lfrfid_evt_t *events, size_t capacity)
{
    if(bit_count > capacity) bit_count = capacity;
    for(size_t bit = 0; bit < bit_count; bit++) {
        events[bit].t_us = 255;
        events[bit].edge = frame_bit(frame, bit);
    }
    return bit_count;
}

bool lfrfid_test_get_bit(const uint8_t *data, size_t pos)
{
    return frame_bit(data, pos);
}

void lfrfid_test_set_bit(uint8_t *data, size_t pos, bool value)
{
    if(value) data[pos / 8] |= 1U << (7 - pos % 8);
    else data[pos / 8] &= ~(1U << (7 - pos % 8));
}

void lfrfid_test_copy_bits(uint8_t *dst, size_t dst_pos,
                           const uint8_t *src, size_t src_pos, size_t len)
{
    for(size_t i = 0; i < len; i++)
        lfrfid_test_set_bit(dst, dst_pos + i, lfrfid_test_get_bit(src, src_pos + i));
}

uint8_t lfrfid_test_reverse8(uint8_t value)
{
    value = (value & 0xF0) >> 4 | (value & 0x0F) << 4;
    value = (value & 0xCC) >> 2 | (value & 0x33) << 2;
    value = (value & 0xAA) >> 1 | (value & 0x55) << 1;
    return value;
}

uint8_t lfrfid_test_parity(const uint8_t *data, size_t pos, size_t len)
{
    uint8_t parity = 0;
    for(size_t i = 0; i < len; i++) parity ^= lfrfid_test_get_bit(data, pos + i);
    return parity;
}

uint8_t lfrfid_test_crc8(const uint8_t *data, size_t len, uint8_t poly,
                         uint8_t init, bool ref_in, bool ref_out, uint8_t xor_out)
{
    uint8_t crc = init;
    for(size_t i = 0; i < len; i++) {
        uint8_t byte = ref_in ? lfrfid_test_reverse8(data[i]) : data[i];
        crc ^= byte;
        for(uint8_t bit = 0; bit < 8; bit++) {
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ poly) : (uint8_t)(crc << 1);
        }
    }
    if(ref_out) crc = lfrfid_test_reverse8(crc);
    return crc ^ xor_out;
}
