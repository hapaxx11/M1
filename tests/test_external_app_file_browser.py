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
        self.assertIn("game_poll_button", self.picker)
        self.assertIn("m1app_dir_read", self.picker)
        self.assertIn("APP_FILE_MAX_ENTRIES 256u", self.picker)
        self.assertIn("m1app_dir_read(dir, index++", self.picker)
        self.assertNotIn("main_q_hdl", self.picker)


if __name__ == "__main__":
    unittest.main()
