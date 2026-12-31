---
name: hardware-in-the-loop
description: Real M1 hardware validation and deployment over native USB RPC, including screen/button automation, ESP32 initialization, STM32 dual-bank flashing, and ESP32 OTA image staging. Load for HIL tests, COM-port automation, or firmware flashing on an M1.
---

# Hardware in the Loop

Use `scripts/m1_hil.py` for real-device validation. It implements the native USB
RPC framing directly and requires Python 3 plus `pyserial`; screen capture uses
only the standard library. qMonstatek is not required.

## Hardware and connection

- Main MCU: STM32H573VIT. Radio coprocessor: ESP32-C6, connected to the STM32 by
  SPI3 for runtime RPC. ESP32 ROM flashing uses its UART, not runtime SPI.
- The M1 USB composite device provides CDC RPC and mass storage. The default
  serial port is `COM3` at 115200 baud; override with `--port` or `M1_PORT`.
- Close qMonstatek and other serial clients before running the tool. They can
  hold the COM port or reconnect during an update and interrupt RPC.
- Install the sole third-party dependency if needed: `python -m pip install pyserial`.
- Run commands from the M1 repository root. Use `python scripts/m1_hil.py --help`
  for the full command list.

## Read state before acting

```bash
python scripts/m1_hil.py info
python scripts/m1_hil.py capture hil-screen.png
python scripts/m1_hil.py click down --count 2
python scripts/m1_hil.py click ok
```

`capture` writes both the PNG and its raw 1024-byte framebuffer. The automated
suite keeps raw frames only in memory and writes redacted artifacts that retain
only the title region. Inspect the PNG after navigation that changes scenes or
selections; do not assume a button sequence reached its intended screen.
Generated captures are validation artifacts and must not be committed.

Initialize the ESP32 without qMonstatek or the on-device menu:

```bash
python scripts/m1_hil.py init-esp32
```

This sends `ESP_INFO` with payload `01`, waits for capability probing, and then
reads device info. An empty `ESP_INFO` request remains a status query. If a
legacy recovery path is needed, `python scripts/m1_hil.py cli mtest 70 0` invokes
the on-device initialization command; it is a fallback, not the preferred path.

## STM32 firmware over native USB

Build first and flash the CRC-augmented image, not the plain linker output:

```bash
python scripts/m1_hil.py flash-host build/M1_Hapax_v<VERSION>_wCRC.bin
```

The tool performs `FW_UPDATE_START` (`0x42`), sequential 1024-byte
`FW_UPDATE_DATA` (`0x43`), `FW_UPDATE_FINISH` (`0x44`), and `FW_BANK_SWAP`
(`0x45`). The start payload carries image size and zero for the expected CRC so
the bootloader verifies the embedded CRC extension. It does not return until
flash verification succeeds and the bank swap is accepted. Wait for USB to
reappear, then run `info` and exercise the changed feature.

If the first data chunk times out after bank erase, do not send `FINISH` and do
not retry random offsets. Reboot with `python scripts/m1_hil.py reboot`, wait for
the clean USB RPC session, and rerun the complete `flash-host` command.

## ESP32 app image staging and native OTA

Build the sibling `m1-esp32-brain` project, then stage its app-only image:

```bash
python scripts/m1_hil.py stage-esp32 ../m1-esp32-brain/build/m1-esp32-brain.bin
```

For that standard filename, the tool stages `app_m1-esp32-brain.bin` at the SD
root. The `app_` prefix selects native app-slot OTA. Use `--name` for another
plain `.bin` filename and `--drive` if the M1 mass-storage drive is not `D:/`.
The tool:

1. Sends `SD_UNMOUNT` (`0x3B`) and closes the serial port. USB disconnect at this
   point is expected; a timeout waiting for its ACK is tolerated.
2. Copies the image through USB mass storage, flushes it with `fsync`, and reads
   it back byte-for-byte.
3. Writes an MD5 sidecar containing exactly 32 uppercase hexadecimal bytes with
   no trailing newline, then flushes and verifies the sidecar.
4. Dismounts the host volume without forcing it, then sends `SD_MOUNT` (`0x3C`)
   from a fresh RPC session and waits for acknowledgment before reporting success.

