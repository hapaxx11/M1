#include "unity.h"

#include <stdio.h>
#include <string.h>

#include "m1_sub_ghz.h"
#include "flipper_subghz.h"
#include "subghz_key_encoder.h"
#include "subghz_audi_v3.h"

extern SubGhzKeyParams replay_captured_params;
extern SubGhzKeyExtension replay_captured_extension;
extern uint8_t replay_captured_raw[40];
extern uint8_t replay_captured_repetitions;

void setUp(void)
{
    memset(&replay_captured_params, 0, sizeof(replay_captured_params));
    memset(&replay_captured_extension, 0, sizeof(replay_captured_extension));
    memset(replay_captured_raw, 0, sizeof(replay_captured_raw));
    replay_captured_repetitions = 0;
    remove("/tmp/test_replay_tmp.sgh");
}

void tearDown(void)
{
    remove("/tmp/test_replay_tmp.sgh");
}

static void convert_and_check(const char *path, bool native,
                              const flipper_subghz_key_capture_t *capture,
                              uint64_t expected_key2)
{
    TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, capture));
    TEST_ASSERT_EQUAL_UINT8(0, subghz_replay_flipper_to_tmp(path));
    TEST_ASSERT_TRUE(replay_captured_params.key2_present);
    TEST_ASSERT_EQUAL_HEX64(expected_key2, replay_captured_params.key2);
    FILE *tmp = fopen("/tmp/test_replay_tmp.sgh", "rb");
    TEST_ASSERT_NOT_NULL(tmp);
    if (tmp != NULL) {
        char text[256];
        const size_t count = fread(text, 1, sizeof(text) - 1, tmp);
        text[count] = '\0';
        TEST_ASSERT_NOT_NULL(strstr(text, "Data:"));
        fclose(tmp);
    }
    remove(path);
}

static void test_hitag2_replay_preserves_ks_and_wide_data(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Hitag2", .bit_count = 103,
        .key = 0xA1B2C3D45A9C4D5EULL, .key_2 = 0xE113579BDFULL,
        .key_2_len = 5, .serial = 0xA1B2C3D4, .button = 5,
        .counter = 679, .te = 240,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/replay_hitag2.sgh" : "/tmp/replay_hitag2.sub";
        convert_and_check(path, native, &capture, capture.key_2);
    }
}

static void test_continental_replay_reconstructs_raw_frame(void)
{
    uint8_t raw[14] = {
        0x12, 0x34, 0x56, 0x78, 0x10, 0x30, 0xAB, 0xCD,
        0xEF, 0x9A, 0xBC, 0xDE, 0xF0, 0,
    };
    for (uint8_t i = 0; i < 13u; i++)
        raw[13] ^= raw[i];
    flipper_subghz_key_capture_t capture = {
        .frequency = 313850000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Continental-KR5V2X", .bit_count = 112,
        .key_2_len = 6, .raw_len = 14, .raw_tail = raw,
        .serial = 0x12345678, .button = 3, .counter = 0xCDEF, .te = 100,
    };
    for (uint8_t i = 0; i < 8u; i++)
        capture.key = (capture.key << 8) | raw[i];
    for (uint8_t i = 0; i < 6u; i++)
        capture.key_2 = (capture.key_2 << 8) | raw[i + 8u];
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/replay_continental.sgh" : "/tmp/replay_continental.sub";
        convert_and_check(path, native, &capture, capture.key_2);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, replay_captured_params.extra, 14);
    }
}

static void test_honda_v10_and_mitsubishi_v1_replay_keep_auxiliary_words(void)
{
    const flipper_subghz_key_capture_t honda = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Honda V10", .bit_count = 96,
        .key = 0xA1B2C3F7FEDCBA42ULL, .key_2 = 0x0BADF00D, .key_2_len = 4,
        .serial = 0xA1B2C3, .button = 0x0F, .counter = 0x012345, .te = 104,
    };
    const flipper_subghz_key_capture_t mitsubishi = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Mitsubishi V1", .bit_count = 96,
        .key = 0x1260F206E02E46F6ULL, .key_2 = 0x2F6CABD5F47ULL,
        .key_2_len = 6, .serial = 0x1260F206, .button = 2,
        .counter = 0x391, .te = 200,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *honda_path = native ? "/tmp/replay_honda_v10.sgh" : "/tmp/replay_honda_v10.sub";
        convert_and_check(honda_path, native, &honda, honda.key_2);
        const char *mitsubishi_path = native ? "/tmp/replay_mitsubishi.sgh" : "/tmp/replay_mitsubishi.sub";
        convert_and_check(mitsubishi_path, native, &mitsubishi, mitsubishi.key_2);
    }
}

