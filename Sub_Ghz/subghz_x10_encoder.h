/* See COPYING.txt for license details. */

#ifndef SUBGHZ_X10_ENCODER_H
#define SUBGHZ_X10_ENCODER_H

#include "subghz_key_encoder.h"

uint32_t subghz_x10_required_pairs(const SubGhzKeyParams *params,
                                   uint8_t repetitions);
uint32_t subghz_x10_encode(const SubGhzKeyParams *params,
                           SubGhzRawPair *out, uint32_t max_pairs,
                           uint8_t repetitions);

#endif