On the M1, choose **Settings → ESP32 update → Image File** and select the staged
`.bin`. Validation proceeds directly to **Flash/Cancel**; choose **Flash** to begin.
File browsers list directories before files; verify the highlighted filename with a
capture instead of hard-coding a navigation count.

A full `factory_*.bin` still uses the ROM UART flasher for recovery or the
one-time dual-slot partition migration. An `app_*.bin` uses
`SYS_OTA_BEGIN/DATA/END` on brain v1.6.0+. The host finishes the OTA RPC before
sending one `SYS_RESET`; it must not enter the ROM reset path for a native OTA.

Wait for **Update complete!** and read `info`. If the ESP32 remains offline after
the normal update wait, reboot the M1 once, wait for USB, and run `init-esp32`
before diagnosing an image failure. Never flash a replacement over an
unclassified failure without preserving the evidence.

## Validation discipline

- Keep a record of the image hash, device version, screen result, and any RPC
  status. A screen saying “Connected” is not proof of DHCP or network access.
- Exercise the actual feature, including stop/re-entry where applicable. Builds,
  imports, and successful button injection alone are not HIL validation.
- State environmental limitations explicitly. An unavailable AP, no BLE peer,
  or no CSI-producing traffic is not a passing feature result.
- Remove temporary screenshots, raw framebuffers, and local helper copies before
  committing. Keep only the reusable tool and project documentation.
- Treat every screen, framebuffer, log, report, and device response as
  potentially sensitive. Never emit personal ambient information in chat, test
  output, committed fixtures, or PR content. Use generic descriptions and
  synthetic placeholders; redact before sharing and do not repeat exposed values
  while describing the redaction.

## Automated single-device suite and PR results

Run the registered smoke tests from the repository root:

```bash
python scripts/m1_hil_test.py --list
python scripts/m1_hil_test.py --test wifi-airtime
```

An unfiltered `python scripts/m1_hil_test.py` is a full regression and should run
only when specifically requested or recommended, never as the default for a
localized change.

### Choose the smallest relevant test

Registering a feature in a recursive audit does not require running that audit.
Use a focused case for localized behavior. Reserve recursive audits for
menu-tree restructuring, shared navigation/lifecycle changes, multiple affected
destinations, or broad regression risk. Do not duplicate a transition in both a
focused case and a recursive audit.

| Change | HIL to run |
|--------|------------|
| Pure logic, parser, decoder, or other host-testable code with no hardware-path change | Relevant host suites only; HIL is unnecessary. |
| One scene, setting, or menu destination | Its focused registered case; otherwise a bounded entry/BACK/re-entry check and the affected transition. Do not run the whole module audit. |
| Multiple affected destinations, reordered indices, or shared navigation/lifecycle semantics | The affected recursive audit plus only focused cases for behavior it cannot verify. |
| Shared helper with identical callers | One representative caller; add another only for materially different lifecycle or event-loop behavior. |
| Shared queue, transport, reboot, or memory behavior | Relevant focused cases; use a module or full default suite only for demonstrated cross-cutting risk. |
| Visual-only UI work | Targeted visual HIL that observes the changed pixels or frames; a toggle or responsiveness audit alone is insufficient. |
| RF-active transmission | Opt-in `tx-menu-audit`, `subghz-flex4-tx-rx`, or `ble-spam` only when that path changed or explicit RF validation is authorized. |

Use `--list` to choose exact IDs and repeat `--test <id>` for a small set. Run
each affected case once per candidate firmware, not repeatedly for unchanged
code. The unfiltered default suite is intentional broad validation, not the
default for a localized feature. Resume checkpoints after a failure; do not use
`--fresh` unless a complete rerun is intentional. Full recursive audits are not
a merge requirement: only an observed `PASS` checks a box, while `FAIL`, `SKIP`,
and unrun cases remain unchecked. External-dependent functionality needs a
documented limitation, not a broad audit that proves only responsiveness.

Recursive audits cover destinations and lifecycle, not exhaustive protocol
matrices. The default `subghz-menu-audit` runs only CAME Atomo (static) and
KeeLoq (rolling-code) Add Manually editors plus the shared field-editor chain.
Do not run all 20 protocol editors for modem, pager, or unrelated Sub-GHz
changes; host decoder/encoder suites own per-protocol correctness. Set
`M1_SUBGHZ_FULL_ADD_MANUALLY=1` only when the full matrix is specifically
requested or a shared protocol-specific editor change makes it relevant.

