/* See COPYING.txt for license details. */

#ifndef SUBGHZ_EDGE_S508_H
#define SUBGHZ_EDGE_S508_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"
#include "subghz_manchester_decoder.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint64_t decode_data;
    uint8_t decode_count;
    bool half_pending;
    bool half_level;
} EdgeDecoder;

typedef struct {
    ManchesterState manchester;
    uint64_t payload_hi;
    uint64_t payload_lo;
    uint16_t sync_shift;
    uint16_t payload_count;
    bool sync_locked;
    bool inverted;
} S508Decoder;

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint8_t button;
    uint8_t bit_count;
} EdgeS508Signal;

void edge_decoder_reset(EdgeDecoder *decoder);
bool edge_feed(EdgeDecoder *decoder, bool level, uint32_t duration,
               EdgeS508Signal *signal);
uint32_t edge_required_pairs(const SubGhzKeyParams *params, uint8_t repetitions);
uint32_t edge_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                     uint32_t max_pairs, uint8_t repetitions);

void s508_decoder_reset(S508Decoder *decoder);
bool s508_feed(S508Decoder *decoder, bool level, uint32_t duration,
               EdgeS508Signal *signal);
uint32_t s508_required_pairs(const SubGhzKeyParams *params, uint8_t repetitions);
uint32_t s508_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                     uint32_t max_pairs, uint8_t repetitions);
void subghz_edge_s508_reset(void);

#ifdef __cplusplus
}
#endif

#endif
