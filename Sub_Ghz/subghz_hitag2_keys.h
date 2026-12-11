/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HITAG2_KEYS_H
#define SUBGHZ_HITAG2_KEYS_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HITAG2_KEY_EPOCH_MASK 0x3FFFFu

typedef enum {
    HITAG2_KEY_ORDER_UNKNOWN = 0,
    HITAG2_KEY_ORDER_STANDARD,
    HITAG2_KEY_ORDER_FIAT_BCM,
} SubGhzHitag2KeyOrder;

typedef struct {
    uint8_t key[6];
    bool has_key;
    uint32_t epoch;
    uint32_t seed;
    bool has_seed;
} SubGhzHitag2KeyRecord;

SubGhzHitag2KeyOrder subghz_hitag2_key_protocol_order(const char *protocol);
bool subghz_hitag2_key_parse_line(const char *line, uint32_t *uid,
                                  SubGhzHitag2KeyRecord *record);
void subghz_hitag2_key_format_line(char *out, size_t size, uint32_t uid,
                                   const SubGhzHitag2KeyRecord *record);
void subghz_hitag2_key_rotate(const uint8_t in[6], uint8_t out[6]);
uint64_t subghz_hitag2_key_from_bytes(const uint8_t key[6]);
void subghz_hitag2_key_to_bytes(uint64_t key, uint8_t out[6]);
bool subghz_hitag2_key_verify(const SubGhzHitag2KeyRecord *record,
                              SubGhzHitag2KeyOrder order, uint32_t uid,
                              uint32_t counter, uint8_t button, uint32_t hop,
                              uint8_t epoch_attempts, uint8_t key_out[6],
                              uint32_t *epoch_out);

#ifdef __cplusplus
}
#endif

#endif