The active `ble-spam`, `tx-menu-audit`, `subghz-flex4-tx-rx`,
`subghz-cli-carrier`, `c3-firmware-flash`, and `subghz-weather-station-rx` cases, plus the
external-fixture `subghz-weather-station-rx` case, run only when selected
explicitly with `--test`; they are excluded from default runs and unfiltered PR
updates. `c3-firmware-flash` requires local C3 and Hapax CRC-augmented images in
`M1_C3_FIRMWARE` and `M1_HAPAX_FIRMWARE`; it verifies C3's inactive-bank CRC,
boots C3, and restores Hapax in a `finally` path. `subghz-flex4-tx-rx` performs authorized RF TX at both
rates and then an on-target digital decode loopback; the Si4463 is half-duplex,
so this is not self-RF reception or independent off-air validation. Recursive
menu audits checkpoint each passed destination under `build/hil-results/`.
Rerun the same command after a failure to resume at the first unfinished
destination. Use `--fresh` only when deliberately ignoring checkpoints and
rerunning the full audit. Changes to an audit or its shared helpers invalidate
that audit's older checkpoints without invalidating unrelated audits.

Add `--ux-audit` to any recursive audit to record only visual-geometry findings
(inverted headers, missing separators, and solid bottom bars) in
`build/hil-results/<test-id>-ux.json`. Framebuffer contents are never persisted.
Treat findings as source-review candidates, not automatic failures.

The suite reboots each case into a known home screen, uses only one M1 and
native USB RPC, checks entry/exit/re-entry and responsiveness, and stops active
features before finishing. Main-menu readiness checks the static M1 logo/menu region,
excluding battery percentage and charging pixels so font or power-state changes do not
invalidate navigation coverage. The default cases need no AP, BLE peer, second M1,
qMonstatek, internet service, or manual intervention. Captures, JSON, and PR Markdown
are written under the ignored `build/hil-results/` directory. Hardware absence
or a missing dependency produces unchecked `SKIP` results and a successful exit;
it is never a CI or merge blocker. An observed test failure returns nonzero so
the regression is visible, but still does not make HIL a required cloud check.

Every suitable new hardware scenario must add a registered case with a stable
ID, deterministic setup, bounded waits, assertions, and cleanup. Use no external
fixture unless one is explicitly documented and guaranteed, as for the live
Weather Station case. Keep reporting logic covered by ordinary `unittest`; do not
run HIL in cloud CI. Unsuitable scenarios need a documented reason in the PR
instead of a flaky or manual-only registered test.

`rfid-rpc-emulate` covers two typed plus one RAW saved-key RPC emulation session, typed write sequencing, automatic/PSK bounded reads, active-state/mode and malformed-file rejection, fixture cleanup, and re-entry without claiming a physical tag write or independent off-air reception.

`nfc-rpc-emulate` covers two 10-byte-UID saved-card RPC load/start/stop cycles with SAK `0x08` and Type 4 + NFC-DEP `0x60`; the second fixture includes saved ATS interface and historical bytes. It checks active-state and malformed-file rejection, fixture cleanup, and re-entry without claiming external-reader interoperability or observing the emitted ATS. `nfc-cli-emulate` covers positional, `-f`, and `--file` NFC-A sessions plus NFC-V, SLIX, and synthetic 231-page NTAG I2C saved-card sessions with signature/counter/tearing metadata, plus a password-protected NTAG213 with UID-mirror/AUTH0/PROT/CFGLCK/PWD/PACK configuration, all with cleanup and without external-reader reception claims.

