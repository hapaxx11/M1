/* See COPYING.txt for license details. */

#include "nfc_nfcv_listener.h"

#include <string.h>

#define NFCV_CMD_INVENTORY 0x01U
#define NFCV_CMD_STAY_QUIET 0x02U
#define NFCV_CMD_READ_BLOCK 0x20U
#define NFCV_CMD_WRITE_BLOCK 0x21U
#define NFCV_CMD_LOCK_BLOCK 0x22U
#define NFCV_CMD_READ_MULTI_BLOCKS 0x23U
#define NFCV_CMD_WRITE_MULTI_BLOCKS 0x24U
#define NFCV_CMD_SELECT 0x25U
#define NFCV_CMD_RESET_TO_READY 0x26U
#define NFCV_CMD_WRITE_AFI 0x27U
#define NFCV_CMD_LOCK_AFI 0x28U
#define NFCV_CMD_WRITE_DSFID 0x29U
#define NFCV_CMD_LOCK_DSFID 0x2AU
#define NFCV_CMD_GET_SYSTEM_INFO 0x2BU
#define NFCV_CMD_GET_BLOCKS_SECURITY 0x2CU

#define NFCV_SYSINFO_DSFID 0x01U
#define NFCV_SYSINFO_AFI 0x02U
#define NFCV_SYSINFO_MEMORY 0x04U
#define NFCV_SYSINFO_IC_REF 0x08U

static size_t nfcv_listener_error(uint8_t *response, size_t capacity)
{
    if (capacity < 2U) return 0U;
    response[0] = 0x01U;
    response[1] = 0x0FU;
    return 2U;
}

static bool nfcv_listener_block_valid(const nfcv_listener_t *session, uint16_t block)
{
    return block < session->block_count &&
           (!session->valid_bits ||
            ((block >> 3U) < session->valid_bits_bytes &&
             (session->valid_bits[block >> 3U] & (1U << (block & 7U))) != 0U));
}

static uint8_t nfcv_listener_security(const nfcv_listener_t *session, uint16_t block)
{
    return session->security && block < session->security_count ? session->security[block] : 0U;
}

static bool nfcv_listener_range_valid(const nfcv_listener_t *session,
                                      uint16_t first, uint16_t count)
{
    return count > 0U && first < session->block_count &&
           count <= session->block_count - first;
}

static void nfcv_listener_write_block(nfcv_listener_t *session,
                                      uint16_t block, const uint8_t *data)
{
    memcpy(&session->blocks[block * session->block_size], data, session->block_size);
    if (session->valid_bits && (block >> 3U) < session->valid_bits_bytes)
        session->valid_bits[block >> 3U] |= (uint8_t)(1U << (block & 7U));
}

static size_t nfcv_listener_read_blocks(const nfcv_listener_t *session,
                                        uint16_t first, uint16_t count, uint8_t command,
                                        bool security, uint8_t *response, size_t capacity)
{
    if (!nfcv_listener_range_valid(session, first, count) ||
        (session->block_access && !session->block_access(session->custom_context,
                                                         command, first, count, NULL)))
        return nfcv_listener_error(response, capacity);
    for (uint16_t block = first; block < first + count; block++) {
        if (!nfcv_listener_block_valid(session, block))
            return nfcv_listener_error(response, capacity);
    }
    size_t stride = (size_t)session->block_size + (security ? 1U : 0U);
    size_t length = 1U + count * stride;
    if (capacity < length) return 0U;
    response[0] = 0U;
    size_t offset = 1U;
    for (uint16_t block = first; block < first + count; block++) {
        if (security) response[offset++] = nfcv_listener_security(session, block);
        memcpy(&response[offset], &session->blocks[block * session->block_size],
               session->block_size);
        offset += session->block_size;
    }
    return length;
}

static bool nfcv_listener_write_blocks(nfcv_listener_t *session,
                                       uint16_t first, uint16_t count, uint8_t command,
                                       const uint8_t *data)
{
    if (!nfcv_listener_range_valid(session, first, count)) return false;
    uint8_t access = session->block_access ?
                     session->block_access(session->custom_context, command, first, count, data) : 1U;
    if (access == 0U) return false;
    if (access == 2U) return true;
    for (uint16_t block = first; block < first + count; block++) {
        if ((nfcv_listener_security(session, block) & 0x01U) != 0U) return false;
    }
    for (uint16_t i = 0U; i < count; i++)
        nfcv_listener_write_block(session, first + i, &data[i * session->block_size]);
    return true;
}

