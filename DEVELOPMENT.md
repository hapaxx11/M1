<!-- See COPYING.txt for license details. -->

# M1 Development Guidelines

## Build Environment

### Prerequisites

| Tool | Version | Notes |
|------|---------|-------|
| ARM GCC | 14.2+ (14.3 recommended) | `arm-none-eabi-gcc` |
| CMake | 3.22+ | |
| Ninja | 1.10+ | |
| Python 3 | 3.8+ | For CRC injection script |
| STM32CubeCLT | 1.22.0 | Recommended Windows command-line toolchain bundle |
| STM32CubeIDE | 1.17+ (optional) | Includes toolchain; tested with 1.17.0 and 2.1.0 |

On Debian/Ubuntu: `sudo apt install gcc-arm-none-eabi cmake ninja-build python3`

### Build with CMake (recommended)

```bash
# Configure
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release

# Build (post-build CRC injection runs automatically)
cmake --build build
```

Release firmware builds use `-Os` and GCC link-time optimization. The eight
heap-wrapper definitions in `Core/Src/memmgr.c` must retain their
`used, externally_visible` attributes so LTO cannot discard them before the
linker's `--wrap` redirection runs; `test_memmgr` guards that invariant.

The CMake `POST_BUILD` step automatically runs `tools/append_crc32.py` to inject CRC
and Hapax metadata into the binary and generate Intel HEX from that final image. For
non-CMake builds (STM32CubeIDE), run manually:

```bash
python tools/append_crc32.py build/M1_Hapax_v<VERSION>.bin \
    --output build/M1_Hapax_v<VERSION>_wCRC.bin \
    --hex-output build/M1_Hapax_v<VERSION>.hex \
    --hapax-revision 1 --verbose
```

Replace `<VERSION>` with the version from `m1_fw_update_bl.h` (e.g. `0.9.0.1`).
The `--hapax-revision` flag is **mandatory** — without it, the dual-boot bank screen
will not show the Hapax revision or build date. CI auto-increments the revision for
firmware releases; docs-only and other excluded changes do not create a release.

See [`documentation/mbt.md`](documentation/mbt.md) for STM32CubeIDE and SRecord setup.

### Output Files

| File | Description |
|------|-------------|
| `M1_Hapax_v{ver}.elf` | ELF with debug symbols |
| `M1_Hapax_v{ver}.bin` | Raw binary |
| `M1_Hapax_v{ver}.hex` | CRC-enabled Intel HEX at `0x08000000` for STM32CubeProgrammer/DFU |
| `M1_Hapax_v{ver}_wCRC.bin` | Binary with CRC + Hapax metadata (for SD card / OTA) |
| `m1-assets-essential.zip` | **Required from v0.9.11.0**: external apps, NFC resources, universal IR controls, Models DB, source notices, and licenses |
| `m1-assets.zip` | Optional full IR remote library plus all essential assets; no random Sub-GHz captures or sample playlists |
| `apps/games/*.m1app` | Relocatable 2048, Coin Flip, Dice, Flappy, Pong, Queens, RPS, Snake, Tetris, and T-Rex apps; also included in `m1-assets.zip` |
| `apps/media/music_player.m1app` | External FMF Music Player in the Media category |
| `apps/tools/hex_viewer.m1app` | External Hex Viewer in the Tools category |

## Coding Standards

- Follow STM32 HAL coding conventions
- Use meaningful variable and function names
- Prefer camelCase for variables/functions, UPPER_CASE for constants
- Use appropriate integer types (`uint8_t`, `uint16_t`, etc.)
- Add comments for non-obvious logic

## Hardware-in-the-loop coverage

Every user-visible menu feature must belong to a registered recursive HIL audit.
Whenever a change could have altered menu coverage or behavior, inspect and
update the corresponding `scripts/m1_*_menu_audit.py` destinations even if no UI
change was intended. Name the exact test IDs in PR descriptions and reviews.
Safe entry/exit coverage is required even when full functionality needs an
external fixture; document that functional limitation instead of claiming a pass.

See [`documentation/hil_menu_coverage.md`](documentation/hil_menu_coverage.md)
for the authoritative menu-to-test mapping and the new-feature checklist.

## Architecture

All modules with submenus use the **scene-based architecture** — a stack-based scene
manager with `on_enter` / `on_event` / `on_exit` / `draw` callbacks. See
[`ARCHITECTURE.md`](ARCHITECTURE.md) for the full module table.

- **Sub-GHz** has its own scene manager (`m1_subghz_scene.h/c`) with radio-specific
  event handling.
