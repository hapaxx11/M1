# CLAUDE.md — Standing Instructions for AI Assistants

## Project: Monstatek M1 Firmware — Hapax Fork
## Owner: hapaxx11

---

## How to Use These Instructions

This file is the **always-loaded core**: universal rules that apply to *every*
session.  Task-specific reference material has been moved into **modular skills**
under `.github/skills/`.  **Before starting work, consult the Skill Index below
and read the SKILL.md for any skill whose trigger matches your task.**  Skipping
the relevant skill is how rules get "overlooked" — the whole point of this
structure is that each skill is short and focused, so read it in full.

Deep prose references remain in [`documentation/`](documentation/) and are linked
from the relevant skills.

### Skill Index (routing table)

| If the task touches… | Read skill |
|----------------------|------------|
| Sub-GHz protocols, replay, `.sub`/`.sgh`, emulation, bind wizard, freq presets, the Sub-GHz menu | [`subghz-protocols`](.github/skills/subghz-protocols/SKILL.md) |
| Importing Flipper files (Sub-GHz / LF-RFID / NFC / IR) | [`flipper-import`](.github/skills/flipper-import/SKILL.md) |
| ESP32-C6, WiFi, Bluetooth, BLE, 802.15.4, AT commands, SPI transport | [`esp32-coprocessor`](.github/skills/esp32-coprocessor/SKILL.md) |
| Any scene, menu, button bar, font, saved-item UI, post-connection navigation | [`ui-scene-architecture`](.github/skills/ui-scene-architecture/SKILL.md) |
| Adding tests, extracting pure logic, refactors, the phase-checklist workflow | [`firmware-testing`](.github/skills/firmware-testing/SKILL.md) |
| NFC poller/listener, ISO15693/NFC-V, PicoPass/iClass, NFC result UI, key provenance | [`nfc`](.github/skills/nfc/SKILL.md) |
| Radio / ESP32 / NFC / IR / Read Raw / backlight lifecycle & async RTOS flows | [`hardware-state-mgmt`](.github/skills/hardware-state-mgmt/SKILL.md) |
| Real M1 validation, USB RPC automation, COM ports, STM32/ESP32 flashing | [`hardware-in-the-loop`](.github/skills/hardware-in-the-loop/SKILL.md) |
| `malloc`/heap/FreeRTOS/ISR allocation, heap-redirect checklist, adding a new static/global buffer | [`memory-heap`](.github/skills/memory-heap/SKILL.md) |
| Updating vendored libs (u8g2, FreeRTOS, FatFs, IRMP) | [`vendored-deps`](.github/skills/vendored-deps/SKILL.md) |
| Any change needing a changelog entry or documentation update | [`docs-changelog`](.github/skills/docs-changelog/SKILL.md) |
| Fork auditing, upstream comparison, cherry-pick decisions | [`forks-tracker`](.github/skills/forks-tracker/SKILL.md) |

> The rules in this core file always apply regardless of which skill is loaded.
> When a skill and this core file appear to conflict, the ABSOLUTE RULES below
> always win.

---

## Glossary

Terminology used when communicating with the agent about the M1 UI.

| Term | Definition |
|------|------------|
| **Main Menu** | The top-level navigation screen that lists the major modules — Sub-GHz, RFID, NFC, Infrared, WiFi, Bluetooth, GPIO, Games, Settings, etc. |
| **Splash Screen** | The boot animation / logo screen shown exactly once at startup before the device is fully initialized. |
| **Home Screen** | The screen displayed when the user presses BACK from the Main Menu. Visually similar to the Splash Screen but may show additional status indicators (battery, SD card, radio state, etc.) because the hardware is now initialized. |

---

## ABSOLUTE RULES (NEVER VIOLATE)

### 1. NO Co-Author Attribution
- **NEVER** add `Co-Authored-By` lines to git commits
- **NEVER** add any AI attribution to commits, code comments, or files
- Commits must appear as if written solely by the repository owner
- This applies to ALL commits — initial, amend, fixup, squash, etc.

