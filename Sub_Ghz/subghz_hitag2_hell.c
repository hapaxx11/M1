/* See COPYING.txt for license details. */

/* Streaming, cancellable adaptation of qDoctor's GPL-3.0 Hitag2 Hell CPU
 * search. Candidates and matching states are processed immediately, avoiding
 * the reference implementation's multi-megabyte candidate/state arrays. */

#include "subghz_hitag2_hell.h"
#include <stddef.h>
#include <string.h>

static uint32_t hell_i4(uint64_t x, int a, int b, int c, int d)
{
    return (uint32_t)((((x >> a) & 1u) << 3u) | (((x >> b) & 1u) << 2u) |
                      (((x >> c) & 1u) << 1u) | ((x >> d) & 1u));
}

static uint8_t hell_f20(uint64_t state)
{
    const uint8_t s0 = (uint8_t)((0x3C65u >> hell_i4(state, 2, 3, 5, 6)) & 1u);
    const uint8_t s1 = (uint8_t)((0xEE5u >> hell_i4(state, 8, 12, 14, 15)) & 1u);
    const uint8_t s2 = (uint8_t)((0xEE5u >> hell_i4(state, 17, 21, 23, 26)) & 1u);
    const uint8_t s3 = (uint8_t)((0xEE5u >> hell_i4(state, 28, 29, 31, 33)) & 1u);
    const uint8_t s4 = (uint8_t)((0x3C65u >> hell_i4(state, 34, 43, 44, 46)) & 1u);
    return (uint8_t)((0xDD3929Bu >> ((s0 << 4u) | (s1 << 3u) | (s2 << 2u) |
                                     (s3 << 1u) | s4)) & 1u);
}

static uint64_t hell_lfsr(uint64_t state)
{
    const uint64_t fb = ((state >> 0) ^ (state >> 2) ^ (state >> 3) ^
                         (state >> 6) ^ (state >> 7) ^ (state >> 8) ^
                         (state >> 16) ^ (state >> 22) ^ (state >> 23) ^
                         (state >> 26) ^ (state >> 30) ^ (state >> 41) ^
                         (state >> 42) ^ (state >> 43) ^ (state >> 46) ^
                         (state >> 47)) & 1ULL;
    return (state >> 1) | (fb << 47);
}

static uint64_t hell_rev16(uint64_t x)
{
    uint64_t y = 0;
    for (int i = 0; i < 16; i++)
        y = (y << 1) | ((x >> i) & 1ULL);
    return y;
}

static uint64_t hell_init(uint64_t key, uint32_t uid, uint32_t counter,
                          uint8_t button)
{
    const uint32_t nonce = (counter << 4u) | (button & 0x0Fu);
    uint64_t state = 0;
    for (int i = 32; i < 48; i++)
        state = (state << 1) | ((key >> i) & 1ULL);
    for (int i = 0; i < 32; i++)
        state = (state << 1) | ((uid >> i) & 1u);
    for (int i = 0; i < 32; i++)
    {
        const uint64_t nonce_bit = (uint64_t)hell_f20(state) ^
                                   ((nonce >> (31 - i)) & 1u);
        state = (state >> 1) |
                (((nonce_bit ^ ((key >> (31 - i)) & 1ULL)) & 1ULL) << 47);
    }
    return state;
}

static uint32_t hell_ks(uint64_t state)
{
    uint32_t c = 0;
    for (int i = 0; i < 32; i++)
    {
        c = (c << 1) | hell_f20(state);
        state = hell_lfsr(state);
    }
    return c;
}

uint64_t subghz_hitag2_hell_expand_taps(uint32_t index20)
{
    uint64_t fill = 0;
    uint64_t mask = HITAG2_HELL_LAYER0_MASK;
    uint64_t value = index20;
    for (uint32_t bit = 0; bit < 48; bit++)
    {
        if (mask & 1ULL)
        {
            fill |= (value & 1ULL) << bit;
            value >>= 1;
        }
        mask >>= 1;
    }
    return fill;
}