`nfc-bip-info` loads a synthetic Classic 1K card, opens summary/top-up/charge pages with newest-first history, and removes the fixture. `nfc-charliecard-info` loads a synthetic Classic 1K card, opens summary, dates, and rotated transaction history, advances selection, and removes the fixture. `nfc-kazan-info` loads a synthetic Classic 1K card, opens tariff summary and validity/last-trip pages, and removes the fixture. `nfc-gallagher-info` loads a synthetic Classic 1K card, opens decoded credential Info, and removes the fixture. `nfc-zolotaya-info` loads a synthetic Classic 1K card, opens balance/refill/trip/details pages, and removes the fixture. `nfc-zolotaya-online-info` loads a synthetic Online card, opens card/tariff/region Info, and removes the fixture. `nfc-skylanders-info` loads a synthetic sector-zero key and figure ID, stages the name resource only when absent, opens name/ID Info, and removes temporary fixtures. `nfc-disney-infinity-info` loads a synthetic seven-byte UID and SHA-1-derived key, opens Info, and removes the fixture. `nfc-saflok-info` loads a synthetic encrypted record, opens identity/access/start/expiry pages, and removes the fixture. `nfc-opal-info` verifies the exact summary framebuffer, opens journey Info, and removes the fixture. `nfc-smartrider-info` loads a synthetic Classic 1K card, opens summary and trip history, advances the selected trip, and removes the fixture. `nfc-cli-mfu` checks block read/write argument rejection, two no-card sessions, cleanup, and subsequent RPC without a physical-write claim. `nfc-cli-field` performs two field reads and a subsequent CLI RPC while accepting either ambient result and requiring complete detector cleanup. `nfc-cli-apdu` rejects malformed input and checks automatic/4A/4B/15 APDU no-card failure, cleanup, and subsequent RPC without claiming a live card response. `nfc-cli-scanner` checks plain/tree no-card protocol reports and subsequent RPC without recording card identifiers. `nfc-cli-raw` checks NFC-A/B/F/V raw CRC/select/timeout arguments, six no-card sessions including keep/reuse/cleanup, and RPC recovery without claiming live reception or verifying field state; raw card/reader interoperability requires compatible fixtures. `nfc-cli-dump` checks protocol/key arguments and no-card dump timeouts, malformed input, fixture preservation, and subsequent RPC without claiming a live card save. `nfc-cli-emulate` covers seven saved-card listener sessions and cleanup without claiming external-reader reception.

Every menu feature must also appear in its module's recursive audit. Whenever a
change could have altered menu coverage or behavior, inspect and update that
audit even if the change was not intended to affect UI. Safe entry/exit coverage
is the minimum even when full functionality needs a peer, AP, card/tag, or
decoded signal. See `documentation/hil_menu_coverage.md` for the menu-to-case
mapping and new-destination checklist.

