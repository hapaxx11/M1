<!-- See COPYING.txt for license details. -->

# M1 Project Architecture

## Overview

The M1 firmware is organized into the following main components:

| Directory | Description |
|-----------|-------------|
| `Core/` | Application entry, FreeRTOS tasks, HAL configuration |
| `m1_csrc/` | M1 application logic (display, NFC, RFID, IR, Sub-GHz, CAN, firmware update, scenes) |
| `apps/meshtastic/` | Bundled Meshtastic external app, nanopb, and generated Meshtastic protocol definitions |
| `apps/games/` | Ten external game apps and their shared SDK compatibility layer |
| `apps/media/` | Music Player external app and FMF/MIDI parsers, packaged under `apps/Media/` |
| `apps/tools/` | Hex Viewer external app, packaged under `apps/Tools/` |
| `Battery/` | Battery monitoring |
| `NFC/` | NFC (13.56 MHz) support |
| `lfrfid/` | LF RFID (125 kHz) support — 26 protocol decoders |
| `Sub_Ghz/` | Sub-GHz radio support — 130 protocol decoders, protocol registry |
| `Infrared/` | IR transmit/receive |
| `Esp_spi_at/` | ESP32 SPI AT command interface (host-side SPI master) |
| `Esp32_serial_flasher/` | ESP32 firmware flashing support (UART bootloader) |

