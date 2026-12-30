/* See COPYING.txt for license details. */

#ifndef NFC_ULC_AUTH_H_
#define NFC_ULC_AUTH_H_

#include <stdbool.h>
#include <stdint.h>

#define NFC_ULC_AUTH_KEY_SIZE_SINGLE  8U
#define NFC_ULC_AUTH_KEY_SIZE        16U
#define NFC_ULC_AUTH_KEY_SIZE_3KEY   24U
#define NFC_ULC_AUTH_BLOCK_SIZE      8U
#define NFC_ULC_AUTH_REQUEST_SIZE   16U

extern const uint8_t nfc_ulc_auth_sample_key[NFC_ULC_AUTH_KEY_SIZE];

typedef struct {
    uint8_t rnd_a[NFC_ULC_AUTH_BLOCK_SIZE];
    uint8_t response_iv[NFC_ULC_AUTH_BLOCK_SIZE];
} nfc_ulc_auth_session_t;

typedef struct {
    uint8_t rnd_b[NFC_ULC_AUTH_BLOCK_SIZE];
    uint8_t encrypted_rnd_b[NFC_ULC_AUTH_BLOCK_SIZE];
    bool awaiting_reader;
    bool authenticated;
} nfc_ulc_listener_auth_t;

void nfc_ulc_auth_rotate_left(const uint8_t input[NFC_ULC_AUTH_BLOCK_SIZE],
                              uint8_t output[NFC_ULC_AUTH_BLOCK_SIZE]);

void nfc_ulc_auth_session_init(nfc_ulc_auth_session_t *session,
                               const uint8_t rnd_a[NFC_ULC_AUTH_BLOCK_SIZE]);

bool nfc_ulc_auth_request(nfc_ulc_auth_session_t *session,
                          const uint8_t key[NFC_ULC_AUTH_KEY_SIZE],
                          const uint8_t encrypted_rnd_b[NFC_ULC_AUTH_BLOCK_SIZE],
                          uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE]);

bool nfc_ulc_auth_verify(const nfc_ulc_auth_session_t *session,
                         const uint8_t key[NFC_ULC_AUTH_KEY_SIZE],
                         const uint8_t encrypted_rnd_a[NFC_ULC_AUTH_BLOCK_SIZE]);
bool nfc_ulc_auth_request_ex(nfc_ulc_auth_session_t *session,
                             const uint8_t *key, uint8_t key_size,
                             const uint8_t encrypted_rnd_b[NFC_ULC_AUTH_BLOCK_SIZE],
                             uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE]);
bool nfc_ulc_auth_verify_ex(const nfc_ulc_auth_session_t *session,
                            const uint8_t *key, uint8_t key_size,
                            const uint8_t encrypted_rnd_a[NFC_ULC_AUTH_BLOCK_SIZE]);
bool nfc_ulc_parse_key_sized(const char *line, uint8_t *key, uint8_t capacity,
                             uint8_t *key_size);

void nfc_ulc_listener_auth_reset(nfc_ulc_listener_auth_t *listener);
bool nfc_ulc_listener_auth_start(nfc_ulc_listener_auth_t *listener,
                                 const uint8_t key[NFC_ULC_AUTH_KEY_SIZE],
                                 const uint8_t rnd_b[NFC_ULC_AUTH_BLOCK_SIZE],
                                 uint8_t response[NFC_ULC_AUTH_BLOCK_SIZE + 1U]);
bool nfc_ulc_listener_auth_finish(nfc_ulc_listener_auth_t *listener,
                                  const uint8_t key[NFC_ULC_AUTH_KEY_SIZE],
                                  const uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE],
                                  uint8_t response[NFC_ULC_AUTH_BLOCK_SIZE + 1U]);
bool nfc_ulc_listener_page_access(uint16_t page, bool write,
                                  uint8_t auth0, uint8_t auth1,
                                  bool authenticated);

bool nfc_ulc_parse_key_line(const char *line, uint8_t key[NFC_ULC_AUTH_KEY_SIZE]);
void nfc_ulc_format_key_line(const uint8_t key[NFC_ULC_AUTH_KEY_SIZE],
                             char text[NFC_ULC_AUTH_KEY_SIZE * 2U + 1U]);

static inline bool nfc_ulc_ndef_write_range_valid(uint16_t first_page,
                                                   uint16_t pages_needed)
{
    return first_page >= 4U && (uint32_t)first_page + pages_needed <= 40U;
}

#endif /* NFC_ULC_AUTH_H_ */
