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
| Sub-GHz, including Analyzer, saved/MoreRAW, Add Manually, Remote, and Bind | `subghz-menu-audit` includes Proto Pirate receiver Config and pager action/receiver/config and compose/review/cancel, but only CAME Atomo and KeeLoq Add Manually representatives by default; full 20-editor matrix requires `M1_SUBGHZ_FULL_ADD_MANUALLY=1` and an explicit reason | `subghz-cli-tx` for parsed Princeton CLI TX, watchdog-serviced completion, Ctrl+C cancellation of a long repeat, temporary-file cleanup, and repeated RPC on an authorized channel; `subghz-cli-tx-file` for saved key, repeated Flipper RAW, and direct native NOISE CLI TX with fixture/temp cleanup; `subghz-rpc-tx` for native RPC load/press/release, active-state rejection, malformed-file rejection, cleanup, and re-entry; `subghz-decode-raw` for offline Princeton RAW decode, repeat reporting, fixture cleanup, and Protocol Filter restoration; `subghz-cli-rx` for continuous no-fixture CLI listening, Ctrl+C, repeated invocation, and subsequent RPC without a live-decode claim; `subghz-cli-rx-raw` for continuous signed RAW samples with Ctrl+C and without logging ambient timings; opt-in `subghz-cli-carrier` for malformed-input rejection, continuous carrier RX and authorized 433.92 MHz CW TX with Ctrl+C, radio cleanup, and subsequent RPC without an off-air reception claim; opt-in `subghz-cli-chat` for one-shot and typed packet TX, continuous RX, Ctrl+C, and RPC recovery without a peer claim; `subghz-cli-encrypt` for both M1 AES-256-CBC file commands, caller-IV verification, invalid/missing input, cleanup, and subsequent CLI RPC; `subghz-proto-pirate-scan-config` for hopping and Smart Scan; `subghz-hondafm-rx` for HondaFM; `subghz-fm24k-rx` for Ford FM24K; `subghz-pager-profiles` for all six pager RX profiles; `subghz-proto-pirate-recovery` for recovery entry/cancel/re-entry; opt-in `subghz-weather-station-rx` for guaranteed-fixture live Weather decode, RPC, exit, and re-entry; `subghz-tpms-lifecycle` for TPMS receiver configuration, exit, and re-entry without an RF decode claim; opt-in `tx-menu-audit` covers POCSAG/FLEX2 TX completion on an authorized ISM test channel, without off-air decode claims; opt-in `subghz-flex4-tx-rx` covers authorized FLEX4 RF TX plus on-target digital decode, not self-RF reception |
| RFID, all manual protocols, utilities, and saved actions | `rfid-menu-audit` | `rfid-read-stability` for normal Read/Pet Scanner dwell in a tag-free setup; `rfid-raw-ask-capture` and `rfid-raw-psk-capture` validate five-second RAW files and remove them, without claiming independent tag decoding; `rfid-raw-emulation` validates 7,201-pulse Saved RAW load, TX bank refill/start/BACK/re-entry, Info, and cleanup with a synthetic fixture, without off-air decode claims; `lfrfid_raw_emulate` host coverage verifies idle insertion instead of stale-bank replay during delayed refill and final-partial-bank rewind; `rfid-write-password-cancel` checks Write + Password entry/cancel/re-entry without a tag write, while physical password/read-back validation requires a writable T5577 fixture; `rfid-cli` covers Momentum read aliases, typed/RAW emulation, RAW existing-file protection, Ctrl+C capture retention, and synthetic analysis, typed write lifecycle, Ctrl+C no-card reads, temporary-file cleanup, and subsequent RPC without a physical-card claim; `rfid-rpc-emulate` covers two typed plus one RAW saved-key RPC emulation session, typed write sequencing, automatic/PSK bounded reads, invalid-state/mode and malformed-file rejection, and cleanup without a physical-write or independent RF-reception claim |
| NFC, Extra, NDEF, manual card types, saved and card actions | `nfc-menu-audit`; live iClass transport/result and Ultralight C 3DES/dictionary validation need compatible cards, ULC authenticated reader/listener TX needs a compatible reader and card fixture, NTAG I2C sector-select reader interoperability needs a compatible external reader, physical Type 2/Type 4 NDEF and saved-dump restore writes need a compatible writable card, live NTAG4xx detection and Classic/Plus encrypted-parity authenticated reads need compatible cards; live DESFire application/file discovery and custom-key authentication need a populated DESFire card, and reader capture/offline recovery needs a compatible reader plus card, recorded as functional skips | `nfc-read-stability` for cancellation without stale completion, module exit, and re-entry without a card; `nfc-ndef-key-editor` for URL confirmation and flexible Key entry/cancel/re-entry without a tag write; `nfc-desfire-info` loads a synthetic two-application saved card with 64-byte standard and two-record payloads, checks metadata/security/files/app-keys/data paging and application selection, and removes the fixture; `nfc-desfire-key-editor` checks custom-key entry/cancel/re-entry without a card; `nfc-desfire-read-cancel` covers default-key Read entry/BACK/re-entry and RPC without a card; `nfc-xiaomi-auth-cancel` covers Xiaomi action entry/BACK/re-entry without authenticating a tag; `nfc-type4-read-cancel` covers Type 4 Read entry/BACK/re-entry without a card; `nfc-emv-read-cancel` covers EMV Read entry/BACK/re-entry without a card; `nfc-ntag4xx-read-cancel` covers NTAG4xx Read entry/BACK/re-entry without a card; `nfc-felica-read-cancel` covers FeliCa Read entry/BACK/re-entry without a card; `nfc-st25tb-read-cancel` does the same for ST25TB; `nfc-slix-read-cancel` covers SLIX Read entry/BACK/re-entry without a card; `nfc-mfc-plus-read-cancel` does the same for MIFARE Plus; `nfc-nfcv-read-cancel` covers generic ISO15693-3 Read entry/BACK/re-entry without a card; `nfc-3a-read-cancel`, `nfc-3b-read-cancel`, `nfc-4a-read-cancel`, and `nfc-4b-read-cancel` cover the ISO14443 base-protocol read lifecycles without cards; `nfc-ntag4xx-info` loads a synthetic 29-byte NTAG424 DNA version including the optional fab-key byte, opens model Info, and removes the fixture; `nfc-st25tb-info` loads a synthetic X4K with 128 blocks and System OTP Block, opens model Info, and removes the fixture; `nfc-slix-info` loads a synthetic Momentum-order SLIX2 UID, 32-byte signature, privacy/capability fields, all five password fields, NXP protection/lock fields, block-security metadata, and DSFID/AFI/IC Reference, opens model Info, and removes the fixture; `nfc-mfc-plus-info` loads a synthetic Momentum Plus X SL2 file through Classic blocks and removes the fixture; `nfc-mfc-plus-ats-info` does the same for SL1 with interface-byte-bearing ATS; `nfc-mfc-plus-ev-info` loads an EV1 SL3 PICC Version and removes the fixture; `nfc-t4t-ndef-info` loads repeated NDEF lines across a 16-byte boundary and removes the fixture; `nfc-nfcb-info` loads a synthetic Momentum ISO14443-4B ATQB metadata and NDEF fixture, opens activation Info, and removes it, while live ATTRIB/APDU validation requires a compatible card; `nfc-emv-info` loads a synthetic Momentum EMV file with cardholder/application/PAN/AID/AIP/country/currency/date/PIN fields, opens application and transaction Info pages, and removes it, while live PPSE/GPO/record validation requires a compatible card; `nfc-mfc-restore-cancel` checks Classic restore confirmation/BACK without a card write; `nfc-st25tb-restore-cancel` does the same for typed ST25TB; `nfc-nfcv-restore-cancel` covers a password-bearing, write-protected SLIX2 restore confirmation/BACK without a tag write; `nfc-felica-restore-cancel` covers FeliCa restore confirmation/BACK without a card write; `nfc-felica-emulate-cancel` loads a synthetic saved card, starts SENSF emulation, cancels it, and removes the fixture, while reader read/write TX requires compatible hardware; `nfc-aic-info` loads a synthetic FeliCa Lite-S ID block and encrypted S-PAD, stages the table asset only when absent, verifies exact vendor and access-code/serial/valid-CRC screens plus five-page navigation, and removes temporary fixtures, while physical AIC reception requires a compatible card; physical restores need compatible writable cards; `nfc-trt-info` loads a synthetic TRT ticket with balance/sale date and opens parsed Info before cleanup; `nfc-mykey-info` loads a synthetic X4K MyKey with production, credit, and two history records, checks both Info pages and record selection, and removes the fixture; `nfc-csc-info` loads a synthetic Classic 1K CSC balance/top-up card, opens parsed Info, and removes the fixture; `nfc-hworld-info` loads a synthetic H World VIP card with room and check-in/expiry data, opens parsed Info, and removes the fixture; `nfc-metromoney-info` loads a synthetic Metromoney card with a 12.37 GEL balance, opens parsed Info, and removes the fixture; `nfc-washcity-info` loads a synthetic seven-byte-UID WashCity card with a 12.34 EUR balance, opens parsed Info, and removes the fixture; `nfc-microel-info` loads a synthetic Microel card with a UID-derived key and current/previous credit, opens parsed Info, and removes the fixture; `nfc-mizip-info` loads a synthetic MiZIP card with the alternate credit selector active, opens parsed Info, and removes the fixture; `nfc-hi-info` loads a synthetic HI card with key B and a seven-byte UID, opens parsed Info, and removes the fixture; `nfc-hid-info` verifies the exact 26-bit credential Info framebuffer and removes the fixture; `nfc-aime-info` loads a synthetic Aime card with access code and checksum, opens parsed Info, and removes the fixture; `nfc-two-cities-info` loads a synthetic 4K Two Cities card with Plantain/Troika numbers and balances, opens parsed Info, and removes the fixture; `nfc-banapass-info` loads a synthetic Banapass access card, checks both Info pages, and removes the fixture; `nfc-umarsh-info` loads a synthetic Umarsh card with terminal, balance, and packed dates, checks both Info pages, and removes the fixture; `nfc-myki-info` loads a synthetic DESFire Myki file with a Luhn check digit, opens parsed Info, and removes the fixture; `nfc-itso-info` loads a synthetic ITSO file with card text and a 1997-based expiry, opens parsed Info, and removes the fixture; `nfc-opal-info` verifies the exact packed-record summary framebuffer, opens the journey label page, and removes the fixture; `nfc-all-in-one-info` loads a synthetic All-In-One card with serial and rides left, opens parsed Info, and removes the fixture; `nfc-smartrider-info` loads a synthetic Classic 1K card, opens summary and sorted trip history, advances selection, and removes the fixture; `nfc-bip-info` loads a synthetic Classic 1K card, opens summary/top-up/charge pages with newest-first history, and removes the fixture; `nfc-charliecard-info` loads a synthetic Classic 1K card, opens summary, dates, and rotated transaction history, verifies exact Adult summary and Davis gate-name screens, advances selection, and removes temporary fixtures; `nfc-kazan-info` loads a synthetic Classic 1K card, opens tariff summary and validity/last-trip pages, and removes the fixture; `nfc-gallagher-info` loads a synthetic Classic 1K card, opens decoded credential Info, and removes the fixture; `nfc-zolotaya-info` loads a synthetic Classic 1K card, opens balance/refill/trip/details pages, and removes the fixture; `nfc-zolotaya-online-info` loads a synthetic Online card, opens card/tariff/region Info, and removes the fixture; `nfc-skylanders-info` loads a synthetic sector-zero key and figure ID, stages the name resource only when absent, opens name/ID Info, and removes temporary fixtures; `nfc-disney-infinity-info` loads a synthetic seven-byte UID and SHA-1-derived key, opens Info, and removes the fixture; `nfc-saflok-info` loads a synthetic encrypted record, opens identity/access/start/expiry pages, and removes the fixture; `nfc-saflok-ulc-info` loads a checksum-valid synthetic UL-C record, checks the same four pages, and removes the fixture; `nfc-clipper-info` loads a synthetic 512-byte indexed ride history, stages label resources only when absent, verifies the exact BART/Colma/Daly City history screen and ride selection, and removes temporary fixtures; `nfc-plantain-info` loads a synthetic 4K purse/refill/two-ticket card, stages the station resource only when absent, checks four pages, and removes temporary fixtures; `nfc-ventra-info` loads a synthetic ticket with hard/soft expiry and two ordered transactions, checks both pages, and removes the fixture; `nfc-troika-info` loads a synthetic 4K card with Mosgortrans layouts 2, 6, and A, checks Metro/Ediny/TAT pages, and removes the fixture; `nfc-social-moscow-info` loads a Luhn-valid identity with OMC and two transport records, checks all three pages, and removes the fixture; `nfc-szppk-info` loads a synthetic dual-ticket 4K card, stages its station resource only when absent, checks both pages, and removes temporary fixtures; `nfc-cli-field` covers two bounded field reads and subsequent RPC without asserting ambient field state; `nfc-cli-apdu` rejects malformed input and checks automatic/4A/4B/15 APDU no-card failure, cleanup, and subsequent RPC without claiming live card responses; `nfc-cli-mfu` checks info/read/write argument rejection, no-card cleanup, and subsequent RPC without a physical-read/write claim; `nfc-cli-scanner` checks plain/tree no-card protocol reports and subsequent RPC without recording card identifiers; `nfc-cli-raw` checks NFC-A/B/F/V raw CRC/select/timeout arguments, six no-card sessions including keep/reuse/cleanup, and RPC recovery without claiming live reception or verifying field state; `nfc-cli-dump` checks protocol/key arguments and no-card dump timeouts, malformed input, fixture preservation, and subsequent RPC without claiming a live card save; `nfc-cli-emulate` covers positional, `-f`, and `--file` NFC-A sessions plus NFC-V, SLIX, and synthetic 231-page NTAG I2C saved-card listener sessions with Momentum signature/counter/tearing metadata, plus a password-protected NTAG213 with UID-mirror/AUTH0/PROT/CFGLCK/PWD/PACK configuration, and cleanup without an external-reader claim; `nfc-rpc-emulate` covers two 10-byte-UID saved-card RPC load/start/stop cycles with SAK `0x08` and Type 4 + NFC-DEP `0x60`, invalid-state and malformed-file rejection, and cleanup without a reader-fixture claim; `nfc-rpc-read` checks malformed-input rejection, two bounded read responses, and subsequent RPC without a physical-card claim; `nfc-rpc-apdu` checks malformed input and automatic/4A/4B/15 no-card cleanup without claiming live responses; `nfc-ulc-key-store` and `nfc-mfc-key-store` cover synthetic key add/view-or-select/delete, unrelated-line preservation, and cleanup, with mutation skipped if personal user dictionaries exist |
| Infrared, GPIO/CAN, Games, BadUSB, and Apps | `misc-menu-audit` | `ir-cli-decode` converts a synthetic NEC RAW fixture to a parsed file, verifies its contents and console-only decode, rejects identical paths, and removes both fixtures; `ir-cli-rx` verifies continuous decoded/RAW reception with same-connection Ctrl+C, BACK-compatible cleanup, argument rejection, and subsequent CLI RPC without a live-decode claim; `ir-cli-universal` verifies unique aggregate signal listing, unavailable-remote rejection, bounded SD readiness, and synthetic fixture cleanup; `ir-cli-universal-tx` rejects unsafe names and transmits a two-signal synthetic brand through shared Send All completion/cleanup; `ir-cli-tx` rejects malformed input and exercises parsed `ir tx`, short and 512-sample RAW `ir tx`, plus legacy `mtest 40` TX, bounded cleanup, and subsequent RPC without an external receiver; `ir-learn-cancel` checks main Learn entry/cancel/re-entry without claiming live RAW capture; `ir-debug-rx` checks Debug RX entry/BACK/re-entry and RPC health without claiming live capture; `ir-custom-move` moves the first of three synthetic custom buttons to the end and verifies file order; the recursive audit covers Move cancellation and the shifted Delete action; it also opens Create Remote's slot-action picker in Medium, verifies the overflowing Learn label animates without input, cancels without saving, and restores the original text size; `ir-raw-tx` sends a synthetic 512-sample saved RAW file through click and RPC-held Replay, verifies repetition beyond one frame, release, and RPC recovery; `ir-custom-move` also covers held Send release after ordering; `ir-rpc-tx` covers native load, name/index held and one-shot parsed/RAW TX, invalid-state/name/index rejection, fixture cleanup, and final PING health without an external-receiver claim; `external-game-apps` launches all fourteen bundled external apps and rejects the observed missing-symbol error frame, checks CAN Sniffer start/stop/re-entry and Send Frame/Saved lifecycle without transmitting, checks RPC while Meshtastic remains open, then stages, launches, and removes a legacy root-installed app; bundled app assets are required |
| WiFi, Target, Net Scan, General, 802.15.4, and Peer Link | `wifi-menu-audit` | `wifi-airtime`, `wifi-peer-link`, `wifi-boot-autoconnect` |
| Bluetooth, sniffers, spam, detectors, GATT, Bad-BT, and saved devices | `bluetooth-menu-audit` | `ble-signal-finder`, `ble-gatt-discovery`, `ble-airtag-monitor`, `ble-spam` |
| Settings, LCD, Storage, Power, STM32/ESP32 update screens, Bluetooth Direct | `settings-menu-audit` | `settings-show-keys`, `settings-text-size` for visible Small/Medium/Large cycling, selected overflowing-label animation, and restoration, `settings-text-scroll`; `settings-power-reboot-visual` verifies the exact Reboot confirmation text region using the shared large font, accepts the expected USB disconnect during the reboot request, then verifies reconnect and subsequent RPC; `stm32-sd-update-cancel` and `esp32-sd-update-cancel` validate selected-image handoff and BACK cancellation before flash; `esp32-stub-decode` runs the STM32 LZ4 known-answer self-test; `esp32-stub-upload` uploads the compressed stub, executes a flash-size query, and verifies native RPC recovery without writing flash; opt-in `stm32-ota-catalog` and `esp32-ota-catalog` reach Hapax and SiN360 release lists without downloading, temporarily limit unrelated history to one release, allow a bounded reconnect/retry, and restore the exact source configuration; `ota_assets` host coverage validates stored essential ZIP installation, safe paths, CRC aborts, malformed/compressed/truncated rejection, temporary-file cleanup, and archive removal, while live OTA asset download/install needs network access; opt-in `c3-firmware-flash` for C3 installation, boot verification, and Hapax restoration |
| Authorized transmit-only scenes across WiFi, Bluetooth, NFC, Infrared, and Sub-GHz | `tx-menu-audit` | — |

`wifi-boot-autoconnect` verifies the setting's persistence and restoration. The
connection outcome and its hourglass/WiFi/blank indicators on the main menu and
splash/home screen require an enabled primary network and a reachable access
point, so they are not covered by a self-contained HIL case.

`wifi-menu-audit` verifies Send Capture category entry and safe cancellation when a
transfer starts. An immediate return caused by no selected peer or shareable file is
reported as an explicit per-category skip rather than a navigation failure. WiFi path
navigation verifies each DOWN transition and retries a dropped event once within a bound
before declaring a failure. Target/Cycle AP accepts an identical single-BSSID frame and
checks selection, delegate return, and RPC health without requiring a visual re-entry.
The Sub-GHz Protocol Filter assertion normalizes only the single ignored-group count digit,
so persisted ignore settings do not invalidate destination identity.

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
