/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_pager_modem_profile.h"
#include <stdbool.h>
#include <string.h>

void setUp(void) { }
void tearDown(void) { }

static uint32_t profile_fnv1a(const SubGhzModemProfile *profile)
{
    uint32_t hash = 0x811C9DC5UL;
    for (uint16_t i = 0; i < profile->commands_size; i++)
        hash = (hash ^ profile->commands[i]) * 0x01000193UL;
    return hash;
}

void test_pager_profiles_match_wds_inputs_and_streams(void)
{
    static const char *labels[] = {
        "FM95", "POCSAG", "POCSAG-W", "FLEX", "FLEX4-3200", "FLEX4-6400", "PAGER-TX",
        "F-SYNC", "FLEX4-TX32", "FLEX4-TX64"
    };
    static const uint32_t deviations[] = {
        9521, 31738, 31738, 31738, 25391, 25391, 17456, 25391, 25391, 25391
    };
    static const uint32_t rates[] = {
        4798, 2400, 2400, 4798, 3200, 6400, 38400, 1600, 3200, 6400
    };
    static const uint32_t bandwidths[] = {
        270833, 58036, 116071, 58036, 58036, 58036, 58036, 58036, 58036, 58036
    };
    static const uint8_t types[] = { 2, 2, 2, 2, 4, 4, 2, 2, 4, 4 };
    static const uint32_t hashes[] = {
        0xF6542E68UL, 0x11A4C9A1UL, 0x9682E071UL, 0x89AE3E74UL,
        0xA1EB6BE4UL, 0x090972AEUL, 0x5BCDA8CAUL, 0xA4FBCD7FUL,
        0xE4EC707CUL, 0xB8F04F86UL
    };

    TEST_ASSERT_EQUAL_UINT8(10, SUBGHZ_PAGER_MODEM_COUNT);
    for (uint8_t i = 0; i < SUBGHZ_PAGER_MODEM_COUNT; i++)
    {
        const SubGhzModemProfile *profile = subghz_pager_modem_profile_get(i);
        TEST_ASSERT_NOT_NULL(profile);
        TEST_ASSERT_EQUAL_STRING(labels[i], profile->label);
        TEST_ASSERT_NOT_NULL(subghz_pager_modem_profile_short_label(profile));
        TEST_ASSERT_LESS_THAN_INT(9,
            strlen(subghz_pager_modem_profile_short_label(profile)));
        TEST_ASSERT_EQUAL_UINT32(deviations[i], profile->deviation_hz);
        TEST_ASSERT_EQUAL_UINT32(rates[i], profile->data_rate_sps);
        TEST_ASSERT_EQUAL_UINT32(bandwidths[i], profile->rx_bandwidth_hz);
        TEST_ASSERT_EQUAL_UINT8(types[i], profile->si446x_mod_type);
        TEST_ASSERT_EQUAL_UINT16(180, profile->commands_size);
        TEST_ASSERT_EQUAL_HEX32(hashes[i], profile_fnv1a(profile));

        uint16_t offset = 0;
        uint8_t blocks = 0;
        bool found_raw = false;
        while (offset < profile->commands_size)
        {
            const uint8_t *command = &profile->commands[offset];
            TEST_ASSERT_TRUE((uint16_t)(profile->commands_size - offset) >= 4U);
            TEST_ASSERT_EQUAL_HEX8(0x11, command[0]);
            TEST_ASSERT_TRUE(command[2] > 0U && command[2] <= 12U);
            TEST_ASSERT_TRUE((uint16_t)(profile->commands_size - offset) >= command[2] + 4U);
            if (command[1] == 0x20 && command[3] == 0x45)
            {
                found_raw = true;
                TEST_ASSERT_BITS_HIGH(0x80, command[4]);
            }
            offset = (uint16_t)(offset + command[2] + 4U);
            blocks++;
        }
        TEST_ASSERT_EQUAL_UINT16(profile->commands_size, offset);
        TEST_ASSERT_EQUAL_UINT8(16, blocks);
        TEST_ASSERT_TRUE(found_raw);
        TEST_ASSERT_EQUAL_UINT32(rates[i] * 10U,
            ((uint32_t)profile->commands[7] << 16) |
            ((uint32_t)profile->commands[8] << 8) | profile->commands[9]);
    }
}

void test_flex4_profiles_use_synchronous_four_level_demodulation(void)
{
    for (uint8_t i = SUBGHZ_PAGER_MODEM_FLEX4_3200;
         i <= SUBGHZ_PAGER_MODEM_FLEX4_6400; i++)
    {
        const SubGhzModemProfile *profile = subghz_pager_modem_profile_get(i);
        TEST_ASSERT_TRUE(subghz_pager_modem_profile_is_flex4(profile));
        TEST_ASSERT_EQUAL_HEX8(0x04, profile->commands[4]);
    }
    TEST_ASSERT_FALSE(subghz_pager_modem_profile_is_flex4(
        subghz_pager_modem_profile_get(SUBGHZ_PAGER_MODEM_FLEX2)));
    TEST_ASSERT_FALSE(subghz_pager_modem_profile_is_flex4(NULL));
}

void test_invalid_pager_profile_is_rejected(void)
{
    TEST_ASSERT_NULL(subghz_pager_modem_profile_get(SUBGHZ_PAGER_MODEM_COUNT));
    TEST_ASSERT_NULL(subghz_pager_modem_profile_get(255));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_pager_profiles_match_wds_inputs_and_streams);
    RUN_TEST(test_flex4_profiles_use_synchronous_four_level_demodulation);
    RUN_TEST(test_invalid_pager_profile_is_rejected);
    return UNITY_END();
}
