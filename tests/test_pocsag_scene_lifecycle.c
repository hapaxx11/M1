/* See COPYING.txt for license details. */

#include "unity.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M1_ROOT
#error "M1_ROOT must be defined by CMake"
#endif

void setUp(void) {}
void tearDown(void) {}

void test_pocsag_pulse_drain_is_bounded(void)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/m1_csrc/m1_subghz_scene.c", M1_ROOT);
    FILE *fp = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(fp, path);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_END));
    long size = ftell(fp);
    TEST_ASSERT_GREATER_THAN_INT(0, size);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_SET));
    char content[32768];
    TEST_ASSERT_LESS_THAN_INT(sizeof(content), size);
    TEST_ASSERT_EQUAL_size_t((size_t)size, fread(content, 1U, (size_t)size, fp));
    content[size] = '\0';
    fclose(fp);

    const char *scene = strstr(content, "if (subghz_scene_current(&app) == SubGhzScenePocsag)");
    TEST_ASSERT_NOT_NULL(scene);
    TEST_ASSERT_NOT_NULL(strstr(content, "SUBGHZ_POCSAG_PULSE_BATCH_LIMIT 64U"));
    TEST_ASSERT_NOT_NULL(strstr(scene, "for (uint16_t pulse_count = 0;"));
    TEST_ASSERT_NOT_NULL(strstr(scene,
        "pulse_count < SUBGHZ_POCSAG_PULSE_BATCH_LIMIT"));
    TEST_ASSERT_NOT_NULL(strstr(scene,
        "if (pulse_count >= SUBGHZ_POCSAG_PULSE_BATCH_LIMIT)"));
    TEST_ASSERT_NOT_NULL(strstr(scene, "vTaskDelay(pdMS_TO_TICKS(1U));"));
    TEST_ASSERT_NULL(strstr(scene, "} while (true);"));
}

void test_recording_stop_drains_and_allocation_failure_cleans_up(void)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/m1_csrc/m1_sub_ghz.c", M1_ROOT);
    FILE *fp = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(fp, path);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_END));
    long size = ftell(fp);
    TEST_ASSERT_GREATER_THAN_INT(0, size);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_SET));
    char content[300000];
    TEST_ASSERT_LESS_THAN_INT(sizeof(content), size);
    TEST_ASSERT_EQUAL_size_t((size_t)size, fread(content, 1U, (size_t)size, fp));
    content[size] = '\0';
    fclose(fp);

    const char *flush = strstr(content, "uint32_t sub_ghz_raw_recording_flush_ext(void)");
    TEST_ASSERT_NOT_NULL(flush);
    TEST_ASSERT_NOT_NULL(strstr(flush, "if (sub_ghz_rx_raw_save(false, false) != 0U)"));
    TEST_ASSERT_NOT_NULL(strstr(flush, "return 0U;"));

    const char *stop = strstr(content, "void sub_ghz_raw_recording_stop_ext(void)");
    TEST_ASSERT_NOT_NULL(stop);
    TEST_ASSERT_NOT_NULL(strstr(stop, "while (sub_ghz_raw_recording_flush_ext() > 0U)"));
    TEST_ASSERT_NOT_NULL(strstr(stop, "sub_ghz_rx_raw_save(false, true) != 0U"));
    TEST_ASSERT_NOT_NULL(strstr(stop, "m1_sdm_task_stop();"));
    TEST_ASSERT_NOT_NULL(strstr(stop, "m1_sdm_task_deinit();"));
}

void test_pager_scene_honors_protocol_group_exclusion(void)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/m1_csrc/m1_subghz_scene_pocsag.c", M1_ROOT);
    FILE *fp = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(fp, path);
    char content[32768];
    size_t size = fread(content, 1U, sizeof(content) - 1U, fp);
    fclose(fp);
    content[size] = '\0';

    const char *callback = strstr(content, "static void pager_scene_message");
    TEST_ASSERT_NOT_NULL(callback);
    const char *gate = strstr(callback, "subghz_ignore_group_get(SubGhzIgnoreGroupPagers)");
    TEST_ASSERT_NOT_NULL(gate);
    TEST_ASSERT_NOT_NULL(strstr(gate, "return;"));
    const char *history = strstr(callback, "pocsag_history_add");
    TEST_ASSERT_NOT_NULL(history);
    TEST_ASSERT_TRUE(gate < history);
}

void test_pager_actions_prefill_from_latest_received_page(void)
{
    char actions_path[512];
    char receiver_path[512];
    snprintf(actions_path, sizeof(actions_path), "%s/m1_csrc/m1_subghz_scene_pocsag_actions.c", M1_ROOT);
    snprintf(receiver_path, sizeof(receiver_path), "%s/m1_csrc/m1_subghz_scene_pocsag.c", M1_ROOT);
    FILE *actions_file = fopen(actions_path, "rb");
    FILE *receiver_file = fopen(receiver_path, "rb");
    TEST_ASSERT_NOT_NULL(actions_file);
    TEST_ASSERT_NOT_NULL(receiver_file);
    char actions[8192];
    char receiver[32768];
    size_t actions_size = fread(actions, 1U, sizeof(actions) - 1U, actions_file);
    size_t receiver_size = fread(receiver, 1U, sizeof(receiver) - 1U, receiver_file);
    fclose(actions_file);
    fclose(receiver_file);
    actions[actions_size] = '\0';
    receiver[receiver_size] = '\0';

    TEST_ASSERT_NOT_NULL(strstr(actions, "default_tx_from_history(app);"));
    TEST_ASSERT_NOT_NULL(strstr(actions, "pocsag_history_get(&state->history, 0U)"));
    TEST_ASSERT_NOT_NULL(strstr(actions, "pager_tx_config_from_message(&state->tx_config, message)"));
    TEST_ASSERT_NOT_NULL(strstr(actions, "pocsag_pager_channel_find_hz(message->frequency_hz)"));
    TEST_ASSERT_NOT_NULL(strstr(receiver, "tx_config_customized = false;"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_pocsag_pulse_drain_is_bounded);
    RUN_TEST(test_pager_actions_prefill_from_latest_received_page);
    RUN_TEST(test_pager_scene_honors_protocol_group_exclusion);
    RUN_TEST(test_recording_stop_drains_and_allocation_failure_cleans_up);
    return UNITY_END();
}
