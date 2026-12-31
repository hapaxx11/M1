# Infrared Momentum parity

Reference: Momentum-Firmware `dev` commit
`d3f89dfe2ef6b01839201598e9be1590cba80322`, especially
`applications/main/infrared/` and `lib/infrared/`.
The comparison is source-based; an entry is marked present only when the M1
implementation is linked into the firmware and reachable through the indicated
interface.

## Protocols and signal I/O

| Capability | Momentum source | M1 status |
|---|---|---|
| NEC, Samsung32, RC5/RC5X, RC6, SIRC/SIRC15/SIRC20, Pioneer, Kaseikyo, RCA decode | `lib/infrared/encoder_decoder/infrared.c` and protocol directories | Present in the IRMP configuration. M1 also enables additional IRMP protocols. |
| Parsed-signal TX | `infrared_signal.c`, protocol encoders | Present through `irsnd_generate_tx_data()` and `infrared_transmit()`. |
| RAW signal import and TX | `infrared_signal.c`, `infrared_transmit.c` | Present in `flipper_ir.c`, `m1_ir_universal.c`, `m1_ir_quick_remote.c`, and `m1_infrared.c`; up to 512 samples. |
| Flipper `.ir` read/write | `infrared_remote.c`, `infrared_signal.c` | Present in `flipper_ir.c`, including parsed/RAW signals and SIRC variant flags. |
| Offline RAW-to-parsed file decode | `infrared_cli.c`: `ir decode <input> [output]` | Present. Streams parsed/RAW records through IRMP, copies parsed records, preserves undecoded RAW data, and writes up to four non-repeat decoded messages per RAW record. `ir-cli-decode` verifies a synthetic NEC file's parsed output on-device. |
| Shared protocol-name mapping | `infrared.c` | Present. `ir_signal_record.c` owns one strict/case-insensitive mapping table and canonical reverse mapping used by both M1 parsers. |

## On-device workflows

| Capability | Momentum source | M1 status |
|---|---|---|
| Learn decoded signals and save | `infrared_scene_learn*.c` | Present in `m1_infrared.c`. |
| Learn unknown signals as RAW | `infrared_scene_learn.c`, `infrared_scene_learn_success.c` | Present in both Custom Remote and the main Learn delegate. Main Learn accumulates bounded mark/space timings, finalizes on frame timeout, displays sample count, and supports Save and RIGHT/Send. Live capture requires an external remote fixture. |
| Retry, name, save, and send a learned signal | `infrared_scene_learn_success.c` | Present: main Learn saves decoded captures with OK and sends them with RIGHT; RX is deinitialized before TX and the captured result returns afterward, preserving Save. Custom Remote names and saves decoded/RAW captures. Main Learn also accepts undecoded RAW captures with the same Save and Send actions. |
| Saved-remote browsing and per-button TX | `infrared_scene_remote_list.c`, `infrared_scene_remote.c` | Present through Replay and the Universal Remote file browser. |
| Send every signal in a file | `infrared_brute_force.c` and universal workflows | Present as Send All in `m1_ir_universal.c`. |
| Add/rename/delete buttons; rename/delete remotes | `infrared_scene_edit*.c` | Present in `m1_ir_custom.c`; generic saved files also support signal rename/delete and file rename/delete. |
| Reorder remote buttons | `infrared_scene_edit_move.c` | Present. Custom Remote button actions include Move with a destination picker. `flipper_ir_move_signal()` handles forward/backward ordering and preserves signal data through a backup/rollback rewrite; host file tests and `ir-custom-move` cover ordering and cleanup. |
| Press-and-hold repeat / explicit release stop | `infrared_scene_remote.c`, `infrared_app.c` | Present. Saved and Custom Remote hold OK to repeat parsed or RAW signals until release; the active selection is locked during TX, saved repeat flags are preserved, and RPC press/release uses the same held state with disconnect cleanup. |
| TV, AC, audio, projector, fan, LED quick remotes | `infrared_scene_universal_*.c` | Present in `m1_ir_quick_remote.c`, including category brute-force power scans and last-used persistence. |
| Blu-ray/DVD, monitor, digital-sign quick remotes | `infrared_scene_universal_bluray.c`, `infrared_scene_universal_monitor.c`, `infrared_scene_universal_digital_sign.c` | Present as dedicated grid categories with the reference commands and universal databases. Existing category/last-used indices are preserved by appending the new types. |
| Search, favorites, recent files, custom remote builder | Momentum does not provide the same combined dashboard | Present in `m1_ir_universal.c`. |
| External TX selection | `infrared_scene_gpio_settings.c` | Present through Settings → LCD and Notifications → External IR. Automatic external-hardware detection is not implemented. |
| Debug RX with live RAW/decoded details | `infrared_scene_debug.c` | Present as Debug RX. The shared Learn/Debug receiver continuously displays decoded protocol/address/command and Momentum's `R` repeat marker, or finalized RAW sample counts. `ir-debug-rx` verifies entry, BACK, re-entry, and RPC health; live capture requires an external remote fixture. |
| File sharing | Not part of the equivalent saved-remote menu | Present through ESP-NOW Send to Peer. |

