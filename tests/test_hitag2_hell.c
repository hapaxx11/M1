/* See COPYING.txt for license details. */

#include <string.h>
#include "unity.h"
#include "subghz_hitag2_hell.h"

static subghz_bruteforce_job_t job;

void setUp(void) { subghz_bruteforce_job_init(&job); }
void tearDown(void) {}

static SubGhzHitag2HellRequest known_request(void)
{
    return (SubGhzHitag2HellRequest) {
        .hop = 0xF003694F,
        .uid = 0x949606B3,
        .cnt = 0x13D,
        .btn = 8,
        .hop2 = 0xD42B01C8,
        .cnt2 = 0x13E,
        .btn2 = 8,
        .has_second = true,
    };
}

static uint64_t candidate_at_rank(uint32_t hop, uint32_t wanted)
{
    uint32_t rank = 0;
    for (uint32_t i = 0; i < (1UL << 20); i++)
    {
        uint64_t candidate;
        if (subghz_hitag2_hell_candidate46(hop, i, &candidate))
        {
            if (rank++ == wanted)
                return candidate;
        }
    }
    return 0;
}

static void test_cipher_and_kernel_match_reference_vectors(void)
{
    const SubGhzHitag2HellRequest req = known_request();
    TEST_ASSERT_EQUAL_HEX32(req.hop,
        subghz_hitag2_hell_authenticator(0xA5E42428CA6DULL, req.uid,
                                         req.cnt, req.btn));
    TEST_ASSERT_EQUAL_HEX32(req.hop2,
        subghz_hitag2_hell_authenticator(0xA5E42428CA6DULL, req.uid,
                                         req.cnt2, req.btn2));

    const uint64_t candidate = candidate_at_rank(req.hop, 4352);
    uint64_t states[32];
    const uint32_t found = subghz_hitag2_hell_search_candidate(req.hop,
                                                               candidate,
                                                               states, 32);
    TEST_ASSERT_EQUAL_UINT32(2, found);
    TEST_ASSERT_EQUAL_HEX64(0x20FA5ACD1945ULL, states[0]);
    TEST_ASSERT_EQUAL_HEX64(0x610E0A0810C1ULL, states[1]);
}

static void test_recovery_finds_key_and_second_hop_filters(void)
{
    const SubGhzHitag2HellRequest req = known_request();
    SubGhzHitag2HellResult result;
    TEST_ASSERT_TRUE(subghz_hitag2_hell_run_range(&job, &req, 1,
                                                  218508, 218510, &result));
    TEST_ASSERT_EQUAL_HEX64(0xA5E42428CA6DULL, result.key);
    TEST_ASSERT_EQUAL_HEX32(req.uid, result.uid);
    TEST_ASSERT_EQUAL_HEX64(0x3D326E0A27A5ULL, result.state);
    TEST_ASSERT_EQUAL_UINT32(218509, result.candidate);
    TEST_ASSERT_EQUAL(SUBGHZ_BRUTEFORCE_JOB_FOUND,
                      atomic_load(&job.status));

    SubGhzHitag2HellRequest requests[2] = {req, req};
    requests[0].uid ^= 1;
    subghz_bruteforce_job_init(&job);
    TEST_ASSERT_TRUE(subghz_hitag2_hell_run_range(&job, requests, 2,
                                                  218508, 218510, &result));
    const SubGhzHitag2HellRequest *matched = &requests[result.request];
    TEST_ASSERT_EQUAL_HEX32(matched->hop,
        subghz_hitag2_hell_authenticator(result.key, result.uid,
                                         matched->cnt, matched->btn));
    TEST_ASSERT_EQUAL_HEX32(matched->hop2,
        subghz_hitag2_hell_authenticator(result.key, result.uid,
                                         matched->cnt2, matched->btn2));

    SubGhzHitag2HellRequest wrong = req;
    wrong.hop2 ^= 1;
    subghz_bruteforce_job_init(&job);
    TEST_ASSERT_FALSE(subghz_hitag2_hell_run_range(&job, &wrong, 1,
                                                   218509, 218510, &result));
    TEST_ASSERT_EQUAL(SUBGHZ_BRUTEFORCE_JOB_NOT_FOUND,
                      atomic_load(&job.status));
}

static void test_recovery_cancellation_is_incremental(void)
{
    const SubGhzHitag2HellRequest req = known_request();
    SubGhzHitag2HellResult result;
    subghz_bruteforce_job_begin(&job, 10);
    subghz_bruteforce_job_cancel(&job);
    TEST_ASSERT_FALSE(subghz_hitag2_hell_run_range(&job, &req, 1,
                                                   0, 10, &result));
    TEST_ASSERT_EQUAL(SUBGHZ_BRUTEFORCE_JOB_CANCELLED,
                      atomic_load(&job.status));
    uint32_t current, total;
    subghz_bruteforce_job_progress_snapshot(&job, &current, &total);
    TEST_ASSERT_EQUAL_UINT32(0, current);
    TEST_ASSERT_EQUAL_UINT32(10, total);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_cipher_and_kernel_match_reference_vectors);
    RUN_TEST(test_recovery_finds_key_and_second_hop_filters);
    RUN_TEST(test_recovery_cancellation_is_incremental);
    return UNITY_END();
}
