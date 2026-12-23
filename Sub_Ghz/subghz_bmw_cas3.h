/* See COPYING.txt for license details. */

#ifndef SUBGHZ_BMW_CAS3_H
#define SUBGHZ_BMW_CAS3_H

#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint8_t bit_count;
} SubGhzBmwCas3Signal;

typedef enum {
    BmwCas3Sync = 0,
    BmwCas3Mark,
    BmwCas3Space,
} SubGhzBmwCas3Step;

typedef struct {
    uint8_t bits[16];
    uint8_t sync_count;
    uint8_t bit_count;
    SubGhzBmwCas3Step step;
    bool just_emitted;
} SubGhzBmwCas3Decoder;

void subghz_bmw_cas3_init(SubGhzBmwCas3Decoder *decoder);
void subghz_bmw_cas3_reset(SubGhzBmwCas3Decoder *decoder);
bool subghz_bmw_cas3_feed(SubGhzBmwCas3Decoder *decoder, bool level,
                          uint32_t duration, SubGhzBmwCas3Signal *signal);
uint32_t subghz_bmw_cas3_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions);
uint32_t subghz_bmw_cas3_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions);

#endif