- **All other modules** share the generic framework (`m1_scene.h/c`) with blocking
  delegates wrapping legacy functions.
- **New modules** should follow the scene pattern from the start. Use
  `m1_games_scene.c` as a minimal template.

### Importing code from other forks

Imported menu logic must be converted to scene style before merge. Do not keep
legacy submenu/event-loop menus from upstream forks.

- Add or extend the module scene entry (`*_scene_entry`) and scene ID table.
- Convert each imported screen into scene handlers.
- Keep heavy legacy code only behind scene wrappers as blocking delegates.
- Adapt imported lists to Hapax font-aware menu helpers (`m1_menu_font()`,
  `m1_menu_item_h()`, `m1_menu_max_visible()`, `M1_MENU_VIS()`).

### Saved Item Actions (mandatory for modules with saved files)

Every module that loads files from SD card **must** implement the standard saved-item
action menu following the Flipper `*_scene_saved_menu.c` pattern.  This is the
**canonical UX standard** for the project and takes precedence over other UX
preferences when they conflict.

Required core verbs: **Emulate/Send**, **Info**, **Rename**, **Delete**.

See the [`ui-scene-architecture`](.github/skills/ui-scene-architecture/SKILL.md) skill ("Saved Item Actions Pattern") for the full
specification, optional verbs per module, and implementation examples.

## Button Model

The M1 has a 5-way directional pad (UP/DOWN/LEFT/RIGHT/OK) plus a BACK
button.  These roles are enforced across **all** scenes:

| Button | Role |
|--------|------|
| **OK** | Primary action — start, select, confirm, send |
| **BACK** | Go back / exit current scene |
| **LEFT / RIGHT** | Change value (frequency, modulation) in selector contexts |
| **UP / DOWN** | Scroll list items, navigate menus |

**Exception:** Read Raw intercepts BACK during Recording to stop capture and
transition to Idle (preserving the file) instead of exiting.  This matches
Momentum firmware behaviour — exiting mid-capture would corrupt the file.

## UI / Button Bar Rules

These rules ensure a consistent user experience across all M1 modules.

### Button-to-column mapping (3-column bar)

The `subghz_button_bar_draw()` API provides three columns: LEFT, CENTER,
and RIGHT.  **Each column must correspond to its physical button:**

| Column | Physical button | Typical labels |
|--------|----------------|----------------|
| LEFT | LEFT button | Config, Erase, Stop |
| CENTER | OK button | REC, Stop, Send |
| RIGHT | RIGHT button | Save |

**Never** put a DOWN action label in the CENTER column or an OK action in
the RIGHT column — this creates a confusing mismatch between what the user
sees and what happens when they press a button.

If an action is triggered by UP or DOWN (which have no dedicated column),
either omit it from the button bar or use the LEFT column with a ↓ icon as
a visual hint (since DOWN is physically adjacent to LEFT on the M1 keypad).

### No "Back" labels

**Never** add "Back" as a menu item, selectable action, or button bar label.
The hardware BACK button is self-explanatory — users do not need a screen
element telling them it exists.  This applies to `subghz_button_bar_draw()`,
`m1_draw_bottom_bar()`, and any selection list / action menu array.

### No "OK" button bar on selection lists

When a scene presents a list of selectable items (main menus, action menus,
option lists), pressing OK to select is self-evident.  **Do not** draw a
bottom bar with an "OK" label — it wastes 12px of vertical space.  Instead,
use that space for additional list items and draw a **scrollbar** on the
right edge as a position indicator (3px-wide track at `M1_MENU_SCROLLBAR_X` = 124).

**Button bars are appropriate only** when they convey non-obvious functionality
— e.g. "OK:Download" (tells user OK starts a download), "Send", "Save",
"↓ Config" (tells user DOWN opens a config panel).

### Scrollbar pattern for selection lists

Draw selection highlights starting at x = `M1_MENU_HIGHLIGHT_X` (1) — a
1px inset from the left edge — with width `M1_MENU_TEXT_W` (122px), which
is derived as `M1_MENU_SCROLLBAR_X - M1_MENU_HIGHLIGHT_X - 1` to leave a
1px gap before the scrollbar.  Draw a 3px-wide track at `M1_MENU_SCROLLBAR_X`
(124) spanning the menu area, with a filled handle whose Y position is
proportional to the selected item index.  Never hardcode x = 0 or width
= 128 for selection highlights — always use the `M1_MENU_HIGHLIGHT_X` and
`M1_MENU_TEXT_W` constants.

