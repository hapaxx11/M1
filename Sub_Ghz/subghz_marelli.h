/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MARELLI_H
#define SUBGHZ_MARELLI_H

#include "subghz_key_encoder.h"

void subghz_marelli_rebuild_frame(uint64_t key, uint32_t extra, uint8_t bits,
                                  uint8_t raw[13]);
uint32_t subghz_marelli_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions);
uint32_t subghz_marelli_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions);

#endif
