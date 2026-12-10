/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HITAG2_KEY_STORE_H
#define SUBGHZ_HITAG2_KEY_STORE_H

#include "subghz_hitag2_keys.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SUBGHZ_HITAG2_KEY_STORE_PATH "0:/SUBGHZ/assets/hitag2_keys.txt"

bool subghz_hitag2_key_store_lookup(const char *protocol, uint32_t uid,
                                    uint32_t counter, uint8_t button,
                                    uint32_t hop, uint8_t key_out[6],
                                    uint32_t *epoch_out);
bool subghz_hitag2_key_store_save(uint32_t uid, const uint8_t standard_key[6],
                                  uint32_t epoch,
                                  SubGhzHitag2KeyOrder order);

#ifdef __cplusplus
}
#endif

#endif
