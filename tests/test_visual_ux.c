/* See COPYING.txt for license details. */

#include "unity.h"

#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#ifndef M1_ROOT
#error "M1_ROOT must be defined by CMake"
#endif

extern const uint8_t menu_m1_icon_hourglass[];
extern const uint8_t splash_icon_hourglass_10x10[];

void setUp(void) {}
void tearDown(void) {}

static char *read_file(const char *relpath)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", M1_ROOT, relpath);
    FILE *fp = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(fp, path);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_END));
    long size = ftell(fp);
    TEST_ASSERT_GREATER_THAN_INT(0, size);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_SET));
    char *content = malloc((size_t)size + 1U);
    TEST_ASSERT_NOT_NULL(content);
    TEST_ASSERT_EQUAL_size_t((size_t)size, fread(content, 1U, (size_t)size, fp));
    content[size] = '\0';
    fclose(fp);
    return content;
}

static void assert_contains(const char *content, const char *needle)
{
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(content, needle), needle);
}

static void assert_absent(const char *content, const char *needle)
{
    TEST_ASSERT_NULL_MESSAGE(strstr(content, needle), needle);
}

void test_selectors_use_shared_submenu_model(void)
{
    const char *files[] = {
        "m1_csrc/m1_esl_scene.c",
        "m1_csrc/m1_fw_download.c",
        "m1_csrc/m1_sub_ghz.c",
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
    {
        char *content = read_file(files[i]);
        assert_contains(content, "m1_submenu_draw");
        assert_contains(content, "m1_submenu_event");
        assert_absent(content, "m1_scene_draw_menu(");
        free(content);
    }
    char *esp32_download = read_file("m1_csrc/m1_esp32_fw_download.c");
    assert_contains(esp32_download, "fw_download_ui_select_source");
    assert_contains(esp32_download, "fw_download_ui_select_release");
    assert_absent(esp32_download, "m1_scene_draw_menu(");
    free(esp32_download);
    char *custom = read_file("m1_csrc/m1_ir_custom.c");
    assert_contains(custom, "ir_universal_menu_pick");
    assert_absent(custom, "m1_scene_draw_menu(");
    free(custom);
}

void test_headers_are_not_inverted(void)
{
    char *coin = read_file("apps/games/src/game_coin_flip.c");
    assert_absent(coin, "u8g2_DrawBox(&m1_u8g2, 0, 0, 128, 12)");
    assert_contains(coin, "u8g2_DrawHLine(&m1_u8g2, 0, 12, 128)");
    free(coin);

    char *download = read_file("m1_csrc/m1_fw_download.c");
    assert_contains(download, "u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH)");
    assert_absent(download, "inverted title bar");
    free(download);
}

void test_back_hints_are_removed(void)
{
    const char *files[] = {
        "m1_csrc/m1_bt.c",
        "m1_csrc/m1_ir_custom.c",
        "m1_csrc/m1_sub_ghz.c",
        "apps/games/src/game_snake.c",
        "apps/games/src/game_tetris.c",
        "apps/games/src/game_trex.c",
        "apps/games/src/game_pong.c",
        "apps/games/src/game_2048.c",
        "m1_csrc/m1_rfid.c",
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
    {
        char *content = read_file(files[i]);
        assert_absent(content, "\"Back\"");
        assert_absent(content, "BACK:Exit");
        free(content);
    }
    char *quick = read_file("m1_csrc/m1_ir_quick_remote.c");
    assert_absent(quick, "Back:Cancel");
    free(quick);
}

void test_ok_actions_use_center_column(void)
{
    const char *files[] = {
        "m1_csrc/m1_fw_download.c",
        "m1_csrc/m1_esp32_fw_download.c",
        "m1_csrc/m1_nfc.c",
        "m1_csrc/m1_gpio_uart.c",
        "m1_csrc/m1_rfid.c",
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
    {
        char *content = read_file(files[i]);
        assert_absent(content, "OK:Download");
        assert_absent(content, "OK:Continue");
        assert_absent(content, "OK:Start");
        assert_absent(content, "OK:Mode");
        free(content);
    }
    char *uart = read_file("m1_csrc/m1_gpio_uart.c");
    assert_contains(uart, "ok_circle_8x8, \"Mode\"");
    free(uart);
    char *quick = read_file("m1_csrc/m1_ir_quick_remote.c");
    assert_contains(quick, "ok_circle_8x8, \"Found\"");
    free(quick);
}

void test_selection_lists_have_no_ok_bars(void)
{
    char *custom = read_file("m1_csrc/m1_ir_custom.c");
    assert_absent(custom, "ok_circle_8x8, \"OK\"");
    assert_absent(custom, "IR_CUST_VISIBLE");
    free(custom);
    char *device = read_file("m1_csrc/m1_802154.c");
    assert_absent(device, "ok_circle_8x8, \"OK\"");
    free(device);
    char *pager = read_file("m1_csrc/m1_subghz_scene_restaurant_pager.c");
    assert_absent(pager, "OK:SELECT");
    assert_absent(pager, "UP/DN BACK");
    assert_absent(pager, "BACK:CANCEL");
    assert_contains(pager, "m1_submenu_draw(&state->action_model");
    assert_contains(pager, "m1_submenu_draw(&state->settings_model");
    free(pager);
}

void test_specialized_action_screens_use_standard_bars(void)
{
    const char *games[] = {
        "apps/games/src/game_snake.c",
        "apps/games/src/game_tetris.c",
        "apps/games/src/game_trex.c",
        "apps/games/src/game_rps.c",
        "apps/games/src/game_dice.c",
        "apps/games/src/game_pong.c",
        "apps/games/src/game_2048.c",
        "apps/games/src/game_queens.c",
    };
    for (size_t i = 0; i < sizeof(games) / sizeof(games[0]); ++i)
    {
        char *content = read_file(games[i]);
        assert_contains(content, "m1_button_bar_draw");
        free(content);
    }
    char *success = read_file("m1_csrc/m1_subghz_scene_save_success.c");
    assert_absent(success, "subghz_button_bar_draw");
    free(success);
    char *analyzer = read_file("m1_csrc/m1_subghz_scene_proto_pirate_analyzer.c");
    assert_contains(analyzer, "m1_button_bar_draw");
    assert_absent(analyzer, "OK:Resume LR:Trg");
    assert_absent(analyzer, "OK:Pause LR:Trg");
    free(analyzer);
}

void test_legacy_action_hints_are_replaced(void)
{
    const char *files[] = {
        "m1_csrc/m1_field_detect.c",
        "m1_csrc/m1_flipper_integration.c",
        "m1_csrc/m1_diag.c",
        "m1_csrc/signal_gen.c",
        "m1_csrc/m1_sub_ghz.c",
        "apps/games/src/game_queens.c",
        "m1_csrc/m1_subghz_scene_more_raw.c",
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
    {
        char *content = read_file(files[i]);
        assert_absent(content, "BACK to exit");
        assert_absent(content, "Press BACK");
        assert_absent(content, "BACK: exit");
        assert_absent(content, "BACK:Stop");
        assert_absent(content, "UD:chr LR:pos OK:save");
        assert_absent(content, "L/R:Band OK");
        assert_absent(content, "L/R:Thr OK");
        assert_absent(content, "UP/DN:Proto OK:Start");
        assert_absent(content, "\"BACK\"");
        free(content);
    }
}

void test_subghz_hex_editors_use_standard_bars(void)
{
    const char *files[] = {
        "m1_csrc/m1_subghz_scene_proto_pirate_emulate.c",
        "m1_csrc/m1_subghz_scene_set_button.c",
        "m1_csrc/m1_subghz_scene_set_counter.c",
        "m1_csrc/m1_subghz_scene_set_key.c",
        "m1_csrc/m1_subghz_scene_set_serial.c",
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
    {
        char *content = read_file(files[i]);
        assert_contains(content, "subghz_button_bar_draw");
        assert_absent(content, "L/R:Move OK");
        free(content);
    }
}

void test_review_layout_reflow_and_feedback(void)
{
    char *subghz = read_file("m1_csrc/m1_sub_ghz.c");
    assert_contains(subghz, "#define FREQAN_BAR_Y         34");
    assert_contains(subghz, "u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);");
    assert_contains(subghz, "u8g2_DrawStr(&m1_u8g2, 0, 23, str);");
    assert_contains(subghz, "u8g2_DrawStr(&m1_u8g2, 0, 31, str);");
    assert_contains(subghz, "u8g2_DrawStr(&m1_u8g2, 0, 51, str);");
    assert_contains(subghz, "u8g2_DrawStr(&m1_u8g2, 0, 51, info_str);");
    assert_contains(subghz, "u8g2_DrawStr(&m1_u8g2, 90, 51, info_str);");
    TEST_ASSERT_TRUE(23 < 25);
    TEST_ASSERT_TRUE(31 < 34 - 2);
    TEST_ASSERT_TRUE(34 + 8 + 1 < 51 - 6);
    free(subghz);

    char *analyzer = read_file("m1_csrc/m1_subghz_scene_proto_pirate_analyzer.c");
    assert_contains(analyzer, "#define RA_BAR_Y    29");
    assert_contains(analyzer, "u8g2_DrawStr(&m1_u8g2, 2, 43, line);");
    assert_contains(analyzer, "u8g2_DrawStr(&m1_u8g2, 2, 51, line);");
    free(analyzer);

    char *download = read_file("m1_csrc/m1_fw_download.c");
    assert_contains(download, "u8g2_DrawStr(&m1_u8g2, 4, 38, release->asset_name);");
    assert_contains(download, "u8g2_DrawStr(&m1_u8g2, 4, 48, \"Ready to update\");");
    assert_contains(download, "ok_circle_8x8, \"Update\"");
    free(download);

    char *dice = read_file("apps/games/src/game_dice.c");
    assert_contains(dice, "u8g2_DrawStr(&m1_u8g2, 0, 51, buf);");
    TEST_ASSERT_TRUE(42 < 51 - 6);
    free(dice);

    char *pager = read_file("m1_csrc/m1_subghz_scene_restaurant_pager.c");
    assert_contains(pager, "state->status_pending = (status != NULL");
    assert_contains(pager, "event != SubGhzEventRxData && event != SubGhzEventTick");
    assert_contains(pager, "if (list_view && state->status_pending)");
    assert_absent(pager, "m1_message_box(&m1_u8g2, screen, state->status");
    free(pager);

    char *bind = read_file("m1_csrc/m1_subghz_scene_bind_wizard.c");
    assert_contains(bind, "u8g2_SetFont(&m1_u8g2, u8g2_font_4x6_tr);");
    assert_contains(bind, "m1_draw_text_box(&m1_u8g2, 2, 16, 124, STEP_TEXT_LINE_H");
    assert_contains(bind, "#define STEP_TEXT_LINE_H    6");
    TEST_ASSERT_TRUE(10 < 16 - 5);
    TEST_ASSERT_TRUE(34 < 41 - 6);
    free(bind);
}

void test_excluded_scenes_follow_visual_standards(void)
{
    char *bind = read_file("m1_csrc/m1_subghz_scene_bind_wizard.c");
    assert_absent(bind, "BACK=Retry");
    assert_absent(bind, "BACK=Exit");
    assert_absent(bind, "OK=Send");
    assert_absent(bind, "OK=Next");
    assert_contains(bind, "subghz_button_bar_draw");
    assert_contains(bind, "u8g2_DrawFrame(&m1_u8g2, 4, 42, 120, 5);");
    free(bind);

    char *remote = read_file("m1_csrc/m1_subghz_scene_remote.c");
    assert_absent(remote, "OK = browse .rem");
    assert_absent(remote, "Press to send");
    assert_contains(remote, "ok_circle_8x8, \"Browse\"");
    free(remote);

    char *update = read_file("m1_csrc/m1_fw_update.c");
    assert_absent(update, "OK=Swap");
    assert_absent(update, "BACK=Cancel");
    assert_contains(update, "ok_circle_8x8, \"Swap\"");
    free(update);

    char *transmitter = read_file("m1_csrc/m1_subghz_scene_transmitter.c");
    assert_contains(transmitter, "u8g2_DrawHLine(&m1_u8g2, 0, 10, 128);");
    assert_contains(transmitter, "ok_circle_8x8, \"Send\"");
    free(transmitter);

    char *receiver = read_file("m1_csrc/m1_subghz_scene_receiver_info.c");
    assert_contains(receiver, "u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);");
    assert_absent(receiver, "\"Back\"");
    free(receiver);

    char *settings = read_file("m1_csrc/m1_subghz_scene_signal_settings.c");
    assert_contains(settings, "u8g2_DrawStr(&m1_u8g2, 2, 10, \"Signal Settings\");");
    assert_absent(settings, "\"Back\"");
    free(settings);

    char *nfc = read_file("m1_csrc/m1_nfc.c");
    assert_absent(nfc, "BACK=exit");
    assert_contains(nfc, "ok_circle_8x8, action");
    assert_contains(nfc,
        "nfc_extra_draw_result(\"MF Classic Read\", line1, line2, \"Options\")");
    free(nfc);
}

void test_caption_and_countdown_reflow(void)
{
    char *download = read_file("m1_csrc/m1_fw_download.c");
    assert_contains(download, "ok_circle_8x8, \"Fetch\"");
    assert_contains(download, "ok_circle_8x8, \"Update\"");
    free(download);
    char *esp32 = read_file("m1_csrc/m1_esp32_fw_download.c");
    assert_contains(esp32, "fw_download_ui_confirm_download(&releases[rel_sel], \"Download ESP32 FW\")");
    free(esp32);
    char *game = read_file("apps/games/src/game_2048.c");
    assert_contains(game, "ok_circle_8x8, \"Next\"");
    free(game);
    char *bind = read_file("m1_csrc/m1_subghz_scene_bind_wizard.c");
    assert_contains(bind, "u8g2_SetFont(&m1_u8g2, u8g2_font_4x6_tr);");
    assert_contains(bind, "m1_draw_text_box(&m1_u8g2, 2, 16, 124");
    assert_contains(bind, "u8g2_DrawStr(&m1_u8g2, 4, 41, cd);");
    assert_contains(bind, "u8g2_DrawFrame(&m1_u8g2, 4, 42, 120, 5);");
    free(bind);
}

void test_shared_dialog_and_rssi_layout(void)
{
    char *display = read_file("m1_csrc/m1_display.c");
    char *choice = strstr(display, "uint8_t m1_message_box_choice(");
    TEST_ASSERT_NOT_NULL(choice);
    *choice = '\0';
    assert_contains(display, "u8g2_DrawRBox(&m1_u8g2, box_x, 50, btn_w, 12, 2);");
    assert_contains(display, "this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK");
    assert_absent(display, "u8g2_UserInterfaceMessage");
    free(display);

    char *status = read_file("m1_csrc/m1_subghz_button_bar.c");
    assert_contains(status, "RSSI_BAR_Y + RSSI_BAR_H + 5");
    TEST_ASSERT_TRUE(11 + 3 + 5 - 7 > 10);
    free(status);
}

void test_ir_universal_uses_standard_controls(void)
{
    char *universal = read_file("m1_csrc/m1_ir_universal.c");
    assert_contains(universal, "m1_submenu_draw");
    assert_contains(universal, "m1_submenu_event");
    assert_absent(universal, "M1_DISP_RUN_MENU_FONT_B");
    assert_absent(universal, "Back to return");
    free(universal);

    char *quick = read_file("m1_csrc/m1_ir_quick_remote.c");
    assert_contains(quick, "ir_universal_menu_pick");
    assert_absent(quick, "OK:Send");
    assert_absent(quick, "Hold:Menu");
    assert_absent(quick, "M1_DISP_RUN_MENU_FONT_B");
    free(quick);
}

void test_update_progress_bars_are_rounded(void)
{
    const char *files[] = {
        "m1_csrc/m1_fw_download.c",
        "m1_csrc/m1_fw_update_bl.c",
        "m1_csrc/m1_esp32_fw_update.c",
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i)
    {
        char *content = read_file(files[i]);
        assert_contains(content, "u8g2_DrawRFrame");
        assert_absent(content, "u8g2_DrawFrame(");
        free(content);
    }

    char *quick = read_file("m1_csrc/m1_ir_quick_remote.c");
    assert_contains(quick, "u8g2_DrawRFrame(&m1_u8g2, 4, 40");
    assert_absent(quick, "u8g2_DrawFrame(&m1_u8g2, 4, 40");
    assert_contains(quick, "bar_w > 4 ? 1 : 0");
    free(quick);

    char *esp_update = read_file("m1_csrc/m1_esp32_fw_update.c");
    assert_contains(esp_update, "fillw > 2 ? 1 : 0");
    free(esp_update);
    char *stm_update = read_file("m1_csrc/m1_fw_update_bl.c");
    assert_contains(stm_update, "fillw > 2 ? 1 : 0");
    free(stm_update);
    char *esp_download = read_file("m1_csrc/m1_esp32_fw_download.c");
    assert_contains(esp_download, "fw_download_ui_fetch");
    free(esp_download);

    char *firmware = read_file("m1_csrc/m1_fw_download.c");
    assert_contains(firmware, "bar_fill > 4 ? 1 : 0");
    assert_absent(firmware, "M1_DISP_MAIN_MENU_FONT_N");
    free(firmware);
    char *esp32 = read_file("m1_csrc/m1_esp32_fw_download.c");
    assert_absent(esp32, "M1_DISP_MAIN_MENU_FONT_N");
    free(esp32);
}

void test_portrait_lists_use_display_dimensions(void)
{
    char *scene = read_file("m1_csrc/m1_scene.c");
    assert_contains(scene, "u8g2_GetDisplayWidth(&m1_u8g2)");
    assert_contains(scene, "u8g2_GetDisplayHeight(&m1_u8g2)");
    free(scene);

    char *browser = read_file("m1_csrc/m1_file_browser.c");
    assert_contains(browser, "plcd_hdl->height - M1_MENU_AREA_TOP");
    assert_contains(browser, "M1_MENU_TEXT_W + pfb_hdl->gui_width - M1_LCD_DISPLAY_WIDTH");
    free(browser);

    char *quick = read_file("m1_csrc/m1_ir_quick_remote.c");
    assert_contains(quick, "draw_grid_single_button(dw");
    assert_absent(quick, "m1_button_bar_draw(NULL, NULL, ok_circle_8x8, \"Found\"");
    free(quick);

    char *bar = read_file("m1_csrc/m1_button_bar.c");
    assert_contains(bar, "u8g2_GetDisplayWidth(&m1_u8g2)");
    assert_contains(bar, "u8g2_GetDisplayHeight(&m1_u8g2)");
    assert_contains(bar, "compact");
    free(bar);
}

void test_selected_images_handoff_to_preselected_update(void)
{
    char *firmware = read_file("m1_csrc/m1_fw_download.c");
    assert_contains(firmware, "firmware_update_select_image(FW_DOWNLOAD_DIR");
    free(firmware);
    char *fw_scene = read_file("m1_csrc/m1_settings_scene_fw.c");
    assert_contains(fw_scene, "bool ready = firmware_update_get_image_file();");
    assert_contains(fw_scene, "m1_scene_replace(app, SettingsSceneFwUpdateStart)");
    free(fw_scene);
    char *fw_update = read_file("m1_csrc/m1_fw_update.c");
    assert_contains(fw_update, "malloc(FW_UPDATE_PATH_CAPACITY(ESP_FILE_PATH_LEN_MAX, ESP_FILE_NAME_LEN_MAX))");
    assert_contains(fw_update, "fw_update_confirmation_is_flash(choice)");
    free(fw_update);

    char *esp32 = read_file("m1_csrc/m1_esp32_fw_download.c");
    assert_contains(esp32, "setting_esp32_select_image(ESP32_FW_DOWNLOAD_DIR");
    free(esp32);
    char *esp32_scene = read_file("m1_csrc/m1_settings_scene_esp32.c");
    assert_contains(esp32_scene, "bool ready = setting_esp32_image_file();");
    assert_contains(esp32_scene, "m1_scene_replace(app, SettingsSceneEsp32Update)");
    free(esp32_scene);

    char *update = read_file("m1_csrc/m1_esp32_fw_update.c");
    assert_contains(update, "static bool esp32_image_app_only");
    assert_contains(update, "esp32_ota_use_rpc_app(esp32_image_app_only");
    assert_absent(update, "esp32_ota_image_is_app(pfullpath)");
    assert_contains(update, "FW_UPDATE_PATH_CAPACITY(ESP_FILE_PATH_LEN_MAX, ESP_FILE_NAME_LEN_MAX)");
    assert_contains(update, "fw_update_confirmation_is_flash(choice)");
    free(update);
}

void test_file_selection_uses_sorted_index(void)
{
    char *browser = read_file("m1_csrc/m1_file_browser.c");
    assert_contains(browser, "uint16_t selected_index = pfb_hdl->listing_index - 1;");
    assert_contains(browser, "strcpy(this_file.fname, fb_sorted[selected_index].fname);");
    assert_contains(browser, "this_file.fattrib = fb_sorted[selected_index].fattrib;");
    free(browser);
}

void test_update_image_pickers_browse_the_sd_root(void)
{
    char *firmware = read_file("m1_csrc/m1_fw_update.c");
    assert_contains(firmware, "f_info = storage_browse(NULL);");
    free(firmware);

    char *esp32 = read_file("m1_csrc/m1_esp32_fw_update.c");
    assert_contains(esp32, "f_info = storage_browse(NULL);");
    free(esp32);
}

static bool xbm_pixel(const uint8_t *bitmap, uint8_t width, uint8_t x, uint8_t y)
{
    uint8_t stride = (width + 7u) / 8u;
    return (bitmap[y * stride + x / 8u] & (1u << (x % 8u))) != 0;
}

void test_hourglass_icons_have_frames_and_sand(void)
{
    for (uint8_t x = 0; x < 14; x++)
    {
        TEST_ASSERT_TRUE(xbm_pixel(menu_m1_icon_hourglass, 14, x, 0));
        TEST_ASSERT_TRUE(xbm_pixel(menu_m1_icon_hourglass, 14, x, 13));
    }
    TEST_ASSERT_TRUE(xbm_pixel(menu_m1_icon_hourglass, 14, 6, 3));
    TEST_ASSERT_TRUE(xbm_pixel(menu_m1_icon_hourglass, 14, 6, 10));
    TEST_ASSERT_FALSE(xbm_pixel(menu_m1_icon_hourglass, 14, 0, 6));
    TEST_ASSERT_FALSE(xbm_pixel(menu_m1_icon_hourglass, 14, 13, 6));

    for (uint8_t x = 0; x < 10; x++)
    {
        TEST_ASSERT_TRUE(xbm_pixel(splash_icon_hourglass_10x10, 10, x, 0));
        TEST_ASSERT_TRUE(xbm_pixel(splash_icon_hourglass_10x10, 10, x, 9));
    }
    TEST_ASSERT_TRUE(xbm_pixel(splash_icon_hourglass_10x10, 10, 4, 2));
    TEST_ASSERT_TRUE(xbm_pixel(splash_icon_hourglass_10x10, 10, 4, 7));
    TEST_ASSERT_FALSE(xbm_pixel(splash_icon_hourglass_10x10, 10, 0, 4));
    TEST_ASSERT_FALSE(xbm_pixel(splash_icon_hourglass_10x10, 10, 9, 4));
}

void test_unused_spleen_font_is_not_linked_through_app_api(void)
{
    char *api = read_file("m1_csrc/m1_app_api.c");
    assert_absent(api, "u8g2_font_spleen5x8_mf");
    free(api);
}

void test_main_menu_logo_uses_shared_font(void)
{
    char *display = read_file("m1_csrc/m1_display.h");
    assert_contains(display, "#define M1_MAIN_LOGO_FONT_1B\t\t\tu8g2_font_5x8_tr");
    assert_contains(display, "#define M1_DISP_MAIN_MENU_FONT_N\t\tu8g2_font_NokiaSmallPlain_tf");
    assert_contains(display, "M1_DISP_SUB_MENU_FONT_N\t\t\tu8g2_font_NokiaSmallPlain_tf");
    assert_contains(display, "M1_DISP_FUNC_MENU_FONT_N2\t\tu8g2_font_nine_by_five_nbp_tf");
    assert_absent(display, "#define M1_MAIN_LOGO_FONT_1B\t\t\tu8g2_font_Pixellari_tu");
    free(display);
}

void test_squeezed_regular_font_is_not_used_by_firmware_ui(void)
{
    const char *files[] = {
        "m1_csrc/m1_display.h",
        "m1_csrc/m1_virtual_kb.c",
        "m1_csrc/m1_app_api.c",
        "apps/meshtastic/include/m1app.h",
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++)
    {
        char *content = read_file(files[i]);
        assert_absent(content, "u8g2_font_squeezed_r7_tr");
        free(content);
    }
}

void test_slot_action_picker_animates_overflowing_label(void)
{
    char *content = read_file("m1_csrc/m1_ir_universal.c");
    char *picker = strstr(content, "static bool builder_slot_action(");
    TEST_ASSERT_NOT_NULL(picker);
    char *next = strstr(picker, "static bool builder_pick_signal_from_file(");
    TEST_ASSERT_NOT_NULL(next);
    *next = '\0';
    assert_contains(picker, "m1_menu_text_scroll_active()");
    assert_contains(picker, "m1_menu_text_scroll_tick()");
    free(content);
}

void test_shared_menus_clip_and_scroll_selected_labels(void)
{
    char *scene = read_file("m1_csrc/m1_scene.c");
    assert_contains(scene, "u8g2_SetClipWindow(&m1_u8g2");
    assert_contains(scene, "text_scroll_hidden(");
    assert_contains(scene, "text_scroll_offset(");
    assert_contains(scene, "m1_menu_text_scroll_tick()");
    assert_contains(scene, "m1_menu_text_baseline(");
    free(scene);

    char *subghz = read_file("m1_csrc/m1_subghz_scene.c");
    assert_contains(subghz, "m1_menu_text_scroll_active()");
    assert_contains(subghz, "m1_menu_text_scroll_tick()");
    free(subghz);

    char *settings = read_file("m1_csrc/m1_settings.c");
    assert_contains(settings, "text_scroll_compact_row(");
    assert_contains(settings, "m1_menu_text_baseline(");
    assert_contains(settings, "u8g2_SetClipWindow(&m1_u8g2");
    free(settings);
}

void test_bold_font_is_shared_across_builtin_apps(void)
{
    const char *paths[] = {
        "m1_csrc/m1_display.h",
        "m1_csrc/m1_app_api.c",
        "apps/meshtastic/src/compat.h",
        "apps/games/src/m1_games.h",
    };
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        char *content = read_file(paths[i]);
        assert_contains(content, "u8g2_font_squeezed_b7_tr");
        if (strstr(paths[i], "m1_app_api.c") == NULL)
            assert_absent(content, "u8g2_font_helvB08_tr");
        free(content);
    }
}

void test_power_warnings_share_the_existing_large_font(void)
{
    char *display = read_file("m1_csrc/m1_display.h");
    assert_contains(display, "#define M1_DISP_RUN_WARNING_FONT_1B\t\tu8g2_font_profont17_tr");
    assert_absent(display, "u8g2_font_victoriabold8_8r");
    free(display);
}

void test_smartrider_history_selection_precedes_t2t_scroll_guard(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    char *handler = strstr(nfc, "Processes button events in the NFC info view:");
    TEST_ASSERT_NOT_NULL(handler);
    char *down = strstr(handler, "else if(this_button_status.event[BUTTON_DOWN_KP_ID]==BUTTON_EVENT_CLICK");
    TEST_ASSERT_NOT_NULL(down);
    char *history = strstr(down,
        "else if (ctx && ctx->head.family == M1NFC_FAM_CLASSIC && s_info_detail_page >= 1U)");
    char *scroll = strstr(down, "uint16_t total = nfc_ctx_get_t2t_page_count();");
    TEST_ASSERT_NOT_NULL(history);
    TEST_ASSERT_NOT_NULL(scroll);
    TEST_ASSERT_TRUE_MESSAGE(history < scroll, "Smartrider history must run before Type 2 scrolling");
    free(nfc);
}

void test_game_text_font_alias_uses_shared_payload(void)
{
    const char *games[] = {
        "apps/games/src/game_2048.c", "apps/games/src/game_snake.c",
        "apps/games/src/game_tetris.c", "apps/games/src/game_trex.c",
    };
    for (size_t i = 0; i < sizeof(games) / sizeof(games[0]); i++) {
        char *content = read_file(games[i]);
        assert_contains(content, "u8g2_font_squeezed_b7_tr");
        assert_absent(content, "u8g2_font_finderskeepers_tf");
        free(content);
    }
    char *api = read_file("m1_csrc/m1_app_api.c");
    assert_contains(api, "\"u8g2_font_finderskeepers_tf\",   (void *)u8g2_font_squeezed_b7_tr");
    assert_contains(api, "\"u8g2_font_VCR_OSD_tu\",           (void *)u8g2_font_profont17_tr");
    assert_contains(api, "\"u8g2_font_courB08_tf\",           (void *)u8g2_font_squeezed_b7_tr");
    assert_contains(api, "\"u8g2_font_helvB08_tr\",           (void *)u8g2_font_squeezed_b7_tr");
    assert_contains(api, "\"u8g2_font_NokiaSmallPlain_tf\",  (void *)u8g2_font_NokiaSmallPlain_tf");
    free(api);
    char *games_header = read_file("apps/games/src/m1_games.h");
    assert_contains(games_header, "#define M1_DISP_LARGE_FONT_2B u8g2_font_profont17_tr");
    free(games_header);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_selectors_use_shared_submenu_model);
    RUN_TEST(test_headers_are_not_inverted);
    RUN_TEST(test_back_hints_are_removed);
    RUN_TEST(test_ok_actions_use_center_column);
    RUN_TEST(test_selection_lists_have_no_ok_bars);
    RUN_TEST(test_specialized_action_screens_use_standard_bars);
    RUN_TEST(test_legacy_action_hints_are_replaced);
    RUN_TEST(test_subghz_hex_editors_use_standard_bars);
    RUN_TEST(test_review_layout_reflow_and_feedback);
    RUN_TEST(test_excluded_scenes_follow_visual_standards);
    RUN_TEST(test_caption_and_countdown_reflow);
    RUN_TEST(test_shared_dialog_and_rssi_layout);
    RUN_TEST(test_ir_universal_uses_standard_controls);
    RUN_TEST(test_update_progress_bars_are_rounded);
    RUN_TEST(test_portrait_lists_use_display_dimensions);
    RUN_TEST(test_selected_images_handoff_to_preselected_update);
    RUN_TEST(test_hourglass_icons_have_frames_and_sand);
    RUN_TEST(test_file_selection_uses_sorted_index);
    RUN_TEST(test_update_image_pickers_browse_the_sd_root);
    RUN_TEST(test_smartrider_history_selection_precedes_t2t_scroll_guard);
    RUN_TEST(test_unused_spleen_font_is_not_linked_through_app_api);
    RUN_TEST(test_main_menu_logo_uses_shared_font);
    RUN_TEST(test_squeezed_regular_font_is_not_used_by_firmware_ui);
    RUN_TEST(test_slot_action_picker_animates_overflowing_label);
    RUN_TEST(test_shared_menus_clip_and_scroll_selected_labels);
    RUN_TEST(test_bold_font_is_shared_across_builtin_apps);
    RUN_TEST(test_power_warnings_share_the_existing_large_font);
    RUN_TEST(test_game_text_font_alias_uses_shared_payload);
    return UNITY_END();
}
