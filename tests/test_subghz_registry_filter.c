/* See COPYING.txt for license details. */

/*
 * test_subghz_registry_filter.c
 *
 * Regression tests for the Sub-GHz registry filtering helpers
 * (subghz_protocol_mod_mask_for_registry / subghz_protocol_freq_mask_for_registry).
 *
 * These tests verify that the Config scene can restrict frequency and
 * modulation choices to combinations that are actually supported by the
 * active protocol scope (Proto Pirate subset, full registry, or none).
 */

#include "unity.h"
#include "subghz_protocol_registry.h"
#include "subghz_freq_presets.h"
#include "subghz_modem_profile.h"

void setUp(void) {}
void tearDown(void) {}

/* ================================================================
 * Full registry mask helpers
 * ================================================================ */

void test_full_registry_includes_am_and_fm_modulations(void)
{
    uint32_t mask = subghz_protocol_mod_mask_for_registry(
        subghz_protocol_registry, subghz_protocol_registry_count);
    TEST_ASSERT_BITS_HIGH_MESSAGE((1u << 0) | (1u << 1), mask,
        "Full registry must include AM270/AM650 (OOK)");
    TEST_ASSERT_BITS_HIGH_MESSAGE((1u << 2) | (1u << 3) | (1u << 4) |
                                  (1u << 5) | (1u << 6), mask,
        "Full registry must include every FSK/GFSK/MSK profile");
    TEST_ASSERT_BITS_HIGH((1u << SUBGHZ_MOD_PRESET_FORD_FM24K) |
                          (1u << SUBGHZ_MOD_PRESET_HONDA_FM), mask);
}

void test_full_registry_am_frequency_mask_includes_300_315_433_868(void)
{
    /* Use AM650 (index 1) for the frequency mask check. */
    SubGhzFreqMask mask = subghz_protocol_freq_mask_for_registry(
        subghz_protocol_registry, subghz_protocol_registry_count, 1);
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(mask, SUBGHZ_FREQ_DEFAULT_IDX),
        "Full-registry AM mask must include 433.92 MHz");

    int16_t idx_300 = subghz_freq_preset_find_hz(300000000UL);
    int16_t idx_315 = subghz_freq_preset_find_hz(315000000UL);
    int16_t idx_868 = subghz_freq_preset_find_hz(868350000UL);
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, idx_300, "300 MHz preset missing");
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, idx_315, "315 MHz preset missing");
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, idx_868, "868.35 MHz preset missing");

    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(mask, (uint8_t)idx_300),
        "Full-registry AM mask must include 300 MHz");
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(mask, (uint8_t)idx_315),
        "Full-registry AM mask must include 315 MHz in the 300 MHz preset section");
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(mask, (uint8_t)idx_868),
        "Full-registry AM mask must include 868.35 MHz");

    /* Custom is always allowed when modulation is supported. */
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(mask, SUBGHZ_FREQ_PRESET_CUSTOM),
        "Frequency mask must include Custom");
}

void test_full_registry_fm_frequency_mask_includes_315_and_433(void)
{
    /* Kia V6 supports FM at 315/433 MHz; other FM protocols include 433 MHz. */
    SubGhzFreqMask mask = subghz_protocol_freq_mask_for_registry(
        subghz_protocol_registry, subghz_protocol_registry_count, 2);
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(mask, SUBGHZ_FREQ_DEFAULT_IDX),
        "Full-registry FM mask must include 433.92 MHz");

    int16_t idx_315 = subghz_freq_preset_find_hz(315000000UL);
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, idx_315, "315 MHz preset missing");
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(mask, (uint8_t)idx_315),
        "Full-registry FM mask must include Kia V6's 315 MHz band");
}

void test_frequency_mask_changes_with_modulation(void)
{
    SubGhzFreqMask am_mask = subghz_protocol_freq_mask_for_registry(
        subghz_protocol_registry, subghz_protocol_registry_count, 0);
    SubGhzFreqMask fm_mask = subghz_protocol_freq_mask_for_registry(
        subghz_protocol_registry, subghz_protocol_registry_count, 3);

    int16_t idx_315 = subghz_freq_preset_find_hz(315000000UL);
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, idx_315, "315 MHz preset missing");

    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(am_mask, (uint8_t)idx_315),
        "AM mask must include 315 MHz");
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(fm_mask, (uint8_t)idx_315),
        "FM mask must include Kia V6's 315 MHz band");
}

