/* See COPYING.txt for license details. */

#include "rpc_crc16_impl.h"
#include "crc16_ccitt.h"

uint16_t rpc_crc16(const uint8_t *data, uint16_t len)
{
    return crc16_ccitt_update(0xFFFFU, data, len);
}

uint16_t rpc_crc16_continue(uint16_t crc, const uint8_t *data, uint16_t len)
{
    return crc16_ccitt_update(crc, data, len);
}
