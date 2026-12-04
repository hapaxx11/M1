/* See COPYING.txt for license details. */

#include "nfc_felica.h"
#include <string.h>

size_t felica_build_read_without_encryption(uint8_t *out, size_t capacity,
                                            const uint8_t idm[FELICA_IDM_SIZE],
                                            uint16_t service_code, uint8_t block_number)
{
    if (!out || !idm || capacity < FELICA_READ_COMMAND_SIZE)
        return 0;

    out[0] = 0x06;
    memcpy(&out[1], idm, FELICA_IDM_SIZE);
    out[9] = 1;
    out[10] = (uint8_t)service_code;
    out[11] = (uint8_t)(service_code >> 8);
    out[12] = 1;
    out[13] = 0x80;
    out[14] = block_number;
    return FELICA_READ_COMMAND_SIZE;
}

bool felica_parse_read_without_encryption(const uint8_t *response, size_t length,
                                          const uint8_t idm[FELICA_IDM_SIZE],
                                          uint8_t block[FELICA_BLOCK_SIZE])
{
    if (!response || !idm || !block || length < FELICA_READ_RESPONSE_SIZE)
        return false;
    if (response[0] != FELICA_READ_RESPONSE_SIZE || response[1] != 0x07)
        return false;
    if (memcmp(&response[2], idm, FELICA_IDM_SIZE) != 0)
        return false;
    if (response[10] != 0 || response[11] != 0 || response[12] != 1)
        return false;

    memcpy(block, &response[13], FELICA_BLOCK_SIZE);
    return true;
}
