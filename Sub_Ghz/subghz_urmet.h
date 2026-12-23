/* See COPYING.txt for license details. */

#ifndef SUBGHZ_URMET_H
#define SUBGHZ_URMET_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#ifdef __cplusplus
extern "C" {
#endif

#define URMET_MAX_BYTES 40u
#define URMET_MAX_GAPS  192u

typedef struct {
    uint8_t bit_buf[512];
    uint8_t gaps[URMET_MAX_GAPS];
    uint16_t bit_count;
    uint16_t gap_count;
    uint16_t man_edges;
    uint8_t step;
    bool pending_high;
} UrmetDecoder;

typedef struct {
    uint64_t key;
    uint8_t byte_count;
    uint16_t bit_count;
    uint8_t raw[URMET_MAX_BYTES];
} UrmetSignal;

void urmet_decoder_reset(UrmetDecoder *decoder);
bool urmet_feed(UrmetDecoder *decoder, bool level, uint32_t duration,
                UrmetSignal *signal);
uint32_t urmet_required_pairs(const SubGhzKeyParams *params,
                              uint8_t repetitions);
uint32_t urmet_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                      uint32_t max_pairs, uint8_t repetitions);
uint16_t urmet_build_gaps(const uint8_t *bytes, uint8_t count, uint8_t *gaps);
void subghz_urmet_reset(void);

#ifdef __cplusplus
}
#endif

#endif