static size_t nfcv_listener_inventory(nfcv_listener_t *session,
                                      const uint8_t *data, size_t length, uint8_t flags,
                                      uint8_t *response, size_t capacity)
{
    if (session->quiet || session->privacy) return 0U;
    if ((flags & NFCV_LISTENER_REQ_AFI) != 0U) {
        if (length < 2U || (*data != 0U && *data != session->afi)) return 0U;
        data++;
        length--;
    }
    if (length < 1U) return 0U;
    uint8_t mask_bits = *data++;
    length--;
    if (mask_bits > 64U || length != (size_t)(mask_bits + 7U) / 8U) return 0U;
    for (uint8_t bit = 0U; bit < mask_bits; bit++) {
        if (((data[bit >> 3U] ^ session->uid[bit >> 3U]) & (1U << (bit & 7U))) != 0U)
            return 0U;
    }
    if (capacity < 10U) return 0U;
    response[0] = 0U;
    response[1] = session->dsfid;
    memcpy(&response[2], session->uid, NFCV_LISTENER_UID_SIZE);
    return 10U;
}

static size_t nfcv_listener_system_info(const nfcv_listener_t *session,
                                        uint8_t *response, size_t capacity)
{
    size_t length = 10U;
    uint8_t flags = session->system_flags;
    if ((flags & NFCV_SYSINFO_DSFID) != 0U) length++;
    if ((flags & NFCV_SYSINFO_AFI) != 0U) length++;
    if ((flags & NFCV_SYSINFO_MEMORY) != 0U) length += 2U;
    if ((flags & NFCV_SYSINFO_IC_REF) != 0U) length++;
    if (capacity < length) return 0U;

    response[0] = 0U;
    response[1] = flags;
    memcpy(&response[2], session->uid, NFCV_LISTENER_UID_SIZE);
    size_t offset = 10U;
    if ((flags & NFCV_SYSINFO_DSFID) != 0U) response[offset++] = session->dsfid;
    if ((flags & NFCV_SYSINFO_AFI) != 0U) response[offset++] = session->afi;
    if ((flags & NFCV_SYSINFO_MEMORY) != 0U) {
        response[offset++] = (uint8_t)(session->block_count - 1U);
        response[offset++] = session->block_size - 1U;
    }
    if ((flags & NFCV_SYSINFO_IC_REF) != 0U) response[offset++] = session->ic_ref;
    return length;
}

