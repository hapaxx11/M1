/* See COPYING.txt for license details. */

#ifndef SUBGHZ_BMW_V3_H
#define SUBGHZ_BMW_V3_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t counter;
    uint8_t button;
    bool crc_valid;
} SubGhzBmwV3Signal;

typedef enum {
    BmwV3Reset = 0,
    BmwV3WaitGap,
    BmwV3FindHeader,
    BmwV3CollectData,
} SubGhzBmwV3Step;

typedef struct {
    uint64_t data;
    uint32_t te_last;
    uint16_t nbit;
    uint8_t check;
    SubGhzBmwV3Step step;
} SubGhzBmwV3Decoder;

void subghz_bmw_v3_init(SubGhzBmwV3Decoder *decoder);
bool subghz_bmw_v3_feed(SubGhzBmwV3Decoder *decoder, bool level,
                        uint32_t duration, SubGhzBmwV3Signal *signal);
bool subghz_bmw_v3_flush(SubGhzBmwV3Decoder *decoder, SubGhzBmwV3Signal *signal);
uint8_t subghz_bmw_v3_payload_xor(uint64_t data);
uint32_t subghz_bmw_v3_authenticator(uint32_t uid, uint32_t counter,
                                     const uint8_t key[6]);
bool subghz_bmw_v3_recover_counter(uint32_t uid, const uint8_t key[6],
                                   uint32_t auth, uint8_t low, uint32_t stored,
                                   uint32_t *recovered);
uint64_t subghz_bmw_v3_frame_for_counter(uint16_t id, uint32_t uid,
                                         const uint8_t key[6], uint32_t counter,
                                         uint8_t button, uint8_t *check);
uint32_t subghz_bmw_v3_required_pairs(const SubGhzKeyParams *params,
                                      uint8_t repetitions);
uint32_t subghz_bmw_v3_encode(const SubGhzKeyParams *params,
                              SubGhzRawPair *out, uint32_t max_pairs,
                              uint8_t repetitions);

#endif
