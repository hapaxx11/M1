/* See COPYING.txt for license details. */

#ifndef LFRFID_ENCODING_H_
#define LFRFID_ENCODING_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "lfrfid.h"

bool lfrfid_manchester_wave(const uint8_t *frame, size_t bits, uint16_t half_us);
bool lfrfid_fsk_wave(const uint8_t *frame, size_t bits);
bool lfrfid_biphase_wave(const uint8_t *frame, size_t bits, bool ones_are_short);
bool lfrfid_direct_wave(const uint8_t *frame, size_t bits);
bool lfrfid_psk_wave(const uint8_t *frame, size_t bits, bool psk2);
void lfrfid_encoding_send(void *proto);
bool lfrfid_write_blocks(LFRFIDProgram *write, uint32_t config,
                         const uint8_t *frame, size_t frame_bytes);
void lfrfid_encoding_write_send(void *proto);

#endif /* LFRFID_ENCODING_H_ */