void test_full_registry_am_mask_preserves_all_presets_in_active_bands(void)
{
    /* Every real preset within an active band's section must remain
     * selectable, not just the one nearest the nominal centre frequency.
     * Magellan (319.5 MHz, 300-350 MHz section) and Somfy Telis
     * (433.42 MHz, 387-468 MHz section) must both stay reachable. */
    SubGhzFreqMask mask = subghz_protocol_freq_mask_for_registry(
        subghz_protocol_registry, subghz_protocol_registry_count, 1);

    int16_t idx_magellan = subghz_freq_preset_find_hz(319500000UL);
    int16_t idx_somfy = subghz_freq_preset_find_hz(433420000UL);
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, idx_magellan, "319.5 MHz preset missing");
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, idx_somfy, "433.42 MHz preset missing");

    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(mask, (uint8_t)idx_magellan),
        "Full-registry AM mask must include Magellan's 319.5 MHz preset");
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(mask, (uint8_t)idx_somfy),
        "Full-registry AM mask must include Somfy Telis' 433.42 MHz preset");
}

void test_proto_pirate_masks_follow_protocol_capabilities(void)
{
    uint32_t mod_mask = subghz_protocol_proto_pirate_mod_mask();
    TEST_ASSERT_BITS_HIGH((1u << 0) | (1u << 1), mod_mask);
    TEST_ASSERT_BITS_HIGH((1u << 2) | (1u << 3) | (1u << 4) |
                          (1u << 5) | (1u << 6), mod_mask);
    TEST_ASSERT_BITS_HIGH((1u << SUBGHZ_MOD_PRESET_FORD_FM24K) |
                          (1u << SUBGHZ_MOD_PRESET_HONDA_FM), mod_mask);

    SubGhzFreqMask am_mask = subghz_protocol_proto_pirate_freq_mask(1);
    SubGhzFreqMask fm_mask = subghz_protocol_proto_pirate_freq_mask(2);
    int16_t idx_315 = subghz_freq_preset_find_hz(315000000UL);
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, idx_315, "315 MHz preset missing");
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(am_mask, (uint8_t)idx_315),
        "ProtoPirate AM mask must include Fiat V2's 315 MHz band");
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(fm_mask, (uint8_t)idx_315),
        "ProtoPirate FM mask must include Kia V6's 315 MHz band");
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(fm_mask, SUBGHZ_FREQ_DEFAULT_IDX),
        "ProtoPirate FM mask must include Renault V1's 433 MHz band");
}

void test_weather_app_mask_keeps_weather_am_and_fsk_but_excludes_vehicle_profiles(void)
{
    uint32_t mask = subghz_protocol_mod_mask_for_app_filter(
        subghz_protocol_registry, subghz_protocol_registry_count,
        SubGhzProtocolFilter_Weather);

    TEST_ASSERT_EQUAL_UINT32((1u << 0) | (1u << 1) |
                             (1u << SUBGHZ_MOD_PRESET_FM476), mask);
    TEST_ASSERT_BITS_LOW((1u << SUBGHZ_MOD_PRESET_FORD_FM24K) |
                         (1u << SUBGHZ_MOD_PRESET_HONDA_FM), mask);
}

void test_tpms_app_mask_uses_only_tpms_protocol_modulations(void)
{
    uint32_t mask = subghz_protocol_mod_mask_for_app_filter(
        subghz_protocol_registry, subghz_protocol_registry_count,
        SubGhzProtocolFilter_TPMS);

    TEST_ASSERT_EQUAL_UINT32((1u << 7) - 1u, mask);
    int16_t index = subghz_protocol_find_by_name("Schrader TPMS");
    TEST_ASSERT_GREATER_OR_EQUAL_INT(0, index);
    TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM,
                          subghz_protocol_get((uint16_t)index)->flags);
}

void test_pager_app_mask_uses_restaurant_protocols(void)
{
    uint32_t mask = subghz_protocol_restaurant_pager_mod_mask(
        subghz_protocol_registry, subghz_protocol_registry_count);
    TEST_ASSERT_EQUAL_UINT32((1u << 0) | (1u << 1), mask);
}

void test_pager_app_mask_selects_only_supported_protocols(void)
{
    const SubGhzProtocolDef protocols[] = {
        { .name = "Princeton", .flags = SubGhzProtocolFlag_AM },
        { .name = "SMC5326", .flags = SubGhzProtocolFlag_FM },
        { .name = "POCSAG", .flags = SubGhzProtocolFlag_FM,
          .filter = SubGhzProtocolFilter_Industrial },
    };

    TEST_ASSERT_EQUAL_UINT32(3u,
        subghz_protocol_restaurant_pager_mod_mask(protocols, 1));
    TEST_ASSERT_EQUAL_UINT32((1u << 7) - 1u,
        subghz_protocol_restaurant_pager_mod_mask(protocols, 3));
    TEST_ASSERT_EQUAL_UINT32(0,
        subghz_protocol_restaurant_pager_mod_mask(&protocols[2], 1));
    TEST_ASSERT_EQUAL_UINT32(0,
        subghz_protocol_restaurant_pager_mod_mask(NULL, 3));
}