### 2. NO Unauthorized Remote Operations
- **NEVER** push to any remote repository without explicit permission
- **NEVER** create pull requests without explicit permission
- **NEVER** create issues, releases, or any public GitHub artifacts without explicit permission
- Default assumption: all work is LOCAL ONLY
- When pushing is approved, push ONLY to `origin` (hapaxx11/M1), never to `monstatek` (upstream)

### 3. NO Public Exposure
- **NEVER** make code, binaries, or documentation public without explicit permission
- **NEVER** fork, share, or distribute any project files without explicit permission
- Treat all project content as private/confidential by default

### 4. NEVER Emit Personal Ambient Information
- **NEVER repeat, publish, commit, or otherwise emit personal ambient information**
  observed in the user's environment, conversation, documents, device screens,
  logs, captures, or test output. This applies to chat responses, code, tests,
  fixtures, documentation, commit messages, issues, PR descriptions, screenshots,
  HIL artifacts, and any other output.
- Personal ambient information includes network names/addresses/credentials,
  nearby device identifiers, real names, locations, account or usernames,
  personal paths, hostnames, serial numbers, private filenames/messages, and any
  other incidental information that can identify a person, place, device, or
  account. It is not limited to WiFi information.
- Read only the minimum needed for the task and do not echo values back for
  confirmation. Use generic descriptions or synthetic placeholders in examples
  and tests. Redact captures, logs, reports, and PR content before sharing them.
- If exposure is discovered, remove it promptly from current content without
  repeating the value, and tell the user that redaction occurred. Never assume
  information is safe to share merely because it was visible during testing.

---

## Git Commit Rules

- Keep commit messages concise and descriptive
- No AI attribution of any kind in commit messages or trailers
- Stage specific files by name (avoid `git add -A` or `git add .`)
- Do not commit build artifacts, .bat/.ps1 helper scripts, or IDE workspace files unless asked

---

## Workflow Rules

- **Always build after code changes** — if you edit source code, you must build it yourself. Do not tell the user to build; just do it.
- **RAM is critically tight — always check the linker's memory-usage summary after building.** The STM32H573 `RAM` region has almost no headroom left (~144 bytes free as of the PR #737 RAM-overflow fix — see the `memory-heap` skill's Static RAM Budget section). Any new `static`/global buffer, struct, or array is at high risk of overflowing the link. Read the `Memory region ... RAM: ...` line the linker prints on every build (also re-checked non-blockingly by CI via `tools/check_ram_budget.sh`) and treat a high/rising percentage as a signal to revisit your change, not just a build-passed checkbox. Reviewers can find exact used/free bytes in the PR's Actions → CI Build Check → Build firmware → Check RAM budget step logs and step summary; its 98% warning is advisory, so assess the reported headroom even when CI passes.
- **Do NOT build for non-compilation changes** — if a session only modifies files that
  do not affect compilation (`.md` files, `documentation/`, `ir_database/`,
  `subghz_database/`, `subghz_playlist/`, `LICENSE`, `COPYING.txt`, IDE project files
  like `.vscode/`, `.settings/`, `.project`, `.cproject`, `.mxproject`, or CI workflow
  files in `.github/`), a firmware build is **not required**.  CI uses the same
  rule in reverse: `ci.yml`, `build-release.yml` and `prepare-changelog.yml` run
  for firmware inputs plus bundled-asset inputs (`scripts/build_web_assets.py`,
  `apps/**`, `ir_database/**`, `subghz_database/**`, and `subghz_playlist/**`)
  in the shared `paths` allow-list. These asset-only changes need no local
  firmware build, but do create a release so its ZIP contains the latest assets.
  `tests/` and `documentation/` remain excluded.