static void test_audi_v3_replay_preserves_check_and_credentials(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPreset2FSKDev476Async",
        .protocol = "Audi V3", .bit_count = 96,
        .key = 0x2A3CA50F965AC300ULL,
        .key_2 = SUBGHZ_AUDI_V3_BCM2_FLAG | 0x0000010005D3ULL,
        .key_2_len = 5, .button = 0x2A, .counter = 0x0005, .te = 383,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/replay_audi.sgh" : "/tmp/replay_audi.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        FILE *file = fopen(path, "ab");
        TEST_ASSERT_NOT_NULL(file);
        fprintf(file,
            "Audi Key: 00 11 22 33 44 55 66 77 88 99 AA BB CC DD EE FF\n"
            "Audi Car: 01 23 45 67\nAudi Key ID: 89 AB CD EF\n");
        fclose(file);
        TEST_ASSERT_EQUAL_UINT8(0, subghz_replay_flipper_to_tmp(path));
        TEST_ASSERT_TRUE(replay_captured_params.key2_present);
        TEST_ASSERT_EQUAL_HEX64(capture.key_2, replay_captured_params.key2);
        TEST_ASSERT_TRUE(replay_captured_params.audi_key_present);
        TEST_ASSERT_TRUE(replay_captured_params.audi_car_value_present);
        TEST_ASSERT_TRUE(replay_captured_params.audi_key_id_present);
        TEST_ASSERT_EQUAL_HEX32(0x01234567, replay_captured_params.audi_car_value);
        TEST_ASSERT_EQUAL_HEX32(0x89ABCDEF, replay_captured_params.audi_key_id);
        const uint8_t key[16] = {
            0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
            0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF,
        };
        TEST_ASSERT_EQUAL_UINT8_ARRAY(key, replay_captured_params.audi_key, 16);
        remove(path);
    }
}

static void test_elero_replay_preserves_complete_raw_frame(void)
{
    uint8_t raw[29];
    for (uint8_t i = 0; i < sizeof(raw); i++)
        raw[i] = (uint8_t)(i + 1u);
    flipper_subghz_key_capture_t capture = {
        .frequency = 869400000, .preset = "FuriHalSubGhzPresetMSK99_97KbAsync",
        .protocol = "Elero", .bit_count = sizeof(raw) * 8u,
        .key_2_len = 8, .serial = 0x654321, .button = 0x40,
        .counter = 9, .te = 13, .raw_len = sizeof(raw), .raw_tail = raw,
    };
    for (uint8_t i = 0; i < 8u; i++) {
        capture.key = (capture.key << 8) | raw[i];
        capture.key_2 = (capture.key_2 << 8) | raw[sizeof(raw) - 8u + i];
    }
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/replay_elero.sgh" : "/tmp/replay_elero.sub";
        convert_and_check(path, native, &capture, capture.key_2);
        TEST_ASSERT_NOT_NULL(replay_captured_params.extension);
        TEST_ASSERT_EQUAL_UINT8(sizeof(raw), replay_captured_extension.raw_len);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, replay_captured_raw, sizeof(raw));
    }
}

static void test_repeat_field_controls_generic_replay(void)
{
    const flipper_subghz_key_capture_t capture = {
        .frequency = 433920000, .preset = "FuriHalSubGhzPresetOok650Async",
        .protocol = "Princeton", .bit_count = 24, .key = 0x74BADE, .te = 403,
    };
    for (uint8_t native = 0; native < 2u; native++) {
        const char *path = native ? "/tmp/replay_repeat.sgh" : "/tmp/replay_repeat.sub";
        TEST_ASSERT_TRUE(flipper_subghz_save_key_capture(path, native, &capture));
        FILE *file = fopen(path, "ab");
        TEST_ASSERT_NOT_NULL(file);
        fprintf(file, "Repeat: 7\n");
        fclose(file);
        TEST_ASSERT_EQUAL_UINT8(0, subghz_replay_flipper_to_tmp(path));
        TEST_ASSERT_EQUAL_UINT32(7, replay_captured_params.repeat);
        TEST_ASSERT_EQUAL_UINT8(7, replay_captured_repetitions);
        TEST_ASSERT_EQUAL_UINT8(0, subghz_replay_flipper_to_tmp_repeat(path, 2));
        TEST_ASSERT_EQUAL_UINT32(2, replay_captured_params.repeat);
        TEST_ASSERT_EQUAL_UINT8(2, replay_captured_repetitions);
        remove(path);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_hitag2_replay_preserves_ks_and_wide_data);
    RUN_TEST(test_continental_replay_reconstructs_raw_frame);
    RUN_TEST(test_honda_v10_and_mitsubishi_v1_replay_keep_auxiliary_words);
    RUN_TEST(test_audi_v3_replay_preserves_check_and_credentials);
    RUN_TEST(test_elero_replay_preserves_complete_raw_frame);
    RUN_TEST(test_repeat_field_controls_generic_replay);
    return UNITY_END();
}
