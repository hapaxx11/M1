/* See COPYING.txt for license details. */
#ifndef M1_RPC_ACTIONS_H_
#define M1_RPC_ACTIONS_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static inline bool m1_rpc_esp_info_init_requested(uint16_t len,
                                                   const uint8_t *payload)
{
    return len > 0u && payload && payload[0] == 1u;
}

static inline bool m1_rpc_nfc_apdu_parse(const uint8_t *payload, size_t len,
                                          uint8_t *protocol, const uint8_t **tx,
                                          uint16_t *tx_len)
{
    if (!payload || !protocol || !tx || !tx_len || len < 4u) return false;
    uint16_t length = (uint16_t)payload[1] | ((uint16_t)payload[2] << 8);
    if (payload[0] > 3u || length == 0u || length > 256u || len != (size_t)length + 3u)
        return false;
    *protocol = payload[0];
    *tx = payload + 3;
    *tx_len = length;
    return true;
}

static inline int m1_rpc_nfc_read_format(uint8_t *out, size_t capacity,
                                          uint8_t tech, uint8_t family,
                                          const uint8_t *uid, uint8_t uid_len)
{
    if (uid_len > 10u) uid_len = 10u;
    if (!out || capacity < (size_t)uid_len + 4u || (uid_len > 0u && !uid)) return -1;
    out[0] = uid_len > 0u ? 1u : 0u;
    out[1] = tech;
    out[2] = family;
    out[3] = uid_len;
    for (uint8_t i = 0; i < uid_len; i++) out[i + 4u] = uid[i];
    return (int)uid_len + 4;
}

static inline bool m1_rpc_subghz_path_valid(const uint8_t *payload, uint16_t len)
{
    if (!payload || len == 0u || len > 255u)
        return false;
    for (uint16_t i = 0; i < len; i++)
        if (payload[i] < 0x20u || payload[i] > 0x7Eu)
            return false;
    return true;
}

#endif /* M1_RPC_ACTIONS_H_ */
