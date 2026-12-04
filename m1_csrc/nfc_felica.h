/* See COPYING.txt for license details. */

#ifndef NFC_FELICA_H_
#define NFC_FELICA_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FELICA_IDM_SIZE 8U
#define FELICA_BLOCK_SIZE 16U
#define FELICA_READ_COMMAND_SIZE 15U
#define FELICA_READ_RESPONSE_SIZE 29U

size_t felica_build_read_without_encryption(uint8_t *out, size_t capacity,
                                            const uint8_t idm[FELICA_IDM_SIZE],
                                            uint16_t service_code, uint8_t block_number);
bool felica_parse_read_without_encryption(const uint8_t *response, size_t length,
                                          const uint8_t idm[FELICA_IDM_SIZE],
                                          uint8_t block[FELICA_BLOCK_SIZE]);

#endif /* NFC_FELICA_H_ */