- **XIAO/Pico test bench: build → flash → test is YOUR job** — When working on ESP32-C6 features with the XIAO + Pico AT bridge setup, YOU are responsible for the full cycle: build the firmware, flash it to the XIAO (via COM6), and run the test script (via COM8). Do NOT stop after building and tell the user to flash/test. Only ask the user for help when something is physically outside your control (hard reset, USB replug, putting Pico in boot mode, etc.).
- **ESP32 XIAO flashing command**: `python -m esptool --chip esp32c6 --port COM6 --baud 460800 write_flash 0x0 build/factory/factory_ESP32C6-SPI-XIAO.bin` (from `D:\M1Projects\esp32-at-hid\`). After flashing, the XIAO auto-resets — wait 3-5s before testing.
- **Bug fixes require regression tests** — every bug fix **MUST** include one or more
  host-side unit tests (under `tests/`) that **fail before the fix and pass after it**.
  If the buggy code is a pure-logic function that can be tested on the host, write the
  test directly.  If the bug involves hardware-dependent code, extract the core logic
  into a testable helper and test that.  A bug fix without a corresponding regression
  test is incomplete — do not consider the fix done until the test exists and passes.
  This rule applies to both human contributors and AI agents.

> **More on testing, modularization, and the phase checklist:** read the
> [`firmware-testing`](.github/skills/firmware-testing/SKILL.md) skill.

- **Single-device HIL tests are required for new or changed hardware behavior
  whenever the scenario can be self-contained on one M1** — add the test to
  `scripts/m1_hil_test.py` and its PR checklist. Tests must have bounded timing,
  deterministic setup and cleanup, and no second M1, peer device, AP, internet
  service, qMonstatek, or other external fixture. If a scenario cannot meet
  those constraints, document why in the PR instead of adding a flaky test.
- **HIL never runs in cloud CI and is never a merge blocker.** Missing hardware
  or dependencies must produce `SKIP`, remain unchecked, and exit successfully.
  Only an observed on-device `PASS` may check a HIL box. Keep draft and non-draft
  PR descriptions updated with specific unchecked HIL items between the
  `M1_HIL_RESULTS` markers. Before marking a PR ready/non-draft, strongly
  recommend that the user select exact cases with `--test <id>` and then use
  `--update-pr <PR>` locally with their connected M1 and permission to edit the
  PR. All current and future HIL selections must target affected behavior; run
  unfiltered/full regression only when specifically requested or recommended. If hardware is
  unavailable, record that fact and proceed without treating it as a failure.
  See the [`hardware-in-the-loop`](.github/skills/hardware-in-the-loop/SKILL.md)
  skill for the reporting and test-authoring workflow.
- **Every menu feature needs registered HIL coverage** — whenever a change could
  have altered menu structure, labels, ordering, navigation, actions, or hardware
  lifecycle, inspect and update the recursive audit for that module, even when
  no UI change was intended. Do not assume coverage is unchanged after a
  refactor. Safe entry/exit coverage is the minimum; add a focused case for
  state transitions that responsiveness cannot verify. Registration does not
  require running the recursive audit: focused cases are the default for
  localized features, while recursive audits are for structural/shared-lifecycle
  or broad regression risk. Do not run duplicate transitions in both. External-dependent
  functionality keeps its safe entry check and documents the functional skip.
- **PR authors and reviewers must name exact HIL case IDs** — use
  [`documentation/hil_menu_coverage.md`](documentation/hil_menu_coverage.md)
  and `python scripts/m1_hil_test.py --list` to select tests. This applies to
  review-only agent work: identify missing coverage and suggest the relevant
  unchecked test IDs even when no code or remote PR edit is requested.

- **Never delete working capability on the strength of an unverified claim** — a
  claim that some capability is unnecessary ("no weather protocol uses FSK", "no
  device needs that band", "that code path is dead") is a **negative** claim, and
  negative claims are the easiest kind to get wrong.  Before removing, disabling
  or narrowing anything on the basis of one, you **MUST** cite evidence *in this
  repository* — a specific file and line — that supports it, and you must
  actively look for counter-evidence in the same place (registry tables, enums,
  protocol descriptors, `#define`s, existing decoders).  A summary produced by a
  research agent, a web search, or your own recollection of some upstream
  project is **not** evidence: it is a hypothesis to be checked against the
  code.  If the repo cannot settle the question, say so plainly and keep the
  existing behaviour — the cost of a redundant code path is far lower than the
  cost of silently removing support for hardware the user owns.  When you do act
  on a claim, put the citation in the code comment or commit message so the next
  person can re-check it.
  *(Origin: an agent removed the Weather Station's 2FSK scan dwell after a
  research agent reported that no Flipper weather protocol is FSK, while
  `Sub_Ghz/subghz_protocol_registry.c` registered `Bresser 5in1`/`6in1` — FSK
  sensors — as weather protocols the whole time.)*
- **Do not resolve a design question by making the user choose** — adding a
  setting, a mode selector or a "pick one" prompt to sidestep an engineering
  problem is a last resort, not a solution.  Prefer behaviour that is correct
  automatically, even when that costs latency or throughput: a slower automatic
  cycle beats a fast one the user has to configure.  Only surface a control when
  the choice genuinely depends on user intent that the firmware cannot infer.
- **Changelog entries MUST use fragment files — NEVER edit `CHANGELOG.md` directly** —
  create a `.changelog/<short-description>.<category>.md` file instead (see
  [`.changelog/README.md`](.changelog/README.md)).  Editing `CHANGELOG.md` directly on
  a feature branch is a workflow violation — it will cause merge conflicts and be
  overwritten or duplicated by the CI assembler.  This is a hard rule with no exceptions
  for agents or humans; the skill explains the full format.

> **Full changelog fragment rules:** read the
> [`docs-changelog`](.github/skills/docs-changelog/SKILL.md) skill.

---

## Deploy Locations

- **M1 Firmware**: `D:\M1Projects\m1-firmware\build\` (`.bin`, `.elf`, `.hex` outputs)
- **qMonstatek Desktop App**: `D:\M1Projects\qMonstatek\deploy\qmonstatek.exe` (Qt runtime DLLs already staged there)
- After building qMonstatek, always copy the exe to `D:\M1Projects\qMonstatek\deploy\`

---

## Build Environment

- **Toolchain**: ARM GCC 14.3 inside STM32CubeCLT 1.22.0
  - Path: `C:/ST/STM32CubeCLT_1.22.0/GNU-tools-for-STM32/bin/`
- **CMake**: `C:/ST/STM32CubeCLT_1.22.0/CMake/bin/cmake.exe`
- **Ninja**: `C:/ST/STM32CubeCLT_1.22.0/Ninja/bin/ninja.exe`
- **Build command**: Set PATH to include all three tool directories, then `cmake --build build`. When migrating an existing build cache, explicitly set `TOOLCHAIN_PREFIX=C:/ST/STM32CubeCLT_1.22.0/GNU-tools-for-STM32/bin/arm-none-eabi-` during configure so cached compiler paths from an older installation are not reused.
- **Post-build CRC + Hapax metadata**: The CMake `POST_BUILD` step automatically runs `tools/append_crc32.py` via Python to inject the CRC32 checksum and Hapax metadata (revision number + build date) into the binary, producing `${CMAKE_PROJECT_NAME}_wCRC.bin`. No manual step is needed when building with CMake. For non-CMake builds (STM32CubeIDE, bare Makefile), run the script manually:
  ```
  python tools/append_crc32.py build/M1_Hapax_v<VERSION>.bin --output build/M1_Hapax_v<VERSION>_wCRC.bin --hapax-revision 1 --verbose
  ```
  Replace `<VERSION>` with the current version from `m1_fw_update_bl.h` (e.g. `0.9.0.1`).
- **CRITICAL: `--hapax-revision` is MANDATORY** — without it, the Hapax metadata (revision number + build date) will NOT be injected into the binary, and the dual boot bank screen will show only the base version with no `-Hapax.X` suffix or build date. This flag must ALWAYS be included. CI patches only `FW_VERSION_RC` and `M1_HAPAX_REVISION` in the header; `CMAKE_PROJECT_NAME` is derived automatically from those values at CMake configure time. Local builds use the source-file defaults.

### qMonstatek Desktop App Build

- **Qt**: 6.4.2 MinGW 64-bit
- **Make**: `C:/Qt/Tools/mingw64/bin/mingw32-make.exe`
- **Build directory**: `D:\M1Projects\qMonstatek\build`
- **Build command**: `cd D:/M1Projects/qMonstatek/build && C:/Qt/Tools/mingw64/bin/mingw32-make.exe -j8`
- **Deploy**: Copy `build/src/qmonstatek.exe` → `deploy/qmonstatek.exe`

---

## Hardware Notes

- **MCU**: STM32H573VIT (Cortex-M33, 250MHz, 2MB flash dual-bank, 640KB RAM)
- **WiFi**: ESP32-C6 coprocessor via SPI3 for native RPC, AT, or binary-SPI runtime protocols; ROM flashing uses UART
- **USB**: CDC + MSC composite — COM port drops during power cycle
- **Serial**: COM3 at 115200 baud
- **Native USB HIL/flashing**: use `scripts/m1_hil.py` and read the [`hardware-in-the-loop`](.github/skills/hardware-in-the-loop/SKILL.md) skill; close qMonstatek first
- **Debugger**: ST-Link / J-Link available for flashing
- **Flash registers**: STM32H5 uses `FLASH->NSSR` (not `FLASH->SR`), BSY bit is `FLASH_SR_BSY`

---

## Core Architecture Invariants

These invariants apply codebase-wide. Deeper, subsystem-specific architecture
rules live in the skills (see the Skill Index).

- **S_M1_FW_CONFIG_t** struct is EXACTLY 20 bytes — NEVER modify it
- **ESP32 WiFi/Bluetooth scene lifecycle**: native RPC must not start the legacy AT task; every ESP32-backed scene must acquire foreground ownership before init and release it only after deinit. Follow and update `tests/test_esp32_scene_lifecycle.c` and the [`hardware-state-mgmt`](.github/skills/hardware-state-mgmt/SKILL.md) skill.
- **ESP32 firmware support**: legacy ESP-AT text firmware is disabled with `M1_ESP32_AT_ENABLE=0` in `m1_csrc/m1_compile_cfg.h`. Hapax, C3 brain, MtkCore, and SiN360 binary transports remain supported. Keep `README.md`, `documentation/esp32_firmware.md`, and the ESP32 skill synchronized when changing this policy.
- CRC extension data lives at fixed offsets AFTER the struct (offset 20+)
- All Flipper file parsers use stack allocation (avoid heap where possible)
- FreeRTOS headers must be included before stream_buffer.h / queue.h
- Flipper parser API: functions are named `flipper_*_load()` / `flipper_*_save()`, return `bool`

---

## Versioning Scheme (quick reference)

Full rationale: [`documentation/agent/versioning.md`](documentation/agent/versioning.md).

- **Display format**: `v{major}.{minor}.{build}.{rc}-Hapax.{hapax_revision}` — e.g. `v0.9.0.1-Hapax.1`.
- **File/tag format**: `M1_Hapax_v{major}.{minor}.{build}.{rc}` — no `-Hapax.X` suffix in filenames/tags.
- **`FW_VERSION_MINOR`** = `9` (Hapax generation, owned by this fork).  **`FW_VERSION_MAJOR`/`FW_VERSION_BUILD`** stay `0` until Monstatek ships a breaking change.
- **`FW_VERSION_RC`** maps 1:1 to **`M1_HAPAX_REVISION`** (`m1_fw_update_bl.h`); CI auto-increments both.
- **Manual bump**: edit only `FW_VERSION_RC` and `M1_HAPAX_REVISION` — `CMakeLists.txt` is never patched (project name is derived from the four `FW_VERSION_*` macros at configure time).
- **`Hapax` is the project codename**, not a version number.

For Flipper protocol import procedures, see the [`flipper-import`](.github/skills/flipper-import/SKILL.md) skill.
For hardware capability assessment, see [`documentation/hardware_schematics.md`](documentation/hardware_schematics.md) (*secondary* — source code and build config are primary truth).

---

## Remote Configuration

- `origin` = hapaxx11/M1 (this fork — push here when explicitly told)
- `bedge117` = bedge117/M1 (upstream C3 reference, DO NOT PUSH)
- `sincere360` = sincere360/M1_SiN360 (upstream SiN360 reference, DO NOT PUSH)
- `monstatek` = Monstatek/M1 (original upstream, DO NOT PUSH)
- "Stock" firmware means Monstatek, NOT hapaxx11

---

> **Upstream merge policy** (why we don't merge Monstatek) and the full public
> forks tracker live in the [`forks-tracker`](.github/skills/forks-tracker/SKILL.md) skill.
