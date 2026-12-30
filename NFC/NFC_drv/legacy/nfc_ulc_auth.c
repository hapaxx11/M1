/* See COPYING.txt for license details. */

#include "nfc_ulc_auth.h"

#include <string.h>
#include "picopass/picopass_des.h"

const uint8_t nfc_ulc_auth_sample_key[NFC_ULC_AUTH_KEY_SIZE] = {
    0x42, 0x52, 0x45, 0x41, 0x4B, 0x4D, 0x45, 0x49,
    0x46, 0x59, 0x4F, 0x55, 0x43, 0x41, 0x4E, 0x21,
};

static void nfc_ulc_cbc_crypt(const uint8_t *key, uint8_t key_size,
                              const uint8_t iv[NFC_ULC_AUTH_BLOCK_SIZE],
                              const uint8_t *input, uint8_t *output,
                              size_t length, bool encrypt)
{
    union {
        des_context single;
        des3_context triple;
    } context;
    uint8_t chain[NFC_ULC_AUTH_BLOCK_SIZE];
    uint8_t block[NFC_ULC_AUTH_BLOCK_SIZE];
    memcpy(chain, iv, sizeof(chain));

    if (encrypt) {
        if (key_size == NFC_ULC_AUTH_KEY_SIZE_SINGLE) des_setkey_enc(&context.single, key);
        else if (key_size == NFC_ULC_AUTH_KEY_SIZE_3KEY) des3_set3key_enc(&context.triple, key);
        else des3_set2key_enc(&context.triple, key);
    } else {
        if (key_size == NFC_ULC_AUTH_KEY_SIZE_SINGLE) des_setkey_dec(&context.single, key);
        else if (key_size == NFC_ULC_AUTH_KEY_SIZE_3KEY) des3_set3key_dec(&context.triple, key);
        else des3_set2key_dec(&context.triple, key);
    }

    for (size_t offset = 0; offset < length; offset += NFC_ULC_AUTH_BLOCK_SIZE) {
        if (encrypt) {
            for (size_t i = 0; i < NFC_ULC_AUTH_BLOCK_SIZE; i++)
                block[i] = input[offset + i] ^ chain[i];
            if (key_size == NFC_ULC_AUTH_KEY_SIZE_SINGLE)
                des_crypt_ecb(&context.single, block, &output[offset]);
            else
                des3_crypt_ecb(&context.triple, block, &output[offset]);
            memcpy(chain, &output[offset], sizeof(chain));
        } else {
            memcpy(block, &input[offset], sizeof(block));
            if (key_size == NFC_ULC_AUTH_KEY_SIZE_SINGLE)
                des_crypt_ecb(&context.single, block, &output[offset]);
            else
                des3_crypt_ecb(&context.triple, block, &output[offset]);
            for (size_t i = 0; i < NFC_ULC_AUTH_BLOCK_SIZE; i++)
                output[offset + i] ^= chain[i];
            memcpy(chain, block, sizeof(chain));
        }
    }
}

void nfc_ulc_auth_rotate_left(const uint8_t input[NFC_ULC_AUTH_BLOCK_SIZE],
                              uint8_t output[NFC_ULC_AUTH_BLOCK_SIZE])
{
    memmove(output, input + 1, NFC_ULC_AUTH_BLOCK_SIZE - 1U);
    output[NFC_ULC_AUTH_BLOCK_SIZE - 1U] = input[0];
}

void nfc_ulc_auth_session_init(nfc_ulc_auth_session_t *session,
                               const uint8_t rnd_a[NFC_ULC_AUTH_BLOCK_SIZE])
{
    if (!session || !rnd_a) return;
    memset(session, 0, sizeof(*session));
    memcpy(session->rnd_a, rnd_a, sizeof(session->rnd_a));
}

