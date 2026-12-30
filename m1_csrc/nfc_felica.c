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

size_t felica_build_system_code_request(uint8_t *out, size_t capacity,
                                        const uint8_t idm[FELICA_IDM_SIZE])
{
    if (!out || !idm || capacity < FELICA_SYSTEM_REQUEST_SIZE) return 0;
    out[0] = FELICA_SYSTEM_REQUEST_SIZE;
    out[1] = 0x0C;
    memcpy(&out[2], idm, FELICA_IDM_SIZE);
    return FELICA_SYSTEM_REQUEST_SIZE;
}

bool felica_parse_system_code_response(const uint8_t *response, size_t length,
                                       const uint8_t idm[FELICA_IDM_SIZE],
                                       uint16_t *codes, size_t code_capacity,
                                       size_t *code_count)
{
    if (!response || !idm || !code_count ||
        length < FELICA_SYSTEM_RESPONSE_MIN_SIZE ||
        response[0] != length || response[1] != 0x0D ||
        memcmp(&response[2], idm, FELICA_IDM_SIZE) != 0)
        return false;
    size_t count = response[10];
    if (count == 0 || count > code_capacity ||
        length < FELICA_SYSTEM_RESPONSE_MIN_SIZE + count * 2U)
        return false;
    if (count > 0 && !codes) return false;
    for (size_t i = 0; i < count; i++)
        codes[i] = ((uint16_t)response[11 + i * 2U] << 8) |
                   response[12 + i * 2U];
    *code_count = count;
    return true;
}

size_t felica_build_list_service_request(uint8_t *out, size_t capacity,
                                         const uint8_t idm[FELICA_IDM_SIZE],
                                         uint16_t cursor)
{
    if (!out || !idm || capacity < FELICA_LIST_REQUEST_SIZE) return 0;
    out[0] = FELICA_LIST_REQUEST_SIZE;
    out[1] = 0x0A;
    memcpy(&out[2], idm, FELICA_IDM_SIZE);
    out[10] = (uint8_t)cursor;
    out[11] = (uint8_t)(cursor >> 8);
    return FELICA_LIST_REQUEST_SIZE;
}

bool felica_parse_list_service_response(const uint8_t *response, size_t length,
                                        const uint8_t idm[FELICA_IDM_SIZE],
                                        felica_service_node_t *node)
{
    if (!response || !idm || !node ||
        (length != FELICA_LIST_SERVICE_RESPONSE_SIZE &&
         length != FELICA_LIST_AREA_RESPONSE_SIZE) ||
        response[0] != length || response[1] != 0x0B ||
        memcmp(&response[2], idm, FELICA_IDM_SIZE) != 0)
        return false;
    node->code = (uint16_t)response[10] | ((uint16_t)response[11] << 8);
    node->is_area = length == FELICA_LIST_AREA_RESPONSE_SIZE;
    node->end = node->is_area ?
        (uint16_t)response[12] | ((uint16_t)response[13] << 8) : node->code;
    return true;
}

static bool felica_listener_next_block(const uint8_t *request, size_t length,
                                       size_t *offset, uint16_t *block)
{
    if (*offset >= length) return false;
    uint8_t config = request[(*offset)++];
    if (config & 0x80U) {
        if (*offset >= length) return false;
        *block = request[(*offset)++];
    } else {
        if (length - *offset < 2U) return false;
        *block = (uint16_t)request[*offset] | ((uint16_t)request[*offset + 1U] << 8);
        *offset += 2U;
    }
    return true;
}

static bool felica_listener_block_valid(const felica_listener_memory_t *memory, uint16_t block)
{
    if (block >= memory->block_count) return false;
    return !memory->valid_bits ||
           ((block >> 3) < memory->valid_bits_bytes &&
            (memory->valid_bits[block >> 3] & (1U << (block & 7U))) != 0);
}

static size_t felica_listener_error(uint8_t *response, size_t capacity,
                                    const uint8_t *idm, uint8_t command)
{
    bool read = command == 0x06U;
    size_t length = read ? 12U : 11U;
    if (capacity < length) return 0;
    response[0] = read ? 0x07U : 0x09U;
    memcpy(&response[1], idm, FELICA_IDM_SIZE);
    response[9] = 0xFFU;
    response[10] = 0;
    if (read) response[11] = 0;
    return length;
}

size_t felica_listener_handle_request(const uint8_t *request, size_t length,
                                      const uint8_t idm[FELICA_IDM_SIZE],
                                      felica_listener_memory_t *memory,
                                      uint8_t *response, size_t response_capacity)
{
    if (!request || !idm || !memory || !memory->blocks || !response || length < 9U ||
        memcmp(&request[1], idm, FELICA_IDM_SIZE) != 0)
        return 0;
    uint8_t command = request[0];
    if (length < 15U)
        return felica_listener_error(response, response_capacity, idm, command);
    if (command != 0x06U && command != 0x08U) return 0;

    uint8_t service_count = request[9];
    if (service_count == 0 || length < 10U + (size_t)service_count * 2U + 1U)
        return felica_listener_error(response, response_capacity, idm, command);
    size_t offset = 10U + (size_t)service_count * 2U;
    uint8_t block_count = request[offset++];
    if (block_count == 0 || block_count > 15U)
        return felica_listener_error(response, response_capacity, idm, command);

    size_t response_length = command == 0x06U ? 12U + (size_t)block_count * 16U : 11U;
    if (response_capacity < response_length)
        return felica_listener_error(response, response_capacity, idm, command);
    response[0] = command == 0x06U ? 0x07U : 0x09U;
    memcpy(&response[1], idm, FELICA_IDM_SIZE);
    response[9] = 0;
    response[10] = 0;

    for (uint8_t i = 0; i < block_count; i++) {
        uint16_t block;
        if (!felica_listener_next_block(request, length, &offset, &block) ||
            block >= memory->block_count ||
            (command == 0x06U && !felica_listener_block_valid(memory, block)))
            return felica_listener_error(response, response_capacity, idm, command);
        if (command == 0x06U)
            memcpy(&response[12U + (size_t)i * 16U],
                   &memory->blocks[(size_t)block * 16U], 16U);
    }

    if (command == 0x06U) {
        response[11] = block_count;
        return response_length;
    }
    size_t data_offset = offset;
    if (length - data_offset < (size_t)block_count * 16U)
        return felica_listener_error(response, response_capacity, idm, command);

    offset = 10U + (size_t)service_count * 2U + 1U;
    for (uint8_t i = 0; i < block_count; i++) {
        uint16_t block;
        if (!felica_listener_next_block(request, data_offset, &offset, &block)) return 0;
        memcpy(&memory->blocks[(size_t)block * 16U],
               &request[data_offset + (size_t)i * 16U], 16U);
        if (memory->valid_bits && (block >> 3) < memory->valid_bits_bytes)
            memory->valid_bits[block >> 3] |= (uint8_t)(1U << (block & 7U));
    }
    return response_length;
}