## Font-Aware Menu Implementation

The user can change the menu text size in **Settings → LCD & Notifications →
Text Size**.  The setting is stored as `m1_menu_style` (declared in
`m1_system.h`, persisted via `menu_style=N` in `settings.cfg`).

| `m1_menu_style` | Label  | Row Height | Visible Items | Font |
|-----------------|--------|------------|---------------|------|
| 0 (default)     | Small  | 8 px       | 6             | `NokiaSmallPlain_tf` |
| 1               | Medium | 10 px      | 5             | `profont12_mr` |
| 2               | Large  | 13 px      | 4             | `nine_by_five_nbp_tf` |

### Helper functions (declared in `m1_scene.h`)

| Helper | Returns |
|--------|---------|
| `m1_menu_item_h()` | Row height in pixels (8, 10, or 13) |
| `m1_menu_max_visible()` | Max items in the 52px menu area (6, 5, or 4) |
| `m1_menu_font()` | Pointer to the u8g2 font for the current style |
| `M1_MENU_VIS(count)` | `min(count, m1_menu_max_visible())` — convenience macro |

### Layout constants (in `m1_scene.h`)

| Constant | Value | Purpose |
|----------|-------|---------|
| `M1_MENU_AREA_TOP` | 12 | Y below title + separator |
| `M1_MENU_AREA_H` | 52 | Available vertical space (64 − 12) |
| `M1_MENU_HIGHLIGHT_X` | 1 | Highlight left x-inset (1px from left edge) |
| `M1_MENU_TEXT_W` | 122 | Highlight/text width — derived as `M1_MENU_SCROLLBAR_X − M1_MENU_HIGHLIGHT_X − 1` |
| `M1_MENU_SCROLLBAR_X` | 124 | Scrollbar left edge |
| `M1_MENU_SCROLLBAR_W` | 3 | Scrollbar track width |

### Rules for all scrollable lists

1. **Never hardcode visible item counts or row heights.** Use
   `m1_menu_max_visible()` and `m1_menu_item_h()`.
2. **Always use `m1_menu_font()`** for list item text — do not hardcode a
   specific font constant.
3. **Use `M1_MENU_VIS(count)`** when computing the visible slice of a list.
4. **Text baseline offset is `m1_menu_item_h() − 1`** — places text 1px above
   the bottom of its row.
5. **Highlight box starts at x = `M1_MENU_HIGHLIGHT_X` (1)** with width
   `M1_MENU_TEXT_W` (122px) — never hardcode x = 0 or width = 128.
6. **Include `m1_scene.h`** in any `.c` file that draws a scrollable list.

### Justified exceptions

Some specialized displays intentionally use fixed row heights because they
are **not** standard selectable menus — they are compact data displays with
constrained vertical space:

| File | Define | Justification |
|------|--------|---------------|
| `m1_subghz_scene_read.c` | `HISTORY_ROW_H 8`, `HISTORY_VISIBLE 3` | Compact RX history in split-screen |
| `m1_subghz_scene_saved.c` | `DECODE_ROW_H 8`, `DECODE_VISIBLE 3` | Offline decode results in dual-view |
| `m1_sub_ghz.c` | `FREQ_SCANNER_VISIBLE_ROWS 5` | Frequency scanner data display |
| `m1_sub_ghz.c` | `SUBGHZ_HISTORY_ROW_HEIGHT 6`, `SUBGHZ_HISTORY_VISIBLE_ITEMS 5` | Legacy history (tiny rows for max density) |

## Hardware State Management

### SI4463 Radio — `menu_sub_ghz_init()` / `menu_sub_ghz_exit()`

`menu_sub_ghz_exit()` powers off the SI4463 radio completely.  After this,
the chip is unresponsive.  `menu_sub_ghz_init()` performs a full PowerUp +
patch + config reset to restore the radio.

**Rules:**
- If you call `sub_ghz_replay_flipper_file()` or `sub_ghz_replay_datafile()` (blocking
  wrappers used by Saved, Playlist, Remote, Bind Wizard, Add Manually, and Flipper
  integration replay paths), call `menu_sub_ghz_init()` before any subsequent direct
  radio operation outside the wrapper (both call `menu_sub_ghz_exit()` internally).
- The Read Raw scene uses the async API (`sub_ghz_replay_prepare_*/start_async`) and
  restores radio state via `start_passive_rx()` — it does **not** call the blocking
  wrappers directly for its own TX.