size_t nfcv_listener_handle_request(nfcv_listener_t *session,
                                    const uint8_t *request, size_t request_length,
                                    uint8_t *response, size_t response_capacity,
                                    bool *wait_for_eof)
{
    if (wait_for_eof) *wait_for_eof = false;
    if (!session || !session->uid || !session->blocks || session->block_count == 0U ||
        session->block_size == 0U || !request || !response || request_length < 2U)
        return 0U;

    uint8_t flags = request[0];
    uint8_t command = request[1];
    const uint8_t *data = &request[2];
    size_t data_length = request_length - 2U;
    if ((flags & NFCV_LISTENER_REQ_INVENTORY) != 0U)
        return command == NFCV_CMD_INVENTORY ?
               nfcv_listener_inventory(session, data, data_length, flags,
                                       response, response_capacity) : 0U;

    bool addressed = (flags & NFCV_LISTENER_REQ_ADDRESSED) != 0U;
    bool selected = (flags & NFCV_LISTENER_REQ_SELECTED) != 0U;
    if ((addressed && selected) || (session->quiet && addressed) ||
        (selected && !session->selected))
        return 0U;
    if (addressed) {
        if (data_length < NFCV_LISTENER_UID_SIZE ||
            memcmp(data, session->uid, NFCV_LISTENER_UID_SIZE) != 0)
            return 0U;
        data += NFCV_LISTENER_UID_SIZE;
        data_length -= NFCV_LISTENER_UID_SIZE;
    }

    if (wait_for_eof && (flags & NFCV_LISTENER_REQ_OPTION) != 0U &&
        (command == NFCV_CMD_WRITE_BLOCK || command == NFCV_CMD_LOCK_BLOCK ||
         command == NFCV_CMD_WRITE_MULTI_BLOCKS ||
         (command >= NFCV_CMD_WRITE_AFI && command <= NFCV_CMD_LOCK_DSFID)))
        *wait_for_eof = true;

    switch (command) {
    case NFCV_CMD_STAY_QUIET:
        session->quiet = true;
        return 0U;
    case NFCV_CMD_SELECT:
        if (!addressed || data_length != 0U) return 0U;
        session->selected = true;
        break;
    case NFCV_CMD_RESET_TO_READY:
        if (data_length != 0U) return 0U;
        session->selected = false;
        session->quiet = false;
        break;
    case NFCV_CMD_READ_BLOCK:
        if (data_length != 1U) return 0U;
        return nfcv_listener_read_blocks(session, data[0], 1U, command,
                                         (flags & NFCV_LISTENER_REQ_OPTION) != 0U,
                                         response, response_capacity);
    case NFCV_CMD_WRITE_BLOCK:
        if (data_length != (size_t)session->block_size + 1U) return 0U;
        if (!nfcv_listener_write_blocks(session, data[0], 1U, command, &data[1]))
            return nfcv_listener_error(response, response_capacity);
        break;
    case NFCV_CMD_LOCK_BLOCK: {
        if (data_length != 1U) return 0U;
        uint16_t block = data[0];
        if (block >= session->block_count || !session->security ||
            block >= session->security_count ||
            (nfcv_listener_security(session, block) & 0x01U) != 0U)
            return nfcv_listener_error(response, response_capacity);
        if (session->block_access && !session->block_access(session->custom_context,
                                                            command, block, 1U, NULL))
            return nfcv_listener_error(response, response_capacity);
        session->security[block] |= 0x01U;
        break;
    }
    case NFCV_CMD_READ_MULTI_BLOCKS:
        if (data_length != 2U) return 0U;
        return nfcv_listener_read_blocks(session, data[0], (uint16_t)data[1] + 1U, command,
                                         (flags & NFCV_LISTENER_REQ_OPTION) != 0U,
                                         response, response_capacity);
    case NFCV_CMD_WRITE_MULTI_BLOCKS:
        if (data_length < 3U) return 0U;
        if (data_length != 2U + ((uint16_t)data[1] + 1U) * session->block_size ||
            !nfcv_listener_write_blocks(session, data[0], (uint16_t)data[1] + 1U, command, &data[2]))
            return nfcv_listener_error(response, response_capacity);
        break;
    case NFCV_CMD_WRITE_AFI:
    case NFCV_CMD_WRITE_DSFID: {
        if (data_length != 1U) return 0U;
        bool afi = command == NFCV_CMD_WRITE_AFI;
        bool *locked = afi ? &session->afi_locked : &session->dsfid_locked;
        if (*locked) return nfcv_listener_error(response, response_capacity);
        *(afi ? &session->afi : &session->dsfid) = data[0];
        break;
    }
    case NFCV_CMD_LOCK_AFI:
    case NFCV_CMD_LOCK_DSFID: {
        if (data_length != 0U) return 0U;
        bool *locked = command == NFCV_CMD_LOCK_AFI ?
                       &session->afi_locked : &session->dsfid_locked;
        if (*locked) return nfcv_listener_error(response, response_capacity);
        *locked = true;
        break;
    }
    case NFCV_CMD_GET_BLOCKS_SECURITY: {
        if (data_length != 2U) return 0U;
        uint16_t first = data[0];
        uint16_t count = (uint16_t)data[1] + 1U;
        if (!nfcv_listener_range_valid(session, first, count))
            return nfcv_listener_error(response, response_capacity);
        if (response_capacity < (size_t)count + 1U) return 0U;
        response[0] = 0U;
        for (uint16_t i = 0U; i < count; i++)
            response[i + 1U] = nfcv_listener_security(session, first + i);
        return (size_t)count + 1U;
    }
    case NFCV_CMD_GET_SYSTEM_INFO:
        if (data_length != 0U) return 0U;
        return nfcv_listener_system_info(session, response, response_capacity);
    default:
        if (command >= 0xA0U && session->custom_handler)
            return session->custom_handler(session->custom_context, command,
                                           data, data_length, response, response_capacity);
        return nfcv_listener_error(response, response_capacity);
    }

    if (response_capacity < 1U) return 0U;
    response[0] = 0U;
    return 1U;
}
