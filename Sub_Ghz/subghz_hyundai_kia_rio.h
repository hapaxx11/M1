/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HYUNDAI_KIA_RIO_H
#define SUBGHZ_HYUNDAI_KIA_RIO_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint8_t button;
} SubGhzHyundaiKiaRioSignal;

typedef struct {
    uint64_t data;
    uint8_t count;
    uint8_t step;
} SubGhzHyundaiKiaRioDecoder;

void subghz_hyundai_kia_rio_init(SubGhzHyundaiKiaRioDecoder *decoder);
bool subghz_hyundai_kia_rio_feed(SubGhzHyundaiKiaRioDecoder *decoder, bool level,
                                 uint32_t duration,
                                 SubGhzHyundaiKiaRioSignal *signal);
uint32_t subghz_hyundai_kia_rio_required_pairs(const SubGhzKeyParams *params,
                                               uint8_t repetitions);
uint32_t subghz_hyundai_kia_rio_encode(const SubGhzKeyParams *params,
                                       SubGhzRawPair *out, uint32_t max_pairs,
                                       uint8_t repetitions);

#endif