> **Recommended ESP32-C6 firmware** is the native CD3 brain
> ([`bedge117/m1-esp32-brain`](https://github.com/bedge117/m1-esp32-brain)), which
> uses binary `M1_RPC`. The older CD3-AT firmware
> ([`bedge117/esp32-at-monstatek-m1`](https://github.com/bedge117/esp32-at-monstatek-m1))
> remains an alternative. See [`documentation/esp32_firmware.md`](documentation/esp32_firmware.md)
> for compatibility details.
| `USB/` | USB CDC and MSC classes |
| `Drivers/` | STM32 HAL, CMSIS, u8g2, and other drivers |
| `FatFs/` | FAT file system for storage |
| `Middlewares/` | FreeRTOS |
| `lib/furi/` | Furi compatibility layer (FuriString, FURI_LOG, furi_assert/check) |
| `ir_database/` | Pre-built IR remote files (Flipper `.ir` format) for SD card — 1,435 files |
| `subghz_database/` | Curated Sub-GHz signal files (Flipper `.sub` format) for SD card — 313 files |
| `subghz_playlist/` | Sub-GHz playlist files (`.txt` format) for SD card |
| `cad/step/` | Enclosure 3D CAD models (STEP format) |
| `tools/` | Build utilities — `append_crc32.py` (CRC injection), `png_to_xbm_array.py` (logo converter) |
| `scripts/` | Helper scripts |
| `cmake/` | CMake build configuration modules |
| `documentation/` | Project documentation (hardware specs, schematics, build guides) |

## Build System

- **CMake + Ninja** (primary): Uses `CMakeLists.txt` and `CMakePresets.json`;
  builds external `.m1app` files, then packages them with SD-card databases and
  source/license notices in `m1-assets.zip` for GitHub Releases
- **STM32CubeIDE:** Uses `.project` and `.cproject`
- **Make:** Uses `Makefile` (Linux)

## GitHub Infrastructure

Hapax uses a GitHub-first development model. Build, test, release, and
documentation workflows are automated through GitHub services:

| Service | Purpose | Configuration |
|---------|---------|---------------|
| **GitHub Actions** — `ci.yml` | Build check on matching firmware or bundled-asset pull requests to `main` | `.github/workflows/ci.yml` |
| **GitHub Actions** — `build-release.yml` | Auto-create GitHub Release when firmware or bundled-asset changes reach `main`, then invoke Pages deployment after retention | `.github/workflows/build-release.yml` |
| **GitHub Actions** — `tests.yml` | C host tests (Unity + ASan/UBSan), Python script tests, and Web Updater JavaScript tests on matching paths | `.github/workflows/tests.yml` |
| **GitHub Actions** — `static-analysis.yml` | Cppcheck + MISRA analysis (on-demand) | `.github/workflows/static-analysis.yml` |
| **GitHub Actions** — `docs.yml` | Auto-deploy Doxygen docs, the Web Updater, and same-origin release assets to GitHub Pages | `.github/workflows/docs.yml`, `scripts/publish_web_firmware.py` |
| **GitHub Pages** — Web Updater | Web Serial firmware flashing and one-option SD-card asset copying with same-origin SHA-256-verified downloads at [`hapaxx11.github.io/M1`](https://hapaxx11.github.io/M1/) | `web-updater/` |
| **GitHub Pages** — API Docs | Doxygen-generated documentation | Auto-deployed by `docs.yml` |
| **GitHub Releases** | Versioned firmware downloads plus `m1-assets.zip` | Created by `build-release.yml` |
| **GitHub Security Advisories** | Vulnerability reporting | `.github/SECURITY.md` |

The table above highlights this repository's documented delivery and maintenance
capabilities: automated GitHub Actions workflows for builds, tests, analysis,
and docs; a browser-based Web Updater published via GitHub Pages; versioned
firmware releases; and a security reporting channel.

## Scene-Based Architecture

All modules with submenus use a stack-based scene manager:

- **Sub-GHz:** Custom scene manager (`m1_subghz_scene.h/c`) with 17 scenes and
  radio-specific event handling (protocol decode, hopper, raw capture).
- **All other modules:** Shared generic scene framework (`m1_scene.h/c`) with
  blocking delegates.  Scene files: `m1_<module>_scene.c`.
- **BadUSB / Apps:** Single-function modules, direct function calls (no scene manager).

### Module Scene Files

| Module | Scene file | Items |
|--------|-----------|-------|
| Sub-GHz | `m1_subghz_scene.c` + 11 sub-scenes | 11 menu items |
| RFID | `m1_rfid_scene.c` | 4–5 items |
| NFC | `m1_nfc_scene.c` | 7 items |
| Infrared | `m1_infrared_scene.c` | 3 items |
| GPIO | `m1_gpio_scene.c` | 5–6 items |
| WiFi | `m1_wifi_scene.c` | 4–6 items |
| Bluetooth | `m1_bt_scene.c` (registry) + `m1_bt_scene_menu/sniff/spam/badbt.c` | 3–7 items |
| Games | `m1_games_scene.c` | 6 items |
| Settings | `m1_settings_scene.c` (registry) + `m1_settings_scene_menu/storage/power/fw/esp32.c` | 7 items + nested sub-menus |

## Saved Item Actions

Every module that loads files from SD card must provide a standardized set of
saved-item actions following the Flipper `*_scene_saved_menu.c` pattern.  This is
the **canonical UX standard** for the project, superseding other UX preferences
when they conflict.

**Core verbs** (required): Emulate/Send, Info, Rename, Delete.

See the [`ui-scene-architecture`](.github/skills/ui-scene-architecture/SKILL.md) skill ("Saved Item Actions Pattern") for the full
specification, optional verbs, implementation patterns per module, and rules
for new modules.

## Modularization Approach

When firmware source files grow to mix pure logic (parsers, protocol codecs,
data conversion, filter logic) with hardware-coupled code (HAL, RTOS, display),
the preferred approach is to **extract the pure logic into standalone `.c`/`.h`
compilation units** with clean interfaces.

**Pure-logic modules (all zero HAL/RTOS/FatFS deps; all covered by host tests):**

| Module | Key exports |
|--------|-------------|
| `Sub_Ghz/subghz_key_encoder.c/h` | KEY→RAW OOK PWM encoding |
| `Sub_Ghz/subghz_raw_line_parser.c/h` | RAW_Data line parsing |
| `Sub_Ghz/subghz_raw_decoder.c/h` | Offline RAW→protocol decode |
| `Sub_Ghz/subghz_playlist_parser.c/h` | Flipper→M1 path remapping |
| `m1_csrc/wifi_ap_record.c/h` | AP record parser, BSSID fmt/parse, MAC check, CSV quote |
| `m1_csrc/wifi_mac_utils.c/h` | MAC address zero-check, format, match |
| `m1_csrc/wifi_file_utils.c/h` | WiFi file extension validators |
| `m1_csrc/wifi_status_msg.c/h` | Pollable timed status message model |
| `m1_csrc/wifi_sta_record.h` | `wifi_sta_t` struct typedef (header-only) |
| `m1_csrc/wifi_selection.c/h` | AP/STA selection counters |
| `m1_csrc/wifi_deauth_cmd.c/h` | Deauth multi-target command builder |
| `m1_csrc/nfc_card_info.c/h` | ISO 7816-6 manufacturer lookup, SAK/ATQA classifier, UID fmt |
| `m1_csrc/nfc_ndef_parse.c/h` | NDEF TLV record parser (`ndef_parse_records`) |
| `m1_csrc/nfc_file_parse.c/h` | NFC file body parser via `nfc_line_reader_t` vtable |
| `m1_csrc/mfc_layout.c/h` | Mifare Classic sector/block layout helpers |
| `m1_csrc/nfc_classify.c/h` | NFC-A device family classifier |
| `m1_csrc/nfc_ntag.c/h` | NTAG page-count, Amiibo pwd derivation |
| `m1_csrc/esp32_feature_map.c/h` | ESP32 feature→capability-bit classifier, `esp32_firmware_is_sin360()` |
| `m1_csrc/ir_signal_record.c/h` | Protocol name→IRMP ID, path helpers, `ir_block_reader_t` vtable, `ir_cmd_parse`, hex/int32 parsers |
| `m1_csrc/ir_button_map.c/h` | IR button→command bidirectional substring matcher |
| `m1_csrc/flipper_ir.c/h` | `flipper_ir_parse_block()` via `ir_block_reader_t` vtable |
| `m1_csrc/badusb_parser.c/h` | DuckyScript line classifier, HID key/modifier tables |

**Shared submenu widget:** `m1_csrc/m1_submenu.c/h` — `m1_submenu_event()` +
`m1_submenu_draw()`.  All simple-label-list menus use `subghz_submenu_model_t` +
this widget.

**Decoupling technique:** When extracted logic needs hardware-side operations,
use a callback function pointer (`SubGhzRawDecodeTryFn`-style).  The caller
provides a thin adapter; the module never touches hardware directly.

See the [`firmware-testing`](.github/skills/firmware-testing/SKILL.md) skill ("Preferred Modularization Pattern") for the full
specification and rules.

## Test Architecture

Host-side unit tests live in `tests/` and build via CMake with the vendored
Unity framework (`tests/unity/`).  ASan + UBSan are enabled by default.

**Structure:**
- `tests/test_*.c` — one file per test suite (20+ suites)
- `tests/stubs/` — minimal header stubs for HAL, RTOS, FatFS, and peripheral
  types needed to compile firmware `.c` files on the host
- `tests/CMakeLists.txt` — one `add_executable` + `add_test` per suite

**Pattern:** Stub-based extraction — identify pure-logic functions in firmware
source files, stub out their HAL/RTOS header dependencies, and test with Unity.
This pattern covers file parsers (`flipper_rfid.c`, `flipper_ir.c`,
`flipper_nfc.c`, `flipper_subghz.c`), protocol codecs (`subghz_blocks_*`,
`lfrfid_manchester.c`), data conversion (`datatypes_utils.c`), and utility
logic (`m1_fw_source.c` asset filtering, `m1_json_mini.c`).

See the [`firmware-testing`](.github/skills/firmware-testing/SKILL.md) skill ("Preferred Unit Testing Pattern") for the full
specification with code examples and rules.
