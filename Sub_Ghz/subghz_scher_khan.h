/* See COPYING.txt for license details. */

#ifndef SUBGHZ_SCHER_KHAN_H
#define SUBGHZ_SCHER_KHAN_H

#include <stdint.h>
#include <stdbool.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SCHER_KHAN_VARIANT_UNKNOWN  0u
#define SCHER_KHAN_VARIANT_STATIC   1u
#define SCHER_KHAN_VARIANT_DYNAMIC  2u
#define SCHER_KHAN_VARIANT_PRO      3u
#define SCHER_KHAN_VARIANT_RESPONSE 4u

uint8_t subghz_scher_khan_variant_from_bits(uint32_t bit_count);
bool subghz_scher_khan_pro_decode(uint64_t data, uint32_t *serial,
                                  uint8_t *button, uint16_t *counter,
                                  uint8_t *pro_kind);
uint64_t subghz_scher_khan_pro_encode(uint64_t data, uint8_t button,
                                      uint16_t counter, uint8_t *pro_kind);
uint64_t subghz_scher_khan_dynamic_encode(uint64_t data, uint8_t button,
                                          uint16_t counter);
uint32_t subghz_scher_khan_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions);
uint32_t subghz_scher_khan_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions);

#ifdef __cplusplus
}
#endif

#endif /* SUBGHZ_SCHER_KHAN_H */
