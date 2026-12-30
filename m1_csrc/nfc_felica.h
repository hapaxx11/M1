/* See COPYING.txt for license details. */

#ifndef NFC_FELICA_H_
#define NFC_FELICA_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FELICA_IDM_SIZE 8U
#define FELICA_BLOCK_SIZE 16U
#define FELICA_ID_BLOCK_INDEX 0x82U
#define FELICA_READ_COMMAND_SIZE 15U
#define FELICA_READ_RESPONSE_SIZE 29U
#define FELICA_SYSTEM_REQUEST_SIZE 10U
#define FELICA_SYSTEM_RESPONSE_MIN_SIZE 12U
#define FELICA_MAX_SYSTEM_CODES 8U
#define FELICA_LIST_REQUEST_SIZE 12U
#define FELICA_LIST_SERVICE_RESPONSE_SIZE 12U
#define FELICA_LIST_AREA_RESPONSE_SIZE 14U
#define FELICA_MAX_SERVICES 16U
#define FELICA_MAX_AREAS 8U

typedef struct {
    uint16_t code;
    uint16_t end;
    bool is_area;
} felica_service_node_t;

size_t felica_build_read_without_encryption(uint8_t *out, size_t capacity,
                                            const uint8_t idm[FELICA_IDM_SIZE],
                                            uint16_t service_code, uint8_t block_number);
bool felica_parse_read_without_encryption(const uint8_t *response, size_t length,
                                          const uint8_t idm[FELICA_IDM_SIZE],
                                          uint8_t block[FELICA_BLOCK_SIZE]);
size_t felica_build_system_code_request(uint8_t *out, size_t capacity,
                                        const uint8_t idm[FELICA_IDM_SIZE]);
bool felica_parse_system_code_response(const uint8_t *response, size_t length,
                                       const uint8_t idm[FELICA_IDM_SIZE],
                                       uint16_t *codes, size_t code_capacity,
                                       size_t *code_count);
size_t felica_build_list_service_request(uint8_t *out, size_t capacity,
                                         const uint8_t idm[FELICA_IDM_SIZE],
                                         uint16_t cursor);
bool felica_parse_list_service_response(const uint8_t *response, size_t length,
                                        const uint8_t idm[FELICA_IDM_SIZE],
                                        felica_service_node_t *node);

typedef struct {
    uint8_t *blocks;
    uint16_t block_count;
    uint8_t *valid_bits;
    uint16_t valid_bits_bytes;
} felica_listener_memory_t;

size_t felica_listener_handle_request(const uint8_t *request, size_t length,
                                      const uint8_t idm[FELICA_IDM_SIZE],
                                      felica_listener_memory_t *memory,
                                      uint8_t *response, size_t response_capacity);

#endif /* NFC_FELICA_H_ */
