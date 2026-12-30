/* See COPYING.txt for license details. */

/*
 * test_ir_ux_polish.c
 *
 * Source-level regression checks for IR UX polish:
 *   1. Quick-remote forces M1_ORIENT_REMOTE (portrait) on entry; restores on exit.
 *   2. Long-press LEFT/RIGHT handlers removed (replaced by OK long-press menu).
 *   3. Dashboard "Remote Mode" / "Toggle Remote Mode" item removed.
 *   4. Brute-force error path uses async dismiss instead of vTaskDelay.
 */

#include "unity.h"

#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#ifndef M1_ROOT
#error "M1_ROOT must be defined by CMake"
#endif

void setUp(void) {}
void tearDown(void) {}

static char *read_file(const char *relpath)
{
    char path[512];
    FILE *fp;
    long size;
    char *buf;

    snprintf(path, sizeof(path), "%s/%s", M1_ROOT, relpath);
    fp = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(fp, path);

    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_END));
    size = ftell(fp);
    TEST_ASSERT_GREATER_THAN_INT(0, size);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_SET));

    buf = (char *)malloc((size_t)size + 1U);
    TEST_ASSERT_NOT_NULL(buf);
    TEST_ASSERT_EQUAL_size_t((size_t)size, fread(buf, 1U, (size_t)size, fp));
    buf[size] = '\0';
    fclose(fp);
    return buf;
}

static void assert_contains(const char *content, const char *needle)
{
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(content, needle), needle);
}

static void assert_absent(const char *content, const char *needle)
{
    TEST_ASSERT_NULL_MESSAGE(strstr(content, needle), needle);
}

/* ------------------------------------------------------------------ */
/* Quick-remote: portrait orientation forced (IR must face forward)    */
/* ------------------------------------------------------------------ */

void test_quick_remote_forced_orientation_and_restore(void)
{
    char *c = read_file("m1_csrc/m1_ir_quick_remote.c");
    /* Must force portrait orientation on entry */
    assert_contains(c, "settings_apply_orientation(M1_ORIENT_REMOTE)");
    /* Must save and restore the caller's orientation */
    assert_contains(c, "saved_orient");
    assert_contains(c, "settings_apply_orientation(saved_orient)");
    /* Must include m1_settings.h for settings_apply_orientation() */
    assert_contains(c, "m1_settings.h");
    free(c);
}

/* ------------------------------------------------------------------ */
/* Long-press LEFT/RIGHT removed from quick-remote                     */
/* ------------------------------------------------------------------ */

void test_quick_remote_no_long_press_left_right(void)
{
    char *c = read_file("m1_csrc/m1_ir_quick_remote.c");
    /* Old long-press hints should be gone */
    assert_absent(c, "H<:Scan");
    assert_absent(c, "H>:File");
    /* Portrait-safe rounded short-press and hold actions */
    assert_absent(c, "OK:Send");
    assert_absent(c, "Hold:Menu");
    assert_contains(c, "draw_grid_bottom_bar");
    assert_contains(c, "i == 0 ? \"Send\" : \"Hold\"");
    free(c);
}

/* ------------------------------------------------------------------ */
/* Long-press OK popup menu present                                    */
/* ------------------------------------------------------------------ */

void test_quick_remote_has_ok_long_press_menu(void)
{
    char *c = read_file("m1_csrc/m1_ir_quick_remote.c");
    assert_contains(c, "ir_grid_action_menu");
    assert_contains(c, "IR_GRID_ACT_SCAN");
    assert_contains(c, "IR_GRID_ACT_CHANGE");
    assert_contains(c, "BUTTON_EVENT_LCLICK");
    assert_contains(c, "Power Scan");
    assert_contains(c, "Change Device");
    free(c);
}

/* ------------------------------------------------------------------ */
/* Dashboard: "Remote Mode" toggle removed                             */
/* ------------------------------------------------------------------ */

void test_dashboard_no_remote_mode_toggle(void)
{
    char *c = read_file("m1_csrc/m1_ir_universal.c");
    /* The literal "Remote Mode" string used as a dashboard menu item is gone */
    assert_absent(c, "\"Remote Mode\"");
    assert_absent(c, "\"Normal Mode\"");
    assert_contains(c, "DASHBOARD_ITEM_COUNT  15");
    free(c);
}

void test_dashboard_no_orientation_save_restore(void)
{
    char *c = read_file("m1_csrc/m1_ir_universal.c");
    /* dashboard_screen() no longer saves/restores orientation */
    assert_absent(c, "saved_orient");
    assert_absent(c, "browse_saved_orient");
    assert_absent(c, "build_saved_orient");
    free(c);
}

/* ------------------------------------------------------------------ */
/* Brute-force scan: async dismiss instead of vTaskDelay               */
/* ------------------------------------------------------------------ */

void test_brute_force_no_vtaskdelay_error(void)
{
    char *c = read_file("m1_csrc/m1_ir_quick_remote.c");
    /* The old vTaskDelay(pdMS_TO_TICKS(1500)) error dismissal is gone */
    assert_absent(c, "vTaskDelay(pdMS_TO_TICKS(1500))");
    free(c);
}