- If you write a new **blocking delegate**, call `menu_sub_ghz_init()` at
  the top and `menu_sub_ghz_exit()` at the bottom.
- If you write a new **RX scene**, call `menu_sub_ghz_init()` before
  starting RX — never assume the radio is already powered on.

### ESP32 Coprocessor — `m1_esp32_init()` / `m1_esp32_deinit()`

Every blocking delegate that uses the ESP32 **must** call
`m1_esp32_deinit()` on **all** exit paths — including early returns, error
paths, and normal completion.  Failing to deinit leaves the SPI transport
and GPIO interrupts active.

**Init pattern:**
```c
if (!m1_esp32_get_init_status())  m1_esp32_init();
if (!get_esp32_main_init_status()) esp32_main_init();
// ... do work ...
m1_esp32_deinit();  /* ← on EVERY exit path */
```

### NFC Worker — `Q_EVENT_NFC_*` Events

The NFC worker task (`nfc_worker_task`) uses a 4-state machine:
WAIT → INITIALIZE → PROCESS → DONE → WAIT.  Always send a stop event to
the worker before exiting an NFC blocking delegate — never rely on
`vTaskDelete()` to clean up, as that skips `nfc_deinit_func()`.

### IR Hardware — `infrared_encode_sys_init()` / `_deinit()`

Every call to `infrared_encode_sys_init()` **must** be followed by
`infrared_encode_sys_deinit()` — even if the TX complete event
(`Q_EVENT_IRRED_TX`) is not received.  Skipping deinit on timeout leaves
timer/DMA resources allocated.

## ESP32-C6 Coprocessor

The M1 communicates with the ESP32-C6 via **SPI AT commands** (not UART). Key points:

- Stock Espressif UART-based AT firmware downloads **will not work**
- ESP32 firmware must be built with `CONFIG_AT_BASE_ON_SPI=y` and `CONFIG_SPI_MODE=1`
- Module config: `ESP32C6-SPI` (not `ESP32C6-4MB` which is UART)
- UART is only used for firmware flashing (ROM bootloader), not runtime communication

## Memory Management — Global Heap Redirect

All libc heap calls (`malloc`, `free`, `calloc`, `realloc` and their newlib-nano
reentrant `_r` variants) are **globally redirected** to the FreeRTOS heap-4
allocator.  This is achieved via linker `--wrap` flags
(`cmake/gcc-arm-none-eabi.cmake`) and a thin shim (`Core/Src/memmgr.c`).

**What this means in practice:**

- Plain `malloc()` / `free()` anywhere in the firmware hits `pvPortMalloc()` /
  `vPortFree()`.  There is **no separate newlib `_sbrk` heap** — `sysmem.c` is
  not in the build.
- You may use either `malloc()` or `pvPortMalloc()` interchangeably.  New code
  should prefer plain `malloc()` / `free()` for readability; existing
  `pvPortMalloc` / `vPortFree` call sites do not need conversion.
- `realloc()` is supported via `pvPortRealloc()` (added to `heap_4.c`).
- `calloc()` delegates to `pvPortCalloc()`.

**Caveats:**

- All allocations share a single fixed `configTOTAL_HEAP_SIZE` pool.  If heap
  usage grows, increase that constant in `FreeRTOSConfig.h`.
- **Never call `malloc` / `free` from ISR context.**  `pvPortMalloc` calls
  `vTaskSuspendAll()`, so allocating from an interrupt handler will assert or
  hang.  This includes any libc function that allocates internally (e.g.
  `printf` with large format strings).
- `pvPortRealloc` reads the `BlockLink_t` header from `heap_4.c`.  If the
  FreeRTOS heap implementation is changed (e.g. to heap_5), `pvPortRealloc`
  must be updated to match.

See [`documentation/memory_management.md`](documentation/memory_management.md)
for the full design rationale and architecture details.

## Changelog

Every meaningful change **must** include a changelog entry.  To avoid merge
conflicts when multiple branches are in flight, we use a **fragment-based
workflow** — you create a small file instead of editing `CHANGELOG.md` directly.

### Quick start

1. Create a file in `.changelog/` named `<short-description>.<category>.md`,
   where `<category>` is one of: `added`, `changed`, `fixed`, `removed`.
2. Write the entry text (the leading `- ` dash is optional — the assembler adds it).
3. Commit the fragment with your code changes.

**Example:**

```bash
# .changelog/ir-quick-remotes.added.md
echo '**Infrared: Quick-access remotes** — category remotes accessible
  from the Universal Remote dashboard.' > .changelog/ir-quick-remotes.added.md
```

