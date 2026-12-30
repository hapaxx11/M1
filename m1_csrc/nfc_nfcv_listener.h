/* See COPYING.txt for license details. */

#ifndef NFC_NFCV_LISTENER_H_
#define NFC_NFCV_LISTENER_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NFCV_LISTENER_UID_SIZE 8U
#define NFCV_LISTENER_REQ_INVENTORY 0x04U
#define NFCV_LISTENER_REQ_AFI 0x10U
#define NFCV_LISTENER_REQ_SELECTED 0x10U
#define NFCV_LISTENER_REQ_ADDRESSED 0x20U
#define NFCV_LISTENER_REQ_OPTION 0x40U

typedef struct {
    const uint8_t *uid;
    uint8_t *blocks;
    uint16_t block_count;
    uint8_t block_size;
    uint8_t *valid_bits;
    size_t valid_bits_bytes;
    uint8_t *security;
    uint16_t security_count;
    uint8_t system_flags;
    uint8_t dsfid;
    uint8_t afi;
    uint8_t ic_ref;
    bool selected;
    bool quiet;
    bool afi_locked;
    bool dsfid_locked;
    bool privacy;
    void *custom_context;
    uint8_t (*block_access)(void *context, uint8_t command,
                            uint16_t first, uint16_t count, const uint8_t *data);
    size_t (*custom_handler)(void *context, uint8_t command,
                             const uint8_t *data, size_t data_length,
                             uint8_t *response, size_t response_capacity);
} nfcv_listener_t;

size_t nfcv_listener_handle_request(nfcv_listener_t *session,
                                    const uint8_t *request, size_t request_length,
                                    uint8_t *response, size_t response_capacity,
                                    bool *wait_for_eof);

#endif /* NFC_NFCV_LISTENER_H_ */
