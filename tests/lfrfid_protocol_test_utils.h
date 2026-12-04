/* See COPYING.txt for license details. */
#ifndef LFRFID_PROTOCOL_TEST_UTILS_H
#define LFRFID_PROTOCOL_TEST_UTILS_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "lfrfid.h"

size_t lfrfid_test_fsk_events(const uint8_t *frame, size_t bit_count,
                              lfrfid_evt_t *events, size_t capacity);
size_t lfrfid_test_manch_events(const uint8_t *frame, size_t bit_count,
                                uint16_t half_us, lfrfid_evt_t *events, size_t capacity);
size_t lfrfid_test_psk_events(const uint8_t *frame, size_t bit_count,
                              lfrfid_evt_t *events, size_t capacity);
bool lfrfid_test_execute_manch(const LFRFIDProtocolBase *protocol,
                               const uint8_t *frame, size_t bit_count,
                               uint16_t half_us, lfrfid_evt_t *events, size_t capacity);

bool lfrfid_test_get_bit(const uint8_t *data, size_t pos);
void lfrfid_test_set_bit(uint8_t *data, size_t pos, bool value);
void lfrfid_test_copy_bits(uint8_t *dst, size_t dst_pos,
                           const uint8_t *src, size_t src_pos, size_t len);
uint8_t lfrfid_test_reverse8(uint8_t value);
uint8_t lfrfid_test_parity(const uint8_t *data, size_t pos, size_t len);
uint8_t lfrfid_test_crc8(const uint8_t *data, size_t len, uint8_t poly,
                         uint8_t init, bool ref_in, bool ref_out, uint8_t xor_out);

#endif
