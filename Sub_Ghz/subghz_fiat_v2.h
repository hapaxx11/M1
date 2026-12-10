/* See COPYING.txt for license details. */

#ifndef SUBGHZ_FIAT_V2_H
#define SUBGHZ_FIAT_V2_H

#include <stdint.h>
#include <stdbool.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FIAT_V2_WIRE_BYTES 14u
#define FIAT_V2_WIRE_BITS  112u
#define FIAT_V2_MAX_PAIRS  693u

bool m1_fiat_v2_parse_frame(const uint8_t raw[FIAT_V2_WIRE_BYTES],
                            uint32_t *uid, uint8_t *button,
                            uint32_t *hop, uint32_t *counter);
uint8_t subghz_decode_fiat_v2(uint16_t p, uint16_t pulsecount);

uint32_t subghz_fiat_v2_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions);
uint32_t subghz_fiat_v2_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions);

#ifdef __cplusplus
}
#endif

#endif /* SUBGHZ_FIAT_V2_H */