## CLI and application RPC

| Capability | Momentum source | M1 status |
|---|---|---|
| `ir rx [raw]` streaming until Ctrl+C | `infrared_cli.c` | Present. Decoded and RAW listeners run until Ctrl+C/BACK with watchdog service and full receive cleanup. Repeated same-connection HIL sessions pass without RPC timeout or watchdog reset. |
| `ir tx <protocol> <address> <command>` | `infrared_cli.c` | Present. `ir_cli_parse_tx()` validates exact named protocols, 16-bit hexadecimal address/command values, and argument count; the CLI shares bounded TX cleanup with `mtest 40`. |
| `ir tx RAW F:<frequency> DC:<duty> <samples...>` | `infrared_cli.c` | Present. `ir_cli_parse_raw_tx()` validates 10 kHz–1 MHz carriers, 1–100% duty cycles, positive timings, and up to 512 samples. Interactive and USB-RPC CLI input accept 6,143 characters plus NUL, including worst-case 32-bit decimal timings. TX shares the bounded raw transmitter and completion cleanup. |
| `ir decode <input> [output]` | `infrared_cli.c` | Present with strict input/output path parsing, parsed-record copying, IRMP RAW decode, and undecoded-RAW preservation. |
| `ir universal list <remote>` | `infrared_cli.c` | Present for `tv`, `audio`, `projector`, and `fan`. The asset builder aggregates their existing per-command files into `IR/Universal/<remote>.ir`; the CLI streams entries and prints each brand once. AC and LED need universal source signals. |
| `ir universal <remote> <signal>` | `infrared_cli.c` | Present for the four available universal remotes. The builder groups every variant into `IR/Universal/<remote>/<signal>.ir`; strict safe-name validation selects a brand and the shared Send All engine transmits all of its signals with bounded completion, BACK cancellation, cleanup, and a 200 ms inter-frame delay before reinitialization. |
| Load an IR file by app RPC | `infrared_app.c`, `infrared_scene_rpc.c` | Present as native RPC `0x9C` with strict paths, parse/empty-file rejection, loaded-state rejection, and session cleanup. |
| RPC button press/release by name or index, and one-shot press-release | `infrared_scene_rpc.c` | Present as `0x9D`/`0x9E`/`0x9F`. Selector type 0 carries a little-endian uint16 index; type 1 carries a case-sensitive name. Held TX is polled until release; one-shot completion and release are nonblocking in the RPC task. Parsed and RAW signals share existing encoder lifecycle and session-reset cleanup. |

## Validation and memory

