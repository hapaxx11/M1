import unittest
from pathlib import Path


class ExternalAppFileBrowserTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = Path(__file__).resolve().parents[1]
        cls.music = (cls.root / "apps/media/src/music_player.c").read_text()
        cls.hex_viewer = (cls.root / "apps/tools/src/app_hex_viewer.c").read_text()
        cls.picker = (cls.root / "apps/games/src/app_file_browser.c").read_text()
        cls.dir_api = (cls.root / "m1_csrc/m1_app_dir.c").read_text()
        cls.app_api = (cls.root / "m1_csrc/m1_app_api.c").read_text()
        cls.app_manager = (cls.root / "m1_csrc/m1_app_manager.c").read_text()
        cls.rpc = (cls.root / "m1_csrc/m1_rpc.c").read_text()
        cls.rpc_header = (cls.root / "m1_csrc/m1_rpc.h").read_text()
        cls.can_app = (cls.root / "apps/can/src/can.c").read_text()
        cls.can_main = (cls.root / "apps/can/src/main_can.c").read_text()
        cls.public_header = (cls.root / "apps/meshtastic/include/m1app.h").read_text()

    def test_apps_do_not_enter_main_queue_file_browser(self):
        for source in (self.music, self.hex_viewer):
            self.assertNotIn("storage_browse(", source)
            self.assertIn("app_file_browser_pick(", source)

    def test_safe_directory_api_is_exported_and_closes_directory(self):
        self.assertIn('"m1app_dir_read"', self.app_api)
        self.assertIn("extern bool m1app_dir_read", self.public_header)
        self.assertIn("f_opendir(&dir, path)", self.dir_api)
        self.assertIn("f_readdir(&dir, &info)", self.dir_api)
        self.assertIn("f_closedir(&dir);", self.dir_api)
        self.assertIn("info.fattrib & AM_DIR", self.dir_api)

    def test_picker_uses_bounded_app_native_iteration_and_input(self):
        self.assertIn("APP_FILE_MAX_ENTRIES 256u", self.picker)
        self.assertIn("APP_FILE_HIDDEN_SYSTEM_ATTRIB 0x06u", self.picker)
        self.assertIn("game_poll_button", self.picker)
        self.assertIn("m1app_dir_read", self.picker)
        self.assertIn("APP_FILE_MAX_ENTRIES 256u", self.picker)
        self.assertIn("m1app_dir_read(dir, index++", self.picker)
        self.assertNotIn("main_q_hdl", self.picker)
    def test_app_api_is_bounded_to_repo_symbol_demand(self):
        self.assertIn("API_MAX_SYMBOLS  128", self.app_api)
        for symbol in ("m1app_dir_read", "HAL_FDCAN_Start", "game_poll_button",
                       "m1app_malloc", "u8g2_font_5x8_tr", "strcpy"):
            self.assertIn(f'"{symbol}"', self.app_api)
        for symbol in ("flipper_nfc_load", "m1_field_detect_start", "badusb_type_string",
                       "u8g2_font_resoledmedium_tr", "u8g2_font_spleen5x8_mf"):
            self.assertNotIn(f'"{symbol}"', self.app_api)

    def test_small_font_declaration_matches_exported_symbol(self):
        self.assertIn("extern const uint8_t u8g2_font_NokiaSmallPlain_tf[];",
                      self.public_header)
        self.assertNotIn("#define u8g2_font_NokiaSmallPlain_tf", self.public_header)
        self.assertIn('"u8g2_font_NokiaSmallPlain_tf"', self.app_api)

    def test_legacy_root_apps_remain_visible(self):
        self.assertIn("if (apps_any_in_dir(APPS_DIR))", self.app_manager)
        self.assertIn('"Games", "Media", "GPIO", "Tools", "Legacy"', self.app_manager)
        self.assertIn("current_category == APPS_CATEGORY_BUILTIN", self.app_manager)
        self.assertIn("? NULL", self.app_manager)

    def test_app_manager_sorts_apps_by_display_name(self):
        self.assertIn("strcmp(s_app_list[i].display_name, s_app_list[j].display_name) > 0", self.app_manager)
        self.assertIn("const app_list_entry_t tmp = s_app_list[i];", self.app_manager)

    def test_can_app_uses_exported_fdcan_and_app_native_input(self):
        self.assertIn("game_poll_button", self.can_app)
        self.assertNotIn("main_q_hdl", self.can_app)
        self.assertNotIn("button_events_q_hdl", self.can_app)
        self.assertIn('M1_APP_MANIFEST("CAN Bus", 2048)', self.can_main)
        self.assertIn("can_sniffer();", self.can_main)
        self.assertIn("can_send();", self.can_main)
        self.assertIn("can_saved();", self.can_main)
        for symbol in ("hfdcan1", "HAL_FDCAN_Start", "HAL_FDCAN_Stop",
                       "HAL_FDCAN_Init", "HAL_FDCAN_DeInit",
                       "HAL_FDCAN_ConfigGlobalFilter", "HAL_FDCAN_GetRxMessage",
                       "HAL_FDCAN_AddMessageToTxFifoQ"):
            self.assertIn(symbol, self.app_api)

    def test_exclusive_fixture_creation_uses_fatfs_create_new(self):
        self.assertIn("RPC_CMD_FILE_WRITE_NEW  0x3D", self.rpc_header)
        self.assertIn("case RPC_CMD_FILE_WRITE_NEW:", self.rpc)
        self.assertIn("exclusive ? FA_CREATE_NEW : FA_CREATE_ALWAYS", self.rpc)

    def test_picker_skips_hidden_system_files_like_rpc(self):
        self.assertIn("APP_FILE_HIDDEN_SYSTEM_ATTRIB 0x06u", self.picker)
        self.assertEqual(2, self.picker.count("attrib & APP_FILE_HIDDEN_SYSTEM_ATTRIB"))

    def test_forced_app_exit_runs_cleanup_before_delete(self):
        self.assertIn("vTaskSuspend(s_run_ctx.task_handle);", self.app_manager)
        cleanup = self.app_manager.index("apps_cleanup_current_app();\n                vTaskDelete")
        self.assertGreater(cleanup, 0)
        self.assertIn("apps_cleanup_current_app();\n    m1_buzzer_tone_stop();", self.app_manager)
        self.assertIn("m1app_set_cleanup_callback(music_player_cleanup);", self.music)
        self.assertIn('"m1app_set_cleanup_callback"', self.app_api)
        self.assertIn("extern void  m1app_set_cleanup_callback", self.public_header)

    def test_music_player_browsers_fmf_and_midi_extensions(self):
        self.assertIn('".fmf|.mid|.midi"', self.music)
        self.assertIn("strchr(extension, '|')", self.picker)

    def test_picker_left_right_labels_match_navigation(self):
        self.assertIn('arrowleft_8x8, "Prev"', self.picker)
        self.assertIn('arrowright_8x8, "Next"', self.picker)
        self.assertIn("btn == GAME_BTN_DOWN || btn == GAME_BTN_RIGHT", self.picker)
        self.assertIn("selected = (selected + 1u) % count;", self.picker)
        self.assertIn("else if (btn == GAME_BTN_LEFT)", self.picker)
        self.assertIn("selected = selected == 0u ? count - 1u : selected - 1u;", self.picker)
        self.assertNotIn('arrowleft_8x8, "Exit"', self.picker)


if __name__ == "__main__":
    unittest.main()