bool subghz_hitag2_hell_candidate46(uint32_t hop, uint32_t index20,
                                    uint64_t *candidate46)
{
    const uint64_t state = subghz_hitag2_hell_expand_taps(index20);
    if (hell_f20(state) != (uint8_t)(hop >> 31))
        return false;
    if (candidate46)
        *candidate46 = state >> 2;
    return true;
}

static void hell_pack_candidate(uint64_t candidate46, uint16_t out[3])
{
    out[0] = (uint16_t)((candidate46 >> 32) & 0xFFFFu);
    out[1] = (uint16_t)((candidate46 >> 16) & 0xFFFFu);
    out[2] = (uint16_t)(candidate46 & 0xFFFFu);
}

static void hell_bitslice_keystream(uint32_t hop, uint32_t keystream[32])
{
    for (uint32_t i = 0; i < 32; i++)
        keystream[i] = ((hop >> (31u - i)) & 1u) ? 0u : 0xFFFFFFFFu;
}

static uint64_t hell_lfsr_inv(uint64_t state)
{
    const uint64_t poly = (0xCE0044C101CDULL >> 1) | (1ULL << 47);
    uint64_t parity = state & poly;
    parity ^= parity >> 32;
    parity ^= parity >> 16;
    parity ^= parity >> 8;
    parity ^= parity >> 4;
    parity ^= parity >> 2;
    parity ^= parity >> 1;
    return ((state << 1) | (parity & 1ULL)) & ((1ULL << 48) - 1ULL);
}

uint64_t subghz_hitag2_hell_finish_state(uint64_t state)
{
    state = hell_lfsr_inv(state & ((1ULL << 48) - 1ULL));
    return hell_lfsr_inv(state) & ((1ULL << 48) - 1ULL);
}

uint64_t subghz_hitag2_hell_equiv_key(uint64_t init, uint32_t uid,
                                      uint32_t cnt, uint8_t btn)
{
    const uint64_t key_hi16 = hell_rev16(init & 0xFFFFULL);
    uint64_t key = key_hi16 << 32;
    uint64_t state = 0;
    for (int i = 32; i < 48; i++)
        state = (state << 1) | ((key >> i) & 1ULL);
    for (int i = 0; i < 32; i++)
        state = (state << 1) | ((uid >> i) & 1u);

    const uint32_t nonce = (cnt << 4u) | (btn & 0x0Fu);
    uint64_t key_lo = 0;
    for (int i = 0; i < 32; i++)
    {
        const uint64_t inj = (init >> (16 + i)) & 1ULL;
        const uint64_t f = hell_f20(state);
        const uint64_t nbit = (i < 18) ? 0ULL : ((nonce >> (31 - i)) & 1u);
        const uint64_t kbit = inj ^ f ^ nbit;
        key_lo |= kbit << (31 - i);
        state = (state >> 1) | (inj << 47);
    }
    return (key | key_lo) & 0xFFFFFFFFFFFFULL;
}

uint32_t subghz_hitag2_hell_authenticator(uint64_t key, uint32_t uid,
                                          uint32_t cnt, uint8_t btn)
{
    return hell_ks(hell_init(key, uid, cnt, btn));
}

typedef uint32_t bitslice_t;
typedef uint32_t uint;
typedef uint64_t ulong;
typedef uint16_t ushort;
typedef uint8_t uchar;
#define HITAG2HELL_KERNEL_PRELUDE 1
#define HITAG2HELL_INLINE static inline
#define HITAG2HELL_GLOBAL
#define HITAG2HELL_ATOMIC_UINT uint
#define HITAG2HELL_RESTRICT restrict
#define HITAG2HELL_CLZ(x) ((x) ? (uint)__builtin_clz(x) : 32u)
#define HITAG2HELL_ATOMIC_INC(p) __sync_fetch_and_add((p), 1u)
#define HITAG2HELL_NEGBOOL(c) ((bitslice_t)((c) ? 0xFFFFFFFFu : 0u))
#include "hitag2hell_f.inc"
#include "hitag2hell_kernel.inc"