bool nfc_ulc_auth_request_ex(nfc_ulc_auth_session_t *session,
                             const uint8_t *key, uint8_t key_size,
                             const uint8_t encrypted_rnd_b[NFC_ULC_AUTH_BLOCK_SIZE],
                             uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE])
{
    if (!session || !key || !encrypted_rnd_b || !request ||
        (key_size != NFC_ULC_AUTH_KEY_SIZE_SINGLE && key_size != NFC_ULC_AUTH_KEY_SIZE &&
         key_size != NFC_ULC_AUTH_KEY_SIZE_3KEY))
        return false;

    const uint8_t zero_iv[NFC_ULC_AUTH_BLOCK_SIZE] = {0};
    uint8_t rnd_b[NFC_ULC_AUTH_BLOCK_SIZE];
    uint8_t rotated[NFC_ULC_AUTH_BLOCK_SIZE];
    nfc_ulc_cbc_crypt(key, key_size, zero_iv, encrypted_rnd_b, rnd_b,
                      NFC_ULC_AUTH_BLOCK_SIZE, false);
    nfc_ulc_auth_rotate_left(rnd_b, rotated);
    memcpy(request, session->rnd_a, NFC_ULC_AUTH_BLOCK_SIZE);
    memcpy(request + NFC_ULC_AUTH_BLOCK_SIZE, rotated,
           NFC_ULC_AUTH_BLOCK_SIZE);
    nfc_ulc_cbc_crypt(key, key_size, encrypted_rnd_b, request, request,
                      NFC_ULC_AUTH_REQUEST_SIZE, true);
    memcpy(session->response_iv, request + NFC_ULC_AUTH_BLOCK_SIZE,
           sizeof(session->response_iv));
    return true;
}

bool nfc_ulc_auth_request(nfc_ulc_auth_session_t *session,
                          const uint8_t key[NFC_ULC_AUTH_KEY_SIZE],
                          const uint8_t encrypted_rnd_b[NFC_ULC_AUTH_BLOCK_SIZE],
                          uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE])
{
    return nfc_ulc_auth_request_ex(session, key, NFC_ULC_AUTH_KEY_SIZE,
                                   encrypted_rnd_b, request);
}

bool nfc_ulc_auth_verify_ex(const nfc_ulc_auth_session_t *session,
                            const uint8_t *key, uint8_t key_size,
                            const uint8_t encrypted_rnd_a[NFC_ULC_AUTH_BLOCK_SIZE])
{
    if (!session || !key || !encrypted_rnd_a ||
        (key_size != NFC_ULC_AUTH_KEY_SIZE_SINGLE && key_size != NFC_ULC_AUTH_KEY_SIZE &&
         key_size != NFC_ULC_AUTH_KEY_SIZE_3KEY))
        return false;

    uint8_t decrypted[NFC_ULC_AUTH_BLOCK_SIZE];
    uint8_t expected[NFC_ULC_AUTH_BLOCK_SIZE];
    nfc_ulc_cbc_crypt(key, key_size, session->response_iv, encrypted_rnd_a, decrypted,
                      NFC_ULC_AUTH_BLOCK_SIZE, false);
    nfc_ulc_auth_rotate_left(session->rnd_a, expected);

    uint8_t difference = 0;
    for (size_t i = 0; i < NFC_ULC_AUTH_BLOCK_SIZE; i++)
        difference |= decrypted[i] ^ expected[i];
    return difference == 0;
}

bool nfc_ulc_auth_verify(const nfc_ulc_auth_session_t *session,
                         const uint8_t key[NFC_ULC_AUTH_KEY_SIZE],
                         const uint8_t encrypted_rnd_a[NFC_ULC_AUTH_BLOCK_SIZE])
{
    return nfc_ulc_auth_verify_ex(session, key, NFC_ULC_AUTH_KEY_SIZE, encrypted_rnd_a);
}

void nfc_ulc_listener_auth_reset(nfc_ulc_listener_auth_t *listener)
{
    if (listener) memset(listener, 0, sizeof(*listener));
}

bool nfc_ulc_listener_auth_start(nfc_ulc_listener_auth_t *listener,
                                 const uint8_t key[NFC_ULC_AUTH_KEY_SIZE],
                                 const uint8_t rnd_b[NFC_ULC_AUTH_BLOCK_SIZE],
                                 uint8_t response[NFC_ULC_AUTH_BLOCK_SIZE + 1U])
{
    if (!listener || !key || !rnd_b || !response) return false;
    const uint8_t zero_iv[NFC_ULC_AUTH_BLOCK_SIZE] = {0};
    nfc_ulc_listener_auth_reset(listener);
    memcpy(listener->rnd_b, rnd_b, sizeof(listener->rnd_b));
    nfc_ulc_cbc_crypt(key, NFC_ULC_AUTH_KEY_SIZE, zero_iv, rnd_b, listener->encrypted_rnd_b,
                      NFC_ULC_AUTH_BLOCK_SIZE, true);
    response[0] = 0xAF;
    memcpy(&response[1], listener->encrypted_rnd_b, NFC_ULC_AUTH_BLOCK_SIZE);
    listener->awaiting_reader = true;
    return true;
}