void test_fiat_v2_supports_315_mhz_am_without_replay(void)
{
    int16_t index = subghz_protocol_find_by_name("Fiat V2");
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, index, "Fiat V2 missing from registry");
    const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)index);
    TEST_ASSERT_NOT_NULL(proto);

    TEST_ASSERT_BITS_HIGH(SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                          SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                          SubGhzProtocolFlag_Save, proto->flags);
    TEST_ASSERT_BITS_LOW(SubGhzProtocolFlag_Send | SubGhzProtocolFlag_PwmKeyReplay,
                         proto->flags);

    SubGhzFreqMask am_mask = subghz_protocol_freq_mask_for_registry(proto, 1, 1);
    int16_t idx_315 = subghz_freq_preset_find_hz(315000000UL);
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, idx_315, "315 MHz preset missing");
    TEST_ASSERT_TRUE_MESSAGE(subghz_freq_mask_test(am_mask, (uint8_t)idx_315),
        "Fiat V2 AM frequency mask must include 315 MHz");
}

void test_renault_v1_supports_am_and_fm(void)
{
    int16_t index = subghz_protocol_find_by_name("Renault V1");
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, index, "Renault V1 missing from registry");
    const SubGhzProtocolDef *proto = subghz_protocol_get((uint16_t)index);
    TEST_ASSERT_NOT_NULL(proto);

    uint32_t mod_mask = subghz_protocol_mod_mask_for_registry(proto, 1);
    TEST_ASSERT_BITS_HIGH((1u << 0) | (1u << 2), mod_mask);

    const uint32_t band_flags = SubGhzProtocolFlag_315 |
                                SubGhzProtocolFlag_433 |
                                SubGhzProtocolFlag_868;
    TEST_ASSERT_BITS_HIGH(band_flags, proto->flags);

    const int16_t band_indices[] = {
        subghz_freq_preset_find_hz(315000000UL),
        subghz_freq_preset_find_hz(433920000UL),
        subghz_freq_preset_find_hz(868350000UL),
    };
    const uint8_t modulation_indices[] = {1u, 2u};
    for (uint8_t mod = 0; mod < sizeof(modulation_indices) / sizeof(modulation_indices[0]); mod++) {
        SubGhzFreqMask mask = subghz_protocol_freq_mask_for_registry(
            proto, 1, modulation_indices[mod]);
        for (uint8_t band = 0; band < sizeof(band_indices) / sizeof(band_indices[0]); band++) {
            TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(
                0, band_indices[band], "Renault V1 frequency preset missing");
            TEST_ASSERT_TRUE_MESSAGE(
                subghz_freq_mask_test(mask, (uint8_t)band_indices[band]),
                "Renault V1 AM/FM masks must include its supported 315/433/868 MHz bands");
        }
    }
}

/* ================================================================
 * Empty / invalid registry edge cases
 * ================================================================ */

void test_empty_registry_returns_zero_masks(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, subghz_protocol_mod_mask_for_registry(NULL, 0));
    TEST_ASSERT_TRUE(subghz_freq_mask_is_zero(
        subghz_protocol_freq_mask_for_registry(NULL, 0, 0)));
}

void test_invalid_modulation_index_returns_zero_freq_mask(void)
{
    SubGhzFreqMask mask = subghz_protocol_freq_mask_for_registry(
        subghz_protocol_registry, subghz_protocol_registry_count, 255);
    TEST_ASSERT_TRUE(subghz_freq_mask_is_zero(mask));
}

/* ================================================================
 * Main
 * ================================================================ */
int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_full_registry_includes_am_and_fm_modulations);
    RUN_TEST(test_full_registry_am_frequency_mask_includes_300_315_433_868);
    RUN_TEST(test_full_registry_fm_frequency_mask_includes_315_and_433);
    RUN_TEST(test_frequency_mask_changes_with_modulation);
    RUN_TEST(test_full_registry_am_mask_preserves_all_presets_in_active_bands);
    RUN_TEST(test_proto_pirate_masks_follow_protocol_capabilities);
    RUN_TEST(test_weather_app_mask_keeps_weather_am_and_fsk_but_excludes_vehicle_profiles);
    RUN_TEST(test_tpms_app_mask_uses_only_tpms_protocol_modulations);
    RUN_TEST(test_pager_app_mask_uses_restaurant_protocols);
    RUN_TEST(test_pager_app_mask_selects_only_supported_protocols);
    RUN_TEST(test_fiat_v2_supports_315_mhz_am_without_replay);
    RUN_TEST(test_renault_v1_supports_am_and_fm);
    RUN_TEST(test_empty_registry_returns_zero_masks);
    RUN_TEST(test_invalid_modulation_index_returns_zero_freq_mask);

    return UNITY_END();
}