When a (non-draft) PR that changes firmware inputs targets `main`, the
**Prepare Changelog** workflow
(`.github/workflows/prepare-changelog.yml`) runs `scripts/assemble_changelog.py`
to merge all fragments into `CHANGELOG.md`, deletes the consumed fragment files,
stamps the predicted next release version via `scripts/stamp_changelog.py`, and
commits the result back to the PR branch — so no separate changelog PR is
needed after the release.

### Category mapping

| Category  | Use when…                                           |
|-----------|-----------------------------------------------------|
| `added`   | New feature, protocol, or UI screen                 |
| `changed` | Modified behaviour, API, or protocol                |
| `fixed`   | Bug fix                                             |
| `removed` | Feature or file removed                             |

### Rules

- **One fragment per logical change**, not one per file edited.
- **Do NOT edit `CHANGELOG.md` directly** on feature branches — create a
  fragment file instead.
- **Skip fragments** only for pure whitespace / formatting commits with zero
  functional effect.
- Multi-line entries are supported; indent continuation lines by 2 spaces.

### Local preview

```bash
python scripts/assemble_changelog.py --preview   # dry-run — shows assembled output
python scripts/assemble_changelog.py --keep       # assemble without deleting fragments
python scripts/assemble_changelog.py              # assemble and delete fragments
```

See [`.changelog/README.md`](.changelog/README.md) for the full reference
and the [`docs-changelog`](.github/skills/docs-changelog/SKILL.md) skill ("CHANGELOG.md") for additional rules enforced
by AI agents.

## Branch Naming and Commit Messages

See [`.github/GUIDELINES.md`](.github/GUIDELINES.md) for branch naming conventions and
Conventional Commits format used in this repository.

## CI/CD

Hapax uses GitHub Actions as its authoritative CI/CD system:

- Pull requests targeting `main` run the **firmware build check** (`ci.yml`)
  when firmware-input path filters match. The **unit test run** (`tests.yml`)
  has its own source/test path filters.
- Firmware or bundled-asset changes pushed or merged to `main` trigger a
  **release build** and GitHub Release with firmware artifacts, `m1-assets.zip`, and
  the required `m1-assets-essential.zip` (`build-release.yml`); docs-only and other excluded changes
  do not.
- **Doxygen API documentation** is auto-deployed to GitHub Pages (`docs.yml`)
  when its workflow runs for matching changes.
- **Static analysis** (cppcheck, MISRA-C) is available on-demand via
  `static-analysis.yml`.