/* ------------------------------------------------------------------ */
/* Grid: sidebar layout replaces off-screen title bar                  */
/* ------------------------------------------------------------------ */

void test_quick_remote_sidebar_layout(void)
{
    char *c = read_file("m1_csrc/m1_ir_quick_remote.c");

    /* New sidebar constant must be defined */
    assert_contains(c, "GRID_SIDEBAR_W");

    /* Old top-title-bar constant must be gone */
    assert_absent(c, "GRID_TOP_Y");

    /* short_label field present in struct and layouts */
    assert_contains(c, "short_label");

    /* Category abbreviations for each layout entry */
    assert_contains(c, "\"TV\"");
    assert_contains(c, "\"AC\"");
    assert_contains(c, "\"AUD\"");
    assert_contains(c, "\"PRJ\"");
    assert_contains(c, "\"FAN\"");
    assert_contains(c, "\"LED\"");

    /* Old truncated device-name title-bar rendering is gone */
    assert_absent(c, "GRID_TOP_Y - 1");

    free(c);
}

/* ------------------------------------------------------------------ */
/* Grid: unsigned-wrap centering guard present                         */
/* ------------------------------------------------------------------ */

void test_grid_label_no_unsigned_wrap_centering(void)
{
    char *c = read_file("m1_csrc/m1_ir_quick_remote.c");
    /* The tw >= cell_w guard must be present so centering never wraps */
    assert_contains(c, "tw >= (u8g2_uint_t)cell_w");
    /* Left-align branch must assign x + 1u (not centred) */
    assert_contains(c, "x + 1u");
    /* Centering formula must only run when tw < cell_w */
    assert_contains(c, "(cell_w - tw) / 2u");
    free(c);
}

void test_learn_result_right_send_reuses_tx_lifecycle(void)
{
    char *c = read_file("m1_csrc/m1_infrared.c");
    assert_contains(c, "ok_circle_8x8, \"Save\", arrowright_8x8, \"Send\"");
    char *right = strstr(c, "this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK");
    char *deinit = right ? strstr(right, "infrared_decode_sys_deinit();") : NULL;
    char *send = right ? strstr(right, "infrared_send_parsed_signal(&irmp_loopback_data);") : NULL;
    char *reinit = right ? strstr(right, "infrared_decode_sys_init();") : NULL;
    char *result = right ? strstr(right, "infrared_show_captured(") : NULL;
    bool valid = right && deinit && send && reinit && result &&
                 deinit < send && send < reinit && reinit < result;
    free(c);
    TEST_ASSERT_TRUE(valid);
}

void test_main_learn_raw_capture_save_and_send(void)
{
    char *c = read_file("m1_csrc/m1_infrared.c");
    assert_contains(c, "flipper_ir_raw_feed_init(&raw_feed");
    assert_contains(c, "flipper_ir_raw_feed_finish(&raw_feed)");
    assert_contains(c, "new_remote_learned = 2");
    assert_contains(c, "infrared_send_raw_signal(&raw_feed.sig)");
    assert_contains(c, "new_remote_learned == 2 ? &raw_feed.sig : NULL");
    free(c);
}

void test_custom_button_move_has_destination_picker(void)
{
    char *c = read_file("m1_csrc/m1_ir_custom.c");
    assert_contains(c, "\"Send\", \"Rename\", \"Move\", \"Delete\"");
    assert_contains(c, "ir_cust_navigate(\"Move to\"");
    assert_contains(c, "flipper_ir_move_signal(remote_path, button_idx, target)");
    assert_contains(c, "btn_names, btn_count");
    free(c);
}

void test_ir_action_menus_share_navigation(void)
{
    char *universal = read_file("m1_csrc/m1_ir_universal.c");
    char *quick = read_file("m1_csrc/m1_ir_quick_remote.c");
    assert_contains(universal, "uint8_t ir_universal_menu_pick(");
    assert_contains(universal, "short_name, ir_action_labels, IR_ACTION_COUNT, 0");
    assert_contains(quick, "ir_universal_menu_pick(\"Options\", menu_items, count, 0)");
    assert_absent(quick, "draw_grid_action_menu");
    free(quick);
    free(universal);
}

void test_quick_remote_uses_shared_file_picker(void)
{
    char *c = read_file("m1_csrc/m1_ir_quick_remote.c");
    assert_contains(c, "return ir_universal_pick_file(start_dir, 2, out_path, path_len);");
    assert_absent(c, "f_opendir");
    free(c);
}

