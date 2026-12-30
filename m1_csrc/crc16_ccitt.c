/* See COPYING.txt for license details. */

#include "crc16_ccitt.h"

static const uint16_t crc16_table[16] = {
    0x0000, 0x1021, 0x2042, 0x3063, 0x4084, 0x50A5, 0x60C6, 0x70E7,
    0x8108, 0x9129, 0xA14A, 0xB16B, 0xC18C, 0xD1AD, 0xE1CE, 0xF1EF,
};

uint16_t crc16_ccitt_update(uint16_t crc, const uint8_t *data, uint16_t length)
{
    for (uint16_t i = 0U; i < length; i++) {
        crc ^= (uint16_t)data[i] << 8U;
        crc = (uint16_t)(crc << 4U) ^ crc16_table[(crc >> 12U) & 0x0FU];
        crc = (uint16_t)(crc << 4U) ^ crc16_table[(crc >> 12U) & 0x0FU];
    }
    return crc;
}