uint32_t subghz_hitag2_hell_search_candidate(uint32_t hop, uint64_t candidate46,
                                             uint64_t *states, uint32_t cap)
{
    uint32_t keystream[32];
    uint16_t packed[3];
    uint32_t found = 0;
    hell_bitslice_keystream(hop, keystream);
    hell_pack_candidate(candidate46, packed);
    for (uint32_t i1 = 0; i1 < HITAG2_HELL_I1_SPAN; i1++)
        hitag2hell_find_state(keystream, packed, states, &found, 0, 0, i1, cap);
    return found;
}

static bool hell_try_state(const SubGhzHitag2HellRequest *requests,
                           uint8_t request_count, uint64_t raw_state,
                           uint32_t candidate, SubGhzHitag2HellResult *result)
{
    const uint64_t init = subghz_hitag2_hell_finish_state(raw_state);
    for (uint8_t r = 0; r < request_count; r++)
    {
        const SubGhzHitag2HellRequest *req = &requests[r];
        const uint32_t uids[2] = {req->uid, ~req->uid};
        for (uint8_t u = 0; u < 2; u++)
        {
            const uint64_t key = subghz_hitag2_hell_equiv_key(
                init, uids[u], req->cnt, req->btn);
            result->keys_tried++;
            if (subghz_hitag2_hell_authenticator(key, uids[u], req->cnt,
                                                 req->btn) != req->hop)
                continue;
            if (req->has_second &&
                subghz_hitag2_hell_authenticator(
                    key, uids[u], req->cnt2,
                    req->btn2 ? req->btn2 : req->btn) != req->hop2)
                continue;
            result->key = key;
            result->state = init;
            result->uid = uids[u];
            result->candidate = candidate;
            result->request = r;
            return true;
        }
    }
    return false;
}

bool subghz_hitag2_hell_run_range(subghz_bruteforce_job_t *job,
                                  const SubGhzHitag2HellRequest *requests,
                                  uint8_t request_count,
                                  uint32_t start, uint32_t end,
                                  SubGhzHitag2HellResult *result)
{
    if (!job || !requests || !result || request_count == 0 ||
        request_count > HITAG2_HELL_MAX_REQUESTS || start >= end ||
        end > HITAG2_HELL_CANDIDATES)
        return false;
    memset(result, 0, sizeof(*result));
    if (atomic_load(&job->status) != SUBGHZ_BRUTEFORCE_JOB_RUNNING)
        subghz_bruteforce_job_begin(job, end - start);

    uint32_t rank = 0;
    for (uint32_t index20 = 0; index20 < (1UL << 20); index20++)
    {
        uint64_t candidate;
        if (!subghz_hitag2_hell_candidate46(requests[0].hop, index20, &candidate))
            continue;
        if (rank >= start)
        {
            uint32_t keystream[32];
            uint16_t packed[3];
            hell_bitslice_keystream(requests[0].hop, keystream);
            hell_pack_candidate(candidate, packed);
            for (uint32_t i1 = 0; i1 < HITAG2_HELL_I1_SPAN; i1++)
            {
                uint64_t states[32];
                uint32_t found = 0;
                hitag2hell_find_state(keystream, packed, states, &found,
                                      0, 0, i1, 32);
                result->states_tested += found;
                for (uint32_t i = 0; i < found; i++)
                {
                    if (hell_try_state(requests, request_count, states[i],
                                       rank, result))
                    {
                        subghz_bruteforce_job_advance(job, true, rank);
                        return true;
                    }
                }
                if (atomic_load(&job->cancel))
                    break;
            }
            subghz_bruteforce_job_advance(job, false, rank);
            if (atomic_load(&job->status) != SUBGHZ_BRUTEFORCE_JOB_RUNNING)
                return false;
        }
        rank++;
        if (rank >= end)
            break;
    }
    return false;
}
