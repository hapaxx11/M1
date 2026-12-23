/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HONDA_V6_H
#define SUBGHZ_HONDA_V6_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t previous;
    uint16_t zeros;
    uint8_t count;
    uint8_t start;
    uint8_t step;
    bool at_mid;
    bool closing;
    bool previous_valid;
} SubGhzHondaV6Decoder;

void subghz_honda_v6_init(SubGhzHondaV6Decoder *decoder);
bool subghz_honda_v6_feed(SubGhzHondaV6Decoder *decoder, uint32_t duration,
                          uint64_t *data);
uint32_t subghz_honda_v6_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_honda_v6_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);
bool subghz_honda_v6_pack_key(uint64_t block, uint64_t *key,
                              uint64_t *data_hi, uint32_t *bits);
bool subghz_honda_v6_unpack_key(uint64_t key, uint64_t data_hi, uint32_t bits,
                                uint8_t variant, uint64_t *block);

#endif