- The **[Web Updater](https://hapaxx11.github.io/M1/)** is hosted on GitHub Pages.
  `scripts/publish_web_firmware.py` copies CRC-enabled GitHub Release images,
  `m1-assets.zip`, `m1-assets-essential.zip`, and a SHA-256 manifest into the Pages artifact, so browser
  downloads stay same-origin without CORS proxies. The ZIPs are built by
  `scripts/build_web_assets.py` from the current databases, external apps, and
  source/license notices. The release workflow invokes the Pages workflow after
  retention; users flash or copy assets directly over Web Serial.
- The M1 device itself can **download firmware over WiFi** directly from GitHub
  Releases (Settings → FW Update → Download). Hapax OTA installs the required essential
  assets before offering the update. For first-time DFU/manual installation, extract
  `m1-assets-essential.zip` and copy its `apps/`, `NFC/`, `IR/`, and `SubGHz/`
  directories to the SD-card root; this is required from v0.9.11.0.
- Firmware inputs plus external-app and SD-card asset sources (see the `paths`
  allow-list shared by `build-release.yml`, `ci.yml` and
  `prepare-changelog.yml`) trigger the build/release pipeline. Tests and
  `documentation/` are excluded.

## Testing

- Test on hardware when possible
- Document test scenarios and edge cases
- Ensure NFC, RFID, and Sub-GHz functionality are verified
- **Bug fixes require regression tests** — every bug fix **must** include one or more
  host-side unit tests (under `tests/`) that would **fail before the fix** and **pass
  after the fix**.  If the buggy code is a pure-logic function, test it directly.  If
  it involves hardware-dependent code, extract the core logic into a testable helper
  and test that.  A bug fix without a corresponding regression test is incomplete.

### Running Unit Tests

```bash
cmake -B build-tests -S tests -DCMAKE_BUILD_TYPE=Debug -DENABLE_SANITIZERS=ON
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

Run the Python script tests and dependency-free Web Updater JavaScript tests with:

```bash
python3 -m unittest discover -s tests -p 'test_*.py' -v
node --test tests/test_web_updater.mjs
```

The JavaScript tests require Node.js 22 or newer and need no `npm install`.
CI runs all three test groups when their path filters match.

### Preferred Modularization Pattern

When a source file mixes pure logic (parsers, encoders, filters, data conversion)
with hardware-coupled code (HAL, RTOS, display), **extract the pure logic into a
standalone `.c`/`.h` module**.  Use callback function pointers to decouple from
hardware when the logic needs to invoke hardware-side operations.  This makes the
logic independently testable and easier to maintain.

See the [`firmware-testing`](.github/skills/firmware-testing/SKILL.md) skill ("Preferred Modularization Pattern") for the full specification
with examples.

### Preferred Unit Testing Pattern

All new unit tests must follow the **stub-based extraction** pattern:

1. Identify **pure-logic functions** (protocol mappings, parsers, encoders, filters,
   data conversion) in firmware source files.
2. Create **minimal header stubs** in `tests/stubs/` for HAL/RTOS/FatFS dependencies —
   provide only types and constants, not function bodies.  Reuse existing stubs where
   possible (see `tests/stubs/` for `stm32h5xx_hal.h`, `ff.h`, `irmp.h`, `lfrfid.h`,
   etc.).
3. If the function is `static`, make it non-static or extract it into a separate
   compilation unit.  For functions in HAL-heavy files, a test-only copy in
   `tests/stubs/` is acceptable when documented.
4. Write the test as `tests/test_<module>.c` using the vendored Unity framework.
5. Add a CMake target in `tests/CMakeLists.txt` linking against `unity` and
   optionally `sanitizers`.

**What to test:** protocol name→enum mappings, file format parsers, data
encode/decode, bit manipulation, string matching, filter logic.

**What NOT to test on host:** AT command construction, GPIO manipulation, RTOS task
orchestration, u8g2 rendering — these need hardware integration testing.

See the [`firmware-testing`](.github/skills/firmware-testing/SKILL.md) skill ("Preferred Unit Testing Pattern") for the full specification with
code examples.

### CI Path Filter — Mandatory Rule

The `tests.yml` workflow only runs when files in certain directories change.
**Every time you add a test that compiles source files from a new top-level
directory, you MUST add that directory to the `paths:` list in both the
`pull_request` and `push` sections of `.github/workflows/tests.yml`.**

If you forget, changes to that directory will never trigger the unit test job on CI,
and regressions will go undetected.

**Current directories in `tests.yml` path filter:**

| Directory | Tests that depend on it |
|-----------|------------------------|
| `m1_csrc/**` | bit_util, json_mini, flipper_subghz, flipper_file, subghz_key_encoder, subghz_protocol_decode, flipper_rfid, flipper_ir, flipper_nfc, menu_layout, fw_source_filter, led_color_ease, ir_search, system_dashboard, hex_viewer, clock, esl_proto, http_client_parse, settings_hex_color, subghz_secplus_v1 |
| `Sub_Ghz/**` | subghz_registry, subghz_history, subghz_key_encoder, subghz_protocol_decode, firecracker_cm17a, subghz_raw_line_parser, subghz_raw_decoder, subghz_playlist_parser, subghz_block_decoder, subghz_block_encoder, subghz_manchester_codec, datatypes_utils, subghz_secplus_v1, cc1101_fec, subghz_keeloq |
| `lfrfid/**` | lfrfid_manchester |
| `NFC/**` | nfc_poller |
| `Esp_spi_at/**` | esp_queue |
| `tests/**` | all (test files themselves) |
| `scripts/**` | changelog/version utilities and Pages firmware publisher (Python) |
| `web-updater/**` | Web Updater startup, same-origin downloads, integrity checks, and USB framing (JavaScript) |
| `.github/workflows/tests.yml` | all (the workflow file itself) |

**How to audit:** after adding a test to `tests/CMakeLists.txt`, run:

```bash
python3 -c "
import re
content = open('tests/CMakeLists.txt').read()
for m in re.finditer(r'add_executable\((\w+)(.*?)add_test\(NAME (\w+)', content, re.DOTALL):
    refs = re.findall(r'\\\$\{M1_ROOT\}/([^\s\)\$]+)', m.group(2))
    dirs = sorted(set(r.split('/')[0] for r in refs))
    if dirs:
        print(m.group(3), '->', dirs)
"
```

Compare the output against the `paths:` list in `tests.yml` and add any missing
directories before committing.
