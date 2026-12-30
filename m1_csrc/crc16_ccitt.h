/* See COPYING.txt for license details. */

#ifndef CRC16_CCITT_H_
#define CRC16_CCITT_H_

#include <stdint.h>

uint16_t crc16_ccitt_update(uint16_t crc, const uint8_t *data, uint16_t length);

#endif