Protocol mappings, parsed/RAW file round-trips, raw accumulation, and IRMP
synthetic decode/round-trip behavior have host tests. Menu lifecycle coverage is
registered through `misc-menu-audit`, including Blu-ray/DVD, Monitor, Digital Sign,
and Debug RX entry/re-entry. The focused `ir-debug-rx` case also passes BACK/re-entry
and RPC health on the connected M1; authorized IR transmission
is covered by `tx-menu-audit`. `ir-cli-tx` rejects malformed input and exercises parsed `ir tx`, short RAW,
512-sample RAW, and legacy `mtest 40` transmission, cleanup, and subsequent RPC.
The expanded case passes on the connected M1. Parsed and RAW TX prefix parsing now uses bounded token/numeric helpers instead of `sscanf`; `ir-cli-rx` and the full `ir-cli-tx` sequence pass without the former malformed-input watchdog reset. `ir-cli-universal` stages a
synthetic aggregate with duplicate brand names, verifies unique listing and
unavailable-remote rejection, and deletes the fixture; it passes on-device.
`ir-cli-universal-tx` rejects an unsafe path, transmits a two-signal synthetic
brand file, and removes it; this covers the shared Send All completion fix and
passes on-device. `ir-cli-rx` verifies continuous decoded and RAW reception with Ctrl+C, argument
rejection, and subsequent CLI responsiveness without an external signal fixture.
`ir-raw-tx` transmits a synthetic 512-sample saved RAW file through Replay using
both a click and an RPC-driven hold, verifies that the held transmission remains
active beyond the first frame, releases it, and checks completion and subsequent
RPC. `ir-custom-move` also exercises held Send release after its ordering check.
Both cases pass on the connected M1. A source-level regression covers the captured-result RIGHT
Send ordering and lifecycle; exercising it with a real capture requires an external
IR remote fixture. `ir-custom-move` moves the first of three synthetic buttons to the end and verifies the resulting file order on-device. Physical off-air validation still requires an IR receiver
or remote fixture and is not inferred from host fixtures.

`ir-rpc-tx` passes malformed/empty load rejection, name/index held and one-shot
parsed/RAW TX, duplicate/idle/missing-button rejection, fixture cleanup, and final
PING health on the connected M1. External IR reception is not inferred from this
lifecycle test. Five additional fresh-boot cycles pass with normal watchdog
supervision and no IR-specific watchdog exemption.

The initial mapping consolidation preserved both existing case-sensitivity
policies and all previous aliases. It reduced linked FLASH from 1,047,244 to
1,046,764 bytes (480 bytes reclaimed), with RAM unchanged at 629,008 bytes.
Adding parsed CLI TX and bounded legacy TX cleanup produced an intermediate
1,047,268-byte FLASH and 628,992-byte RAM build. Sharing parsed/RAW start and wait
helpers across CLI, Custom, Quick Remote, and Universal Remote then removed 696
bytes of FLASH and 1,040 bytes of RAM. Consolidating history list and persistence
workflows provides additional headroom. Removing the unreachable recursive legacy browser, superseded by the active file-browser path, preserves reachable behavior and reduces legacy code. The current combined build uses
1,047,552 bytes of FLASH (0 bytes free) and 638,992 bytes of RAM. Auditing all bundled app ELFs reduced the external-app API from 222 to 98 referenced exports and its capacity from 256 to 128 slots; this removed unused linked code and 1,096 bytes of static RAM without changing core or bundled-app behavior. Sharing Quick Remote file selection, all three IR action-menu navigators, and bounded line-based last-used persistence offsets the CharlieCard parser and UI cost. Removing the unreferenced `spleen5x8_mf` app-API font export unlinks its 1,586-byte payload without changing fonts used by core code or bundled apps. Consolidating run-menu and bundled-game text on the existing 8-point bold `helvB08_tr` font removes the duplicate full `courB08_tf` payload; using `profont17_tr` for the shared large-text macro also removes the duplicate `VCR_OSD_tu` payload. All external-app HIL launch coverage passes. Concise
`mtest` group syntax offset the RAW parser and long-input dispatch cost; sharing
one signals/library command loader across Universal and Quick Remote reclaimed
another 280 bytes. Consolidating power warnings on the existing large `profont17_tr` payload removes the separate `victoriabold8_8r` font while retaining centered, lowercase-capable text. Large menu text uses the compact lowercase `nine_by_five_nbp_tf` font with 13-pixel rows, reducing overflow compared with `profont17_tr`; shared menus clip each row and animate selected long labels. `settings-text-size` verifies all three visible settings, selected-label animation, and restoration. The full IR-library archive now contains 1,565 installable files and
1,453,303 bytes, including four universal aggregates, 98 per-brand files, and
Momentum's Blu-ray/DVD, monitor, and digital-sign databases.
All 333 host tests and 385 Python lifecycle/fixture tests pass on this source. External-fixture validation limits are noted above.