When writing or reviewing a PR, verify that the audit changed whenever its
coverage could have changed, and always suggest the exact relevant case IDs
from that guide, including during review-only work. Select those IDs with
`--test`; add `--update-pr` only after choosing them rather than defaulting to
an unfiltered full run. Add the unchecked IDs to the PR HIL section when
authorized; otherwise put the suggestion in the review. Never invent IDs, mark
unrun cases as passed, or edit a remote PR without permission.
Sub-GHz has eighteen registered receiver cases: `subghz-cli-rx` (two bounded no-fixture CLI listeners, argument rejection, and subsequent RPC without a live-decode claim), `subghz-cli-rx-raw` (two bounded RAW listeners without logging ambient samples), `subghz-read-raw-start`
(fresh entry/re-entry in Start/REC mode), `subghz-fsk-tuner-stability`
(FM238 Timing Tuner with the original setting restored), independent clean-boot
Read checks for every other general modem profile (`subghz-am270-rx`,
`subghz-am650-rx`, `subghz-fm476-rx`, `subghz-fm12k-rx`,
`subghz-msk100k-rx`, `subghz-gfsk10k-rx`, Ford's `subghz-fm24k-rx`, and
`subghz-hondafm-rx`), `subghz-pager-profiles` (all six pager RX profiles entered in sequence, with
picker and receiver identity checks plus cleanup; no live RF decode claim), `subghz-smart-scan-config` (toggle/restore
plus clean Read exit), `subghz-read-hopper` (empty-cache frequency progression,
exit/re-entry, and original-setting restoration),
`subghz-proto-pirate-recovery` (two bounded entry/file-browser-cancel cycles
without starting a search), `subghz-weather-station-rx` (live decode, RPC, exit,
and re-entry with the guaranteed local weather fixture), and
`subghz-tpms-lifecycle` (receiver configuration, exit, and re-entry; no live RF
decode claim). Select Proto Pirate recovery for Fiat/HiTag2 recovery scene
changes; full key searches remain host-tested and are not routine HIL. The
recursive `subghz-menu-audit` also covers
Protocol Filter, which is Config row 12 and must be identity-checked before a
pass is recorded, and the dedicated Pager Config scene. Profile and tuner cases restore the original modulation in a
`finally` path from Config, Read, or the tuner. A navigation/connection failure
triggers a bounded reboot/reconnect and retries restoration from Main; injected-
failure `unittest` coverage exercises both cleanup paths. The hopper case compares title-region CRCs so
RSSI changes cannot count as hops and captures a fresh baseline after enabling
hopping and again after re-entry. Read Raw uses the action-bar CRC to reject
Loaded/Send startup regressions. The opt-in Weather case runs only when explicitly
selected and assumes one local station is available unless explicitly instructed
otherwise. Each mode requires an empty-history observation followed by a selected
decoded-list row on two consecutive in-memory frames, preventing stale history from
passing the hopping-on phase. It verifies reception with Config Hopping both disabled
and enabled, always restores the original setting after reading it, and checks bounded receiver and
parent-menu identities on entry, return, exit, and re-entry. It never
invokes the generic capture/redacted-artifact path and reports only generic
receiver/decode/pass/fail outcomes. Never log or persist station protocol, ID,
channel, measurements, RSSI, frequency, pulse timings, or raw display data.
Smart ID handoff and live Honda V1/Kia decoding need an external transmitter
and must use a bounded guided validation, not an automated single-device case.
`settings-text-size` cycles all three visible text-size frames, verifies the selected overflowing Medium Settings label animates without additional input, and restores the original setting; `settings-power-reboot-visual` checks the exact Reboot confirmation text region after the shared-font consolidation, accepts the expected USB disconnect during the reboot request, then verifies reconnect and subsequent RPC. The opt-in `stm32-ota-catalog` and `esp32-ota-catalog` cases require a live WiFi connection and GitHub access. They open Hapax and SiN360 release lists and cancel before downloading. Each source is temporarily limited to one release to avoid unrelated paginated history, with one bounded reconnect/retry and exact source-file restoration. Missing hardware remains a SKIP; an observed catalog or network failure must remain a failed/unrun result rather than becoming a pass.

`ir-cli-rx` checks bounded decoded reception and subsequent RPC. `ir-learn-cancel` checks main Learn entry/cancel/re-entry without claiming live RAW capture. `ir-custom-move` stages three synthetic custom buttons, moves the first to the last through the destination picker, verifies file order, exercises held Send release, and removes the fixture. `ir-raw-tx` covers click and RPC-held saved-RAW transmission, repetition beyond one frame, release, and RPC recovery. The recursive audit also covers Move cancellation and the shifted Delete action. `ir-cli-decode` converts a synthetic NEC RAW fixture, verifies the parsed output file and console-only decode, rejects identical input/output paths, and removes both fixtures without RF activity.

`external-game-apps` launches all fourteen bundled external apps and rejects the observed missing-symbol error frame, checks CAN
Sniffer start/stop/re-entry and Send Frame/Saved lifecycle without transmitting,
checks native RPC while Meshtastic still owns USART1, then stages a temporary
root-installed legacy app and verifies its category, launch, BACK, and deletion.
It requires those bundled app assets on the SD card; `misc-menu-audit` covers the
built-in Games and Apps entries without executing user scripts or apps.

PR descriptions carry specific unchecked cases between `M1_HIL_RESULTS`
markers. Before marking a draft ready/non-draft, strongly recommend running only
the affected cases locally and recording the results. With the user's connected
M1 and explicit permission to modify the remote PR, an agent can run:

```bash
python scripts/m1_hil_test.py --test <case-id> --update-pr <PR_NUMBER>
```

This uses the authenticated `gh` CLI, preserves the rest of the PR body, and
replaces only the marked result block. If markers are absent, it appends the
standard HIL section. Only `PASS` checks a box; `FAIL`, `SKIP`, and unexecuted
cases remain unchecked. Review the generated `build/hil-results/pr-hil-results.md`
when remote editing is not authorized. Never convert a skipped or unrun case
into a pass to satisfy a checklist.