void test_ir_momentum_quick_categories_are_wired(void)
{
    char *dashboard = read_file("m1_csrc/m1_ir_universal.c");
    assert_contains(dashboard, "\"Blu-ray/DVD\"");
    assert_contains(dashboard, "\"Digital Sign\"");
    assert_contains(dashboard, "case 6: /* Blu-ray/DVD */");
    assert_contains(dashboard, "case 7: /* Monitor */");
    assert_contains(dashboard, "case 8: /* Digital Sign */");
    assert_contains(dashboard, "case 9: /* Browse IRDB */");
    assert_contains(dashboard, "case 14: /* Recent */");
    free(dashboard);

    char *quick = read_file("m1_csrc/m1_ir_quick_remote.c");
    assert_contains(quick, "IR_CAT_BLURAY");
    assert_contains(quick, "IR_CAT_MONITOR");
    assert_contains(quick, "IR_CAT_DIGITAL_SIGN");
    assert_contains(quick, "Universal_Bluray.ir");
    assert_contains(quick, "Universal_Momentum.ir");
    assert_contains(quick, "Universal_Digital_Sign.ir");
    assert_contains(quick, "\"Fast_ba\"");
    assert_contains(quick, "\"Subtitle\"");
    free(quick);
}

void test_saved_and_custom_ir_hold_to_repeat(void)
{
    char *universal = read_file("m1_csrc/m1_ir_universal.c");
    assert_contains(universal, "infrared_tx_ok_held()");
    assert_contains(universal, "bool transmitting");
    free(universal);

    char *custom = read_file("m1_csrc/m1_ir_custom.c");
    assert_contains(custom, "infrared_signal_start(sig)");
    assert_contains(custom, "infrared_tx_ok_held()");
    free(custom);

    char *ir = read_file("m1_csrc/m1_infrared.c");
    assert_contains(ir, "bool infrared_signal_start(const flipper_ir_signal_t *signal)");
    assert_contains(ir, "data.flags = signal->parsed.flags");
    assert_contains(ir, "m1_rpc_ok_held");
    free(ir);
}

void test_ir_debug_rx_reuses_capture_lifecycle(void)
{
    char *c = read_file("m1_csrc/m1_infrared.c");
    assert_contains(c, "void infrared_debug_rx(void)");
    assert_contains(c, "m1_wdt_reset();");
    assert_contains(c, "static void infrared_receive(bool debug)");
    assert_contains(c, "infrared_show_captured(raw_feed.sig.raw.sample_count, debug);");
    assert_contains(c, "if (debug && new_remote_learned)");
    assert_contains(c, "IRMP_FLAG_REPETITION");
    free(c);

    char *scene = read_file("m1_csrc/m1_infrared_scene.c");
    assert_contains(scene, "\"Debug RX\"");
    assert_contains(scene, "infrared_debug_rx();");
    free(scene);
}

void test_ir_rpc_lifecycle_and_dispatch_are_wired(void)
{
    char *rpc = read_file("m1_csrc/m1_rpc.c");
    assert_contains(rpc, "case RPC_CMD_IR_LOAD_FILE:");
    assert_contains(rpc, "case RPC_CMD_IR_BUTTON_PRESS:");
    assert_contains(rpc, "case RPC_CMD_IR_BUTTON_RELEASE:");
    assert_contains(rpc, "case RPC_CMD_IR_BUTTON_PRESS_RELEASE:");
    assert_contains(rpc, "rpc_handle_ir(&frame)");
    assert_contains(rpc, "ir_rpc_poll()");
    assert_contains(rpc, "ir_rpc_cleanup()");
    assert_contains(rpc, "m1_rpc_ok_held = true");
    assert_contains(rpc, "m1_rpc_ok_held = false");
    free(rpc);

    char *ir = read_file("m1_csrc/m1_infrared.c");
    assert_contains(ir, "flipper_ir_find_signal");
    assert_contains(ir, "infrared_raw_start");
    assert_contains(ir, "infrared_parsed_start");
    assert_contains(ir, "if (s_ir_rpc_once)");
    assert_contains(ir, "ir_ota_data_tx_active = FALSE");
    assert_contains(ir, "s_ir_rpc_sending = false");
    free(ir);
}

/* ------------------------------------------------------------------ */
/* Unity entry point                                                   */
/* ------------------------------------------------------------------ */

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_quick_remote_forced_orientation_and_restore);
    RUN_TEST(test_quick_remote_no_long_press_left_right);
    RUN_TEST(test_quick_remote_has_ok_long_press_menu);
    RUN_TEST(test_dashboard_no_remote_mode_toggle);
    RUN_TEST(test_dashboard_no_orientation_save_restore);
    RUN_TEST(test_brute_force_no_vtaskdelay_error);
    RUN_TEST(test_quick_remote_sidebar_layout);
    RUN_TEST(test_grid_label_no_unsigned_wrap_centering);
    RUN_TEST(test_learn_result_right_send_reuses_tx_lifecycle);
    RUN_TEST(test_main_learn_raw_capture_save_and_send);
    RUN_TEST(test_custom_button_move_has_destination_picker);
    RUN_TEST(test_quick_remote_uses_shared_file_picker);
    RUN_TEST(test_ir_action_menus_share_navigation);
    RUN_TEST(test_ir_debug_rx_reuses_capture_lifecycle);
    RUN_TEST(test_ir_rpc_lifecycle_and_dispatch_are_wired);
    RUN_TEST(test_saved_and_custom_ir_hold_to_repeat);
    RUN_TEST(test_ir_momentum_quick_categories_are_wired);
    return UNITY_END();
}
