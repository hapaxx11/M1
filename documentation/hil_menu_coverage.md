<!-- See COPYING.txt for license details. -->

# Menu-to-HIL coverage and PR test selection

Every user-visible menu feature must have registered coverage in its module's
recursive audit. Add a focused case when the feature needs specific state
transitions or regression coverage beyond responsiveness. **Registration and
execution are separate decisions:** adding a destination to an audit does not
mean that audit must run for that feature.

## Choose individual tests or a group

Run the smallest case that proves the changed behavior. This applies to every
current and future HIL selection, not only new features. A focused case is the
default. Run a recursive audit only for menu-tree restructuring, shared
navigation/lifecycle changes, multiple affected destinations, or broad regression
risk. An unfiltered/full regression runs only when specifically requested or
recommended. Do not run both a recursive audit and a focused case when they
assert the same transition; use the focused case for behavior the recursive
audit cannot check.

| Change | Test selection |
|--------|----------------|
| Pure logic or parser work with no hardware-path change | Relevant host suites only; HIL is unnecessary. |
| One scene, setting, or menu destination | Its focused registered case; otherwise a bounded entry/BACK/re-entry check and the affected transition in that scene. Do not run the whole module audit. |
| New setting value or persisted preference | Focused toggle/restore plus reboot persistence when relevant. Do not audit unrelated settings. |
| Multiple affected destinations, reordered menu indices, or shared navigation/lifecycle semantics | The affected recursive audit plus only focused cases for additional behavior it cannot verify. |
| Shared helper with identical callers | One representative caller. Add another only when its lifecycle or event loop differs materially; do not repeat the same assertion in every module. |
| Shared queue, transport, reboot, or memory behavior | Relevant focused cases; use a module or full default suite only for demonstrated cross-cutting risk. |
| Visual-only UI work | Targeted visual HIL that observes the changed pixels or frames. A settings toggle or recursive responsiveness audit alone does not prove animation/rendering. |
| RF-active transmission | Opt-in `tx-menu-audit`, `subghz-flex4-tx-rx`, or `ble-spam` only for a changed transmit path or explicit authorized RF validation. |

Use `python scripts/m1_hil_test.py --list` to select exact IDs and repeat
`--test <id>` for a small set. Run affected cases once per candidate firmware,
not repeatedly for unchanged code. The unfiltered default suite is intentional
broad validation, not the default for a localized feature. Resume checkpoints
after a failure instead of using `--fresh`; a complete rerun must be intentional.
Full recursive audits are not a merge requirement. Only an observed `PASS`
checks a box; `FAIL`, `SKIP`, and unrun cases remain unchecked. External-dependent
functionality needs a documented limitation, not a broad responsiveness-only audit.

The authoritative destinations are the target tables and saved-item actions in
`scripts/m1_*_menu_audit.py`. Whenever a change could have altered menu
structure, labels, ordering, navigation, available actions, or hardware
lifecycle, inspect and update the relevant audit in the same change, even when
no UI change was intended. This includes refactors and handler/lifecycle fixes:
do not assume existing coverage still matches. Adjust the ordinary Python tests
in `tests/test_m1_hil_test.py` at the same time.

## Test IDs to suggest in PRs and reviews

| Menu or feature area | Registered recursive coverage | Focused cases to select when relevant |
|---|---|---|
| Sub-GHz, including Analyzer, saved/MoreRAW, Add Manually, Remote, and Bind | `subghz-menu-audit` includes Proto Pirate receiver Config and pager action/receiver/config and compose/review/cancel, but only CAME Atomo and KeeLoq Add Manually representatives by default; full 20-editor matrix requires `M1_SUBGHZ_FULL_ADD_MANUALLY=1` and an explicit reason | `subghz-proto-pirate-scan-config` for hopping and Smart Scan; `subghz-hondafm-rx` for HondaFM; `subghz-fm24k-rx` for Ford FM24K; `subghz-pager-profiles` for all six pager RX profiles; `subghz-proto-pirate-recovery` for recovery entry/cancel/re-entry; opt-in `subghz-weather-station-rx` for guaranteed-fixture live Weather decode, RPC, exit, and re-entry; `subghz-tpms-lifecycle` for TPMS receiver configuration, exit, and re-entry without an RF decode claim; opt-in `tx-menu-audit` covers POCSAG/FLEX2 TX completion on an authorized ISM test channel, without off-air decode claims; opt-in `subghz-flex4-tx-rx` covers authorized FLEX4 RF TX plus on-target digital decode, not self-RF reception |
| RFID, all manual protocols, utilities, and saved actions | `rfid-menu-audit` | `rfid-read-stability` |
| NFC, Extra, NDEF, manual card types, saved and card actions | `nfc-menu-audit`; live iClass transport/result validation needs a compatible card, and reader capture/offline recovery needs a compatible reader plus card, recorded as functional skips | — |
| Infrared, GPIO/CAN, Games, BadUSB, and Apps | `misc-menu-audit` | `external-game-apps` launches all fourteen bundled external apps, checks CAN Sniffer start/stop/re-entry and Send Frame/Saved lifecycle without transmitting, checks RPC while Meshtastic remains open, then stages, launches, and removes a legacy root-installed app; bundled app assets are required |
| WiFi, Target, Net Scan, General, 802.15.4, and Peer Link | `wifi-menu-audit` | `wifi-airtime`, `wifi-peer-link`, `wifi-boot-autoconnect` |
| Bluetooth, sniffers, spam, detectors, GATT, Bad-BT, and saved devices | `bluetooth-menu-audit` | `ble-signal-finder`, `ble-gatt-discovery`, `ble-airtag-monitor`, `ble-spam` |
| Settings, LCD, Storage, Power, STM32/ESP32 update screens, Bluetooth Direct | `settings-menu-audit` | `settings-show-keys`, `settings-text-scroll`; `stm32-sd-update-cancel` and `esp32-sd-update-cancel` validate selected-image handoff and BACK cancellation before flash; `esp32-stub-decode` runs the STM32 LZ4 known-answer self-test; `esp32-stub-upload` uploads the compressed stub, executes a flash-size query, and verifies native RPC recovery without writing flash; opt-in `stm32-ota-catalog` and `esp32-ota-catalog` reach Hapax and SiN360 release lists without downloading; opt-in `c3-firmware-flash` for C3 installation, boot verification, and Hapax restoration |
| Authorized transmit-only scenes across WiFi, Bluetooth, NFC, Infrared, and Sub-GHz | `tx-menu-audit` | — |

