/* See COPYING.txt for license details. */

#ifndef SUBGHZ_AUDI_V3_H
#define SUBGHZ_AUDI_V3_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

#define SUBGHZ_AUDI_V3_BCM2_FLAG (1ULL << 40)

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint16_t counter;
    uint8_t button;
    bool crc_valid;
} SubGhzAudiV3Signal;

typedef enum {
    AudiV3Reset = 0,
    AudiV3Preamble,
    AudiV3Data,
} SubGhzAudiV3Step;

typedef struct {
    uint8_t bits[97];
    uint16_t preamble_count;
    uint8_t bit_count;
    SubGhzAudiV3Step step;
    bool half;
} SubGhzAudiV3Decoder;

void subghz_audi_v3_init(SubGhzAudiV3Decoder *decoder);
bool subghz_audi_v3_feed(SubGhzAudiV3Decoder *decoder, bool level,
                         uint32_t duration, SubGhzAudiV3Signal *signal);
bool subghz_audi_v3_bcm2_key_file(uint64_t data, uint32_t counter, uint8_t check);
void subghz_audi_v3_authenticator(const uint8_t key[16], const uint8_t car[4],
                                  uint32_t counter, const uint8_t key_id[4],
                                  uint8_t button, uint8_t out[6]);
uint32_t subghz_audi_v3_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions);
uint32_t subghz_audi_v3_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions);

#endif
