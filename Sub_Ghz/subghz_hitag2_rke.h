/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HITAG2_RKE_H
#define SUBGHZ_HITAG2_RKE_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_hitag2_hell.h"
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint64_t extra;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
} SubGhzHitag2RkeSignal;

typedef struct {
    int16_t durations[700];
    uint16_t count;
} SubGhzHitag2RkeDecoder;

void subghz_hitag2_rke_init(SubGhzHitag2RkeDecoder *decoder);
bool subghz_hitag2_rke_feed(SubGhzHitag2RkeDecoder *decoder, bool level,
                            uint32_t duration, SubGhzHitag2RkeSignal *signal);
bool subghz_hitag2_rke_validate_fields(uint64_t data, uint32_t keystream,
                                       SubGhzHitag2RkeSignal *signal);
bool subghz_hitag2_rke_recovery_request(uint64_t data, uint32_t keystream,
                                        SubGhzHitag2HellRequest *request);
void subghz_hitag2_rke_frame_data(uint32_t uid, uint8_t button, uint16_t counter,
                                  uint32_t keystream, uint8_t out[13]);
uint32_t subghz_hitag2_rke_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions);
uint32_t subghz_hitag2_rke_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions);

#endif