`wifi-boot-autoconnect` verifies the setting's persistence and restoration. The
connection outcome and its hourglass/WiFi/blank indicators on the main menu and
splash/home screen require an enabled primary network and a reachable access
point, so they are not covered by a self-contained HIL case.

The opt-in `c3-firmware-flash` case requires `M1_C3_FIRMWARE` and
`M1_HAPAX_FIRMWARE` to point to local CRC-augmented release images. It flashes C3
through native USB RPC, requires matching verified CRC metadata before bank swap,
checks the booted firmware version, and restores the Hapax image in a `finally`
path. Missing fixtures produce `SKIP`.

The opt-in `subghz-weather-station-rx` case runs only when explicitly selected and
assumes one local weather transmitter is available unless a run is explicitly
instructed otherwise. Each mode must first show an empty history and then a selected
decoded-list row on two consecutive in-memory frames, preventing cached history from
passing a later phase. The case verifies fixture reception with Config Hopping both
disabled and enabled, always restores the original setting after reading it, and checks bounded receiver and
parent-menu identities on entry, return, exit, and re-entry.
It never calls the generic capture path and writes no frame artifacts. Its output
is limited to generic decode, RPC, and lifecycle outcomes: never record station
protocol, identifiers, channel, measurements, RSSI, frequency, pulse timings, or
raw frames. `subghz-tpms-lifecycle` verifies receiver configuration,
exit, and re-entry only; it does not claim live TPMS RF decoding.

Run `python scripts/m1_hil_test.py --list` for the registered case IDs and
`python scripts/m1_hil_test.py --test <id>` to run one case. Do not invent test
IDs in a PR or review. The active `ble-spam`, `subghz-weather-station-rx`, `c3-firmware-flash`,
`tx-menu-audit`, and `subghz-flex4-tx-rx` cases are opt-in: they run only when
selected explicitly and are excluded from default runs and unfiltered PR updates.

Recursive audits atomically checkpoint each passed destination under
`build/hil-results/`. After a failure, rerun the same command to skip passed
destinations and resume at the first unfinished one. A failed destination stays
pending, and the checkpoint is deleted after a complete pass. Use `--fresh` to
ignore an existing checkpoint and deliberately rerun every destination. Changes
to an audit or its shared helpers invalidate that audit's older checkpoints, so
stale results cannot hide changed coverage and unrelated audits stay resumable.

Add `--ux-audit` to record privacy-preserving visual-geometry findings alongside
navigation results. The `<test-id>-ux.json` report contains only static labels and
finding codes; no framebuffer content is persisted. Review every finding against
the scene implementation before declaring compliance or making a correction.

## New menu-feature checklist

1. Add the destination to the appropriate recursive audit. Cover safe nested
   action menus as well as the top-level entry.
2. Exercise entry, BACK cleanup, and re-entry where the scene owns hardware.
   Use bounded screen/state readiness waits instead of fixed startup sleeps, and
   use static log labels. Never retain ambient filenames, network identifiers,
   device identifiers, or screen captures in output.
3. Do not execute user scripts/apps, transmit RF, write or wipe tags, delete or
   rename files, install firmware, format storage, or power off as an audit side
   effect. Enter configuration screens and cancel without saving where safe.
4. If full functionality needs a peer, AP, live card/tag, decoded signal, or
   other external fixture, keep the safe HIL entry check and document the
   functional limitation in the PR. Do not report the external-dependent path
   as a functional pass.
5. If no safe single-device entry check is possible, document why in the PR.
   Destructive confirmation dialogs may be checked only when cancellation is
   deterministic; otherwise list the operation as an explicit skip.
6. Add a focused registered case when responsiveness alone would not catch the
   changed behavior. Keep ordinary host tests for reporting and coverage rules.
7. Run the focused case by default. Run the recursive audit only when the
   selection rules above require it, and do not duplicate equivalent transitions.

## PR author and reviewer rule

PR descriptions must name the relevant unchecked case IDs between the
`M1_HIL_RESULTS` markers. Reviewers, including agents performing review-only
work, must check whether the change could have altered audit coverage, verify
that the audit and its count tests were updated accordingly, and suggest the
exact existing case IDs from the table above. A review comment should name the
changed menu and the command to run, for example:

> The Text Scroll setting changed. Please run
> `python scripts/m1_hil_test.py --test settings-text-scroll` and include its
> unchecked result in the PR HIL section. Do not run the full Settings audit
> for this localized setting.

Only an observed on-device `PASS` may check a result box. `FAIL`, `SKIP`, and
unrun cases remain unchecked. Remote PR edits require explicit permission;
otherwise provide the test suggestion or generated Markdown without editing the
PR.
