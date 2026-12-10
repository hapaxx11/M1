/* See COPYING.txt for license details. */

#ifndef SUBGHZ_HITAG2_HELL_H
#define SUBGHZ_HITAG2_HELL_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_bruteforce_job.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HITAG2_HELL_LAYER0_MASK 0x5806B4A2D16CULL
#define HITAG2_HELL_I1_SPAN     1024u
#define HITAG2_HELL_CANDIDATES  524288u
#define HITAG2_HELL_MAX_REQUESTS 4u

typedef struct {
    uint32_t hop;
    uint32_t uid;
    uint32_t cnt;
    uint8_t btn;
    uint32_t hop2;
    uint32_t cnt2;
    uint8_t btn2;
    bool has_second;
} SubGhzHitag2HellRequest;

typedef struct {
    uint64_t key;
    uint64_t state;
    uint32_t uid;
    uint32_t candidate;
    uint32_t states_tested;
    uint32_t keys_tried;
    uint8_t request;
} SubGhzHitag2HellResult;

uint64_t subghz_hitag2_hell_expand_taps(uint32_t index20);
bool subghz_hitag2_hell_candidate46(uint32_t hop, uint32_t index20,
                                    uint64_t *candidate46);
uint64_t subghz_hitag2_hell_finish_state(uint64_t state);
uint64_t subghz_hitag2_hell_equiv_key(uint64_t init, uint32_t uid,
                                      uint32_t cnt, uint8_t btn);
uint32_t subghz_hitag2_hell_authenticator(uint64_t key, uint32_t uid,
                                          uint32_t cnt, uint8_t btn);
uint32_t subghz_hitag2_hell_search_candidate(uint32_t hop, uint64_t candidate46,
                                             uint64_t *states, uint32_t cap);

bool subghz_hitag2_hell_run_range(subghz_bruteforce_job_t *job,
                                  const SubGhzHitag2HellRequest *requests,
                                  uint8_t request_count,
                                  uint32_t start, uint32_t end,
                                  SubGhzHitag2HellResult *result);

static inline bool subghz_hitag2_hell_run(
    subghz_bruteforce_job_t *job, const SubGhzHitag2HellRequest *requests,
    uint8_t request_count, SubGhzHitag2HellResult *result)
{
    return subghz_hitag2_hell_run_range(job, requests, request_count, 0,
                                        HITAG2_HELL_CANDIDATES, result);
}

#ifdef __cplusplus
}
#endif

#endif