bool nfc_ulc_listener_auth_finish(nfc_ulc_listener_auth_t *listener,
                                  const uint8_t key[NFC_ULC_AUTH_KEY_SIZE],
                                  const uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE],
                                  uint8_t response[NFC_ULC_AUTH_BLOCK_SIZE + 1U])
{
    if (!listener || !key || !request || !response || !listener->awaiting_reader)
        return false;

    uint8_t decoded[NFC_ULC_AUTH_REQUEST_SIZE];
    uint8_t expected[NFC_ULC_AUTH_BLOCK_SIZE];
    uint8_t rotated_rnd_a[NFC_ULC_AUTH_BLOCK_SIZE];
    nfc_ulc_cbc_crypt(key, NFC_ULC_AUTH_KEY_SIZE, listener->encrypted_rnd_b, request, decoded,
                      NFC_ULC_AUTH_REQUEST_SIZE, false);
    nfc_ulc_auth_rotate_left(listener->rnd_b, expected);
    uint8_t difference = 0;
    for (size_t i = 0; i < NFC_ULC_AUTH_BLOCK_SIZE; i++)
        difference |= decoded[NFC_ULC_AUTH_BLOCK_SIZE + i] ^ expected[i];

    listener->awaiting_reader = false;
    listener->authenticated = difference == 0;
    if (!listener->authenticated) return false;

    nfc_ulc_auth_rotate_left(decoded, rotated_rnd_a);
    response[0] = 0x00;
    nfc_ulc_cbc_crypt(key, NFC_ULC_AUTH_KEY_SIZE, request + NFC_ULC_AUTH_BLOCK_SIZE,
                      rotated_rnd_a, &response[1], NFC_ULC_AUTH_BLOCK_SIZE, true);
    return true;
}

bool nfc_ulc_listener_page_access(uint16_t page, bool write,
                                  uint8_t auth0, uint8_t auth1,
                                  bool authenticated)
{
    if (page >= 48U) return false;
    if (page >= 44U || authenticated || auth0 < 3U || auth0 >= 48U) return true;
    if (page >= auth0 && (write || (auth1 & 1U) == 0U)) return false;
    return true;
}

static int nfc_ulc_hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + c - 'a';
    if (c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

bool nfc_ulc_parse_key_sized(const char *line, uint8_t *key, uint8_t capacity,
                             uint8_t *key_size)
{
    if (!line || !key || !key_size || capacity < NFC_ULC_AUTH_KEY_SIZE) return false;

    uint8_t parsed[NFC_ULC_AUTH_KEY_SIZE_3KEY];
    uint8_t count = 0;
    while (*line != '\0') {
        while (*line == ' ' || *line == '\t' || *line == '\r' || *line == '\n') line++;
        if (*line == '\0') break;
        if (*line == '#' || count >= capacity || count >= sizeof(parsed) ||
            line[1] == '\0') return false;
        int high = nfc_ulc_hex_nibble(line[0]);
        int low = nfc_ulc_hex_nibble(line[1]);
        if (high < 0 || low < 0) return false;
        parsed[count++] = (uint8_t)((high << 4) | low);
        line += 2;
    }
    if (count != NFC_ULC_AUTH_KEY_SIZE && count != NFC_ULC_AUTH_KEY_SIZE_3KEY)
        return false;

    memcpy(key, parsed, count);
    *key_size = count;
    return true;
}

bool nfc_ulc_parse_key_line(const char *line, uint8_t key[NFC_ULC_AUTH_KEY_SIZE])
{
    uint8_t key_size = 0;
    return nfc_ulc_parse_key_sized(line, key, NFC_ULC_AUTH_KEY_SIZE, &key_size);
}

void nfc_ulc_format_key_line(const uint8_t key[NFC_ULC_AUTH_KEY_SIZE],
                             char text[NFC_ULC_AUTH_KEY_SIZE * 2U + 1U])
{
    static const char hex[] = "0123456789ABCDEF";
    if (!text) return;
    if (!key) {
        text[0] = '\0';
        return;
    }
    for (size_t i = 0; i < NFC_ULC_AUTH_KEY_SIZE; i++) {
        text[i * 2U] = hex[key[i] >> 4];
        text[i * 2U + 1U] = hex[key[i] & 0x0FU];
    }
    text[NFC_ULC_AUTH_KEY_SIZE * 2U] = '\0';
}
