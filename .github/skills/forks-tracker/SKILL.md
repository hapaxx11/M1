---
name: forks-tracker
description: Public forks tracker (Monstatek, bedge117, sincere360, dagnazty and others) and the upstream merge policy explaining why Hapax does not merge from Monstatek. Load when auditing upstream/forks, comparing implementations, or deciding whether to cherry-pick a change.
---

# Forks Tracker & Upstream Merge Policy

> Extracted from CLAUDE.md. Load when auditing forks or evaluating an upstream cherry-pick.

### Upstream Merge Policy — Cherry-Pick, Don't Merge

As of **October 2026**, Monstatek/M1 upstream is **active again** (it published
`v0.8.1.0` as a fresh open-source release in Oct 2026 after being parked at
`v0.8.0.x` since mid-2024).  Even so, **we still do not merge Monstatek/M1
wholesale** — we cherry-pick.  Reasons:

1. **Divergence is too large.** Hapax has rewritten the build system (CMake + Ninja
   replacing STM32CubeIDE managed makefiles), added 60+ Sub-GHz protocols, a Flipper
   file compatibility layer (`lib/furi/`), CAN bus support, ESP32-C6 SPI AT integration,
   LF-RFID / NFC / IR Flipper import, and a full CI/CD pipeline. A blind merge would
   produce hundreds of conflicts with no benefit.
2. **Version scheme divergence.** Hapax owns `FW_VERSION_MINOR` (9) and `FW_VERSION_RC`.
   Monstatek's version numbering assumptions no longer apply.
3. **Cherry-pick, don't merge.** When Monstatek pushes a meaningful update, the
   correct approach is to **review the diff, cherry-pick relevant changes**, and adapt
   them to the Hapax codebase — not to merge the branch wholesale.

When Monstatek publishes further releases, re-evaluate by:
- Fetching `monstatek/main` and inspecting the diff against our `main`
- Cherry-picking any bug fixes or HAL updates that apply
- Bumping `FW_VERSION_MAJOR` only if upstream introduces a breaking API change

---

## Public Forks Tracker

Track all known public forks of Monstatek/M1 so agents can determine whether
a fresh analysis is warranted.  All timestamps are **UTC**.

### Known Forks

> **Naming note:** "C3"/"C3.12" below refers exclusively to bedge117's **STM32
> firmware** fork (`bedge117/M1`). It is unrelated to the ESP32-C6 coprocessor
> firmwares also authored by bedge117 — those are tracked and named separately
> as **CD3-AT** (`bedge117/esp32-at-monstatek-m1`, AT-command based) and **CD3**
> (`bedge117/m1-esp32-brain`, native binary RPC); see
> [`documentation/esp32_firmware.md`](../../../documentation/esp32_firmware.md#source-repository)
> and the [`esp32-coprocessor`](../esp32-coprocessor/SKILL.md) skill.

| Fork | Owner | Activity | Latest Commit (SHA) | Latest Commit Date (UTC) | Last Reviewed by Hapax | Notes |
|------|-------|----------|---------------------|--------------------------|------------------------|-------|
| [Monstatek/M1](https://github.com/Monstatek/M1) | Monstatek | Inactive (upstream) | `2af1f8a3` | 2026-10-03 02:21 | 2026-10-17 | Original upstream, active again with the v0.8.1.0 release. Cherry-picked: NFC/RFID read-result backlight wake (`664ec652`) and diagnostic battery CSV logger (`Battery/battery_log.c`, already present in Hapax). Not imported: cosmetic Sub-GHz TX Restricted restyle and upstream-private release-build hygiene. |
| [ChrisUFO/M1](https://github.com/ChrisUFO/M1) | ChrisUFO | **Active** | `dcfde872` | 2026-11-19 19:02 | 2026-12-08 | Divergent feature/stability fork. Cherry-picked: bounded SI4463 GPIO CTS wait. Boot-time CRC recovery, USB drop counters, settings, IR, and Sub-GHz work were reviewed; Hapax already covers the applicable pieces or uses a different architecture. Larger DFU, DMA, and credential changes remain independent proposals, not direct cherry-picks. |
| [cokyrain/M1](https://github.com/cokyrain/M1) | cokyrain | **Active** | `176b3f05` | 2026-11-12 09:54 | 2026-12-08 | Case-sensitive include fixes are already present in Hapax. Not imported: regional-band and default-frequency changes, which conflict with Hapax's newer radio configuration and need separate regulatory review. |
| [chadmiller/monstatek-m1-fw](https://github.com/chadmiller/monstatek-m1-fw) | chadmiller | Inactive | `88428660` | 2026-03-26 05:17 | 2026-12-08 | C3.12 derivative; its protocol, NFC, RTC, BadUSB, and stability content is already covered by the bedge117/Hapax lineage. No unique current port candidate. |
| [Farryan/M1-Custom-FW](https://github.com/Farryan/M1-Custom-FW) | Farryan | **Active** | `ccd4e4a5` | 2026-10-14 15:02 | 2026-10-18 01:28 | Custom parsers/diagnostics duplicate Hapax capabilities. ESP32-C6 SPI code is scaffolding (hard-coded 802.15.4 response, other commands empty ACKs, idle app loop), not a usable feature; no current port candidate. Revisit only a functional, tested feature that fills a Hapax gap, adapted to Hapax's existing transport. |
| [bedge117/M1](https://github.com/bedge117/M1) | bedge117 | Inactive | `41228460` | 2026-08-04 06:45 | 2026-08-09 | C3 enhanced firmware (now C3.164), the most actively-diverged fork and Hapax's primary cherry-pick source. Extensively reviewed across many 2026-07-24→2026-08-09 sessions; most headline C3 features (100+ Sub-GHz protocols, PicoPass, RPC file ops, offensive WiFi/BLE suite, external-app GPIO) are already present or superseded in Hapax. Cherry-picked fixes/features (see git history for per-commit detail, not reproduced here): bad-USB typing speedup; logdb/SDMMC/mutex/I2C stability fixes; self-flash EXTI-masking brick-risk fix; HW TRNG driver (`m1_rng.c`); FatFs reentrancy; LF-RFID UID-copy overflow fix; Amiibo master-key re-signing (MIT/public-domain sources, license documented in `README_License.md` §7); new games (Flappy, Coin Flip, RPS); Sub-GHz RAW replay full-waveform fix; USB-MSC/CDC/watchdog/field-detector stability hardening (bounded spins, TX abort, USB session-epoch NACK); `rpc_task`/SD-detection watchdog + self-heal. Deferred/rejected (do not re-propose without new information): Recovery FW build variant (`-DRECOVERY=ON`) — explicit owner decision, not a technical blocker; WiFi Hotspot NAT passthrough and BLE Direct (NUS) transport — architecturally complex, ESP32-firmware-dependent; ESP32 "SPI-slave brain" + ESP-NOW peer link and `game_peer_ttt` — Hapax owns a divergent ESP32 integration (see `esp32-coprocessor` skill), blind port would conflict; `game_tamagotchi` — RAM footprint exceeds M1 budget; Sub-GHz "full scene engine" — Hapax already has its own (see `subghz-protocols` skill); portrait/90° orientation mode — large cross-cutting UI rewrite, treat as its own scoped feature if wanted; 1-Wire API — no source exists in either fork to port; SWD peer-recovery tool — concept only, no code in either fork. |
| [sincere360/M1_SiN360](https://github.com/sincere360/M1_SiN360) | sincere360 | Inactive | `786b7c21` | 2026-05-09 03:29 | 2026-05-21 02:14 | v0.9 lineage — LCD settings, IR remote, screen orientation; Hapax's version scheme is derived from SiN360. Cherry-picked: NFC Amiibo/Switch HALT fix; binary SPI WiFi/BLE subsystem (`m1_wifi.c`, `m1_bt.c`); Google Fast Pair BLE spam; BLE HID (`m1_badbt.c`); `ble_gatt_discovery()` as `BtSceneGattDiscovery`. Not integrated: `m1_apps.c` ELF loader (Hapax's `m1_app_manager.c`/`m1_elf_loader.c` is superior); `lfrfid_protocol_extra.c` (not needed, Hapax has individual protocol files). |
| [dagnazty/M1_T-1000](https://github.com/dagnazty/M1_T-1000) | dagnazty (dag) | Inactive | `268d8ca1` | 2026-08-18 09:49 | 2026-09-04 05:36 | STM32 fork (T-1000) on bedge117/C3.12, using dag's ESP32 AT firmware (custom AT+M1* offensive-WiFi/BLE/Zigbee commands, see `documentation/esp32_firmware.md` for the AT table). Most dag features already in Hapax; cherry-picked: `wifi_survey_24g()`, AT+M1* CAP mappings, PMKID Grab scene, ESP32-C6 idle auto power-off (`esp32_idle.c/h`). Outstanding cherry-pick candidates from contributor romulofer (reviewed 2026-09-01, not yet ported): ~~**Sub-GHz Send Once/Repeat** toggle on the replay screen (PR#2, `a1f489c7`)~~ — reviewed 2026-09-03: already implemented (and superseded) by Hapax's Read Raw `raw_tx_repeat_mode` toggle + hold-to-repeat (`m1_subghz_scene_read_raw.c`, `m1_subghz_read_raw_state.h`); do not re-propose. ~~**Live RSSI bar** on the Sub-GHz record screen~~ — implemented: `subghz_rssi_bar_draw()` in Read Raw during Start (listen) and Recording; do not re-propose. ~~Deferred pending audit: Sub-GHz record once-per-boot leak fix (dag v0.3.0)~~ — reviewed 2026-09-04: not applicable; Hapax's scene-based Read Raw frees ring buffers on `stop_raw_rx()`, `scene_on_exit()`, and all error paths, and `sub_ghz_ring_buffers_init()` deinits at entry as a guard. Rejected: **M1↔M1 peer link** (`m1_link.c/h`, ~2600 lines, 915 MHz FSK peer messaging) — entangled with dag's divergent AT+M1LINK protocol; would require designing Hapax's own peer-link layer, treat as an independent feature if wanted. |
| [da-pingwing/M1_T-1000_RFID](https://github.com/da-pingwing/M1_T-1000_RFID) | da-pingwing | Inactive | `2d2aa2ca` | 2026-06-24 17:04 | 2026-07-21 00:30 | "Monstatek M1 RFID Patch" (GPL-3.0), patched on top of dag's T-1000; source of dag's LF RFID diagnosis/fixes (some already ported, e.g. `lfrfid_read_hw_deinit` clock-enable-before-deinit). Outstanding candidates (deferred, need hardware validation): TIM5 HW input-capture noise filter for read-hang on noisy cards; write-from-saved HardFault fix + read-back-timeout lock release; soft-DFU bootloader entry over USB CDC (niche). |
| [Nipahc/NipTek-M1](https://github.com/Nipahc/NipTek-M1) | Nipahc | Inactive | `cb6f6c42` | 2026-08-28 17:54 | 2026-09-02 01:36 | "NipTek M1" flavor built directly on stock Monstatek v0.8.0.2 (not on the bedge117/Hapax line). Cherry-picked: main-menu battery indicator (`draw_main_menu_battery()`). Not applicable: branding changes (fork-specific). Superseded: "Specter" passive NFC field detector — Hapax's `m1_field_detect.c` already covers this (and LF RFID ADC detection) as a superset. Not actionable: Amiibo-Flipper-format load-rejection investigation — Hapax's own amiibo re-signing loader already accepts Flipper-format NFC dumps. |
| [rgomez31UAQ/Monstatek-M1_STM32H573VIT6_Firmware](https://github.com/rgomez31UAQ/Monstatek-M1_STM32H573VIT6_Firmware) | rgomez31UAQ | Inactive | `217ca99b` | 2026-04-01 16:38 | 2026-12-08 | Stock firmware plus documentation, diagrams, and prebuilt binaries. No custom firmware source to import. |
| [steveAG/monstatek-m1](https://github.com/steveAG/monstatek-m1) | steveAG | Inactive | `2df97efc` | 2026-02-20 21:22 | 2026-04-02 03:21 | Mirror of stock at time of fork. No custom commits. |
| [fengjuan0/Monstatek-M1](https://github.com/fengjuan0/Monstatek-M1) | fengjuan0 | Inactive | `2df97efc` | 2026-02-24 03:45 | 2026-04-02 03:21 | Mirror of stock at time of fork. No custom commits. |
| [Zartharas/Monstatek_M1](https://github.com/Zartharas/Monstatek_M1) | Zartharas | Inactive | `4c77bb86` | 2026-06-05 06:30 | 2026-10-17 | Mirror of stock Monstatek history; no Hapax-specific firmware work found. |
| [RogueMaster/M1](https://github.com/RogueMaster/M1) | RogueMaster | Inactive | `38879744` | 2026-08-20 03:23 | 2026-12-08 | Branding/promo fork layered on bedge117's C3.12 line plus Monstatek build content. The only new change is README promotion; no original firmware code to cherry-pick. |
| [RocketGod-git/ProtoPirate](https://github.com/RocketGod-git/ProtoPirate) | RocketGod / The Pirates' Plunder | **Active** | `dc3446b9` | 2026-10-15 22:06 | 2026-10-22 | M1 has frame-identification decoders for all 19 automotive protocols: Honda Static/V1/V2, Ford V0/V1/V2, Kia V0/V1/V2/V3/V4/V5/V6/V7, Fiat V0/V1/V2, Renault V0/V1, Mazda V0, Subaru, and Chrysler V0 — plus PSA, Ford V3, and VAG. Both upstream searches are ported: PSA two-phase TEA and Renault V1 Hitag2 IV, including TX-after-recovery. **TX encoders ported** for PSA (types 0x23/0x36), Kia V6 (AES-128, keystore-gated), and VAG (AUT64 encrypt port + fixed TEA, all 4 frame types) via the `subghz_proto_pirate_encode` custom-encoder seam; capture save paths persist the per-protocol TX fields. Reviewed through 2026-10-15: subsequent commits are plugin UI/settings and reliability changes; no new M1-portable decoder/search candidate. Saved-capture match/update is ported (Receiver Info, dual-format, 50-count margin). All decoder ports are host-tested waveform suites with upstream wire-format encoder alignment; highlights: Kia V0 sub-types (Suzuki/Honda V0/Mitsubishi via `Type:`), keystore types 10/13 injection for Kia V3/V4/V5, Fiat V1 dual timing variants + 9-key BCM validation, Renault V0 and Chrysler V0 verbatim capture replay via `Key2:`/`Key_2:`, and capture-pipeline fixes (1.5–5 ms gap reopen, 1280-pulse buffer). Not yet ported: nothing decoder/app-level remains planned except upstream's plugin-UI extras — all decoder, app-feature, models-DB, and Remote Analyzer work is now ported (the Remote Analyzer is an SI4463-native redesign: pure host-tested detection core + tick-chunked async scene; on-device detection validation still outstanding). The models DB is ported (bounded v2 parser + "Models DB" scene mapping Flipper preset names to M1 SI4463 modulation presets; ships as `subghz_database/models_db/models.txt`). Renault Hitag2 full-key TX is available through verified imported UID keys or the existing seed-recovery path. |
| [Geofferey/Flipper-Momentum-Apps](https://github.com/Geofferey/Flipper-Momentum-Apps/tree/flex/pocsag_pager) | Geofferey | **Active** (Flipper app, not M1) | `8088355` (flex) | 2026-11-11 19:47 | 2026-12-10 | Flipper Pager with POCSAG/FLEX RX and TX, long-message joining, filtering, SD history, and FLEX time sync. Adapted: FLEX2 RX and framing, long-message joining, long capcodes, BCH correction, channel presets, POCSAG sync tolerance/erasures, and WDS-generated SI4463 profiles for all six app RX presets plus binary/synchronous TX. FLEX4 RX pairs serial clocked bits into dibits with bounded buffering and Pagers-group exclusion. POCSAG/FLEX2 TX uses the async binary path; FLEX4 3200/6400 TX uses a two-phase radio-clock-driven engine. Exact-address/kind filtering, atomic ten-entry SD history, and opt-in partial/full FLEX time sync are implemented. Outstanding: independent off-air pager validation needs an external fixture; the single time-division-duplex M1 cannot receive its own RF. |
| [donliggett/m1-meshtastic](https://github.com/donliggett/m1-meshtastic) | donliggett | Inactive (M1 companion app, not firmware) | `311e0316` | 2026-10-04 04:44 | 2026-10-29 06:51 | ZeroMesh/Flipper-derived Meshtastic `.m1app` using header USART1 and nanopb. Integrated in `apps/meshtastic/` with Hapax UART app exports, USB bridge ownership, text-size-aware UI, host framing tests, and release packaging. Offline maps and BLE remain excluded; on-hardware radio validation is outstanding. |
| [Next-Flip/Momentum-Firmware](https://github.com/Next-Flip/Momentum-Firmware) | Next-Flip (WillyJL) | Inactive (Flipper FW, not M1) | `d3f89dfe` (dev) | 2026-08-18 20:42 | 2026-12-08 | Flipper Zero Momentum firmware, used as a protocol and UI reference. Its decoder set is covered by M1. Adapted: 333 ms selected-file scrolling and the `Text Scroll` Marquee/Standard setting; Hapax defaults to Marquee as requested. Other app/HAL features are already present or device-specific. |
| [KaraZajac/KAT](https://github.com/KaraZajac/KAT) | KaraZajac | **Active** (desktop RF analysis toolkit, not M1) | `a201c557` | 2026-12-19 20:30 | 2026-12-21 | Capture-validated protocol research and reference-C comparisons. Adapted: Ford V3 guards; Scher-Khan PRO; Fiat V1/V2 keyed TX and HiTag2 recovery; PPA static/rolling RX/next-counter TX; JLR V2 open/encrypted RX and open-key TX; Chamberlain off-clock DIP and tri-state RX/TX; Freezer/Faac TM/Proteco RX/TX; Doorbell32/KeyFinder2/HT680/Prastel RX with applicable TX; Telcoma EDGE RX/TX and Cardin S508 RX/persistence; BelKorn RX/next-counter TX; Urmet RX/Raw-Gaps TX; Elero FSK PCM RX; Somfy-IOHC FSK UART RX; RojaFlex remote/shutter/bridge RX; Microchip HCS361 six-variant and HCS362 PWM/MC RX; Nice One 72-bit and O-Code RX/TX/persistence; Renault 1-Button and Isuzu Static whole-burst Manchester RX; Kia Mobis/Denso/Forte polarity-tolerant FSK Manchester RX; GM RFA skew-corrected RX; Subaru V1 RX/next-counter TX; Subaru V2 differential-Manchester RX/persistence; Isuzu Rolling skew-corrected differential RX; Mitsubishi V0 96-bit RX/raw TX and 61-bit Kia delegation; Opel V0 burst-width and Chevrolet V0 whole-burst RX; Porsche Cayenne RX/counter recovery/four-frame TX; BMW 128-bit RX/button-only TX; Mazda Siemens RX/next-counter TX; Sheriff CFM validated RX/rolling TX via key store; Honda V5 135/168-bit CRC-gated RX ahead of Honda Static; Mercedes V0 command replay; Opel V1 XTEA RX; GM PPM RX/raw replay; Mercedes V1 122-bit RX/button-only TX; Tesla Charge RX/TX and Nidec RKE RX; Renault V2 RX/Data2 persistence; Hyundai/Kia RIO RX/TX; SantaFe 13-16 AM/FM RX/TX; MARELLI saved-key replay; VAG Polo/Atlas RX; Fiat Ducato V0 RX; Honda V6 Miller RX/TX and FoxFW keys; Honda V4 RX; Honda V7 RX/persistence; Honda V9 RX/17-byte persistence; HondaV2&V3 dual-variant RX; Continental-KR5V2X RX/Raw keys; Honda V10 RX with Continental suppression; Mitsubishi V1 generalized RX, same-frame TX, and 42-bit hop persistence; Mazda V2 strict RX, table-driven rolling TX, and Hdr/Disp persistence; Renault V1 ARF typed/Dynamic RX and exact replay with legacy bit-82 key routing; Datsun Lada learn-gated RX, rolling TX/tails, and Raw persistence; Renault/xHorse V4 custom RX and Data2/Data persistence; Opel Rolling press/held RX and next-press TX; Volvo S40 validated receive-only decoding; Lexus UX skew/polarity-tolerant differential RX with CRC; PSA 2-Button validated RX, next-counter TX, and raw replay fallback; VW-1 UID/LFSR RX and next-state TX; LDV V0 wide-timing 128-bit RX with structural gates; Lexus V0 224-bit RX with cross-reset complement checks; Mazda V1 polarity-tolerant RX, Mazda V2 delegation, tail persistence, and exact replay; BMW FZV confirmed differential-Manchester RX and ID recovery; Nissan V0 structural RX with BMW priority; Toyota FoxFW dual-variant RX, restart handling, and Tail persistence; BMW V2 56-bit RX and field persistence; BMW/Mini V3 XOR-checked AM/FM RX, key persistence, and verified keyed next-code TX; Audi V3 dual-layout RX, persistence, and verified AES-MAC keyed TX; BMW CAS3 PPM RX and exact replay; Suzuki TS002 mask-validated RX and next-press TX; Honda-KR5V2X1X zero-bit FSK RX and seven-byte persistence; MIC6SC2 zero-bit OOK RX and variable-tail persistence. Ford V3 and Maserati fresh-frame TX remain unsupported without validated layouts. Desktop UI/GPU features and additional unported decoders remain review candidates. |
| [neddy299/esp32-at-monstatek-m1](https://github.com/neddy299/esp32-at-monstatek-m1) | neddy299 | Inactive (ESP32 AT firmware) | `f8594864` (feature/deauth-tweaks) | 2026-04-10 15:10 | 2026-12-08 | Custom station scan and selectable deauth modes on the legacy AT firmware. Not directly portable to Hapax's divergent native RPC/AT integration; no STM32-only change selected. |
| [Onyx1640/m1-sdk-projects](https://github.com/Onyx1640/m1-sdk-projects) | Onyx1640 | Inactive (external app) | `8923ba1b` | 2026-04-25 22:44 | 2026-12-08 | Contains an IR timer app explicitly marked as crashing on launch. Rejected until a working, tested version exists. |
| [OutRag3dLak3/m1-sdk](https://github.com/OutRag3dLak3/m1-sdk/tree/flipper-ports) | OutRag3dLak3 | Inactive (external app) | `18a26105` (flipper-ports) | 2026-03-20 02:46 | 2026-12-08 | Flipper password-generator app port. Not firmware code; deferred as a separate external-app packaging task. |

### How to Update This Table

1. **When to check**: Before starting any task that involves porting features,
   comparing implementations, or auditing upstream changes.  Also check
   periodically (roughly monthly) or when the user asks.
2. **Discover new forks**: Search GitHub for `M1 in:name fork:true monstatek`
   and for forks of related repos (`bedge117/m1-sdk`,
   `bedge117/esp32-at-monstatek-m1`).  Add any new public fork to the table.
3. **Update existing rows**: For each **Active** fork, fetch the latest commit
   SHA and date.  Compare with the "Latest Commit" column.  If the SHA has
   changed, the fork has new work — update the SHA, date, and bump "Last
   Reviewed by Hapax" to the current UTC timestamp after reviewing.
4. **Classify activity**:
   - **Active** — fork has custom commits beyond stock Monstatek and has been
     updated within the last 60 days.
   - **Inactive** — no custom commits, or last update > 60 days ago.
5. **Record cherry-picks**: When a commit or feature is cherry-picked from a
   fork into Hapax, note it in the "Notes" column (e.g. "C3.4 crash fix
   cherry-picked").
6. **Never remove rows** — mark forks as Inactive instead, so agents know
   the fork was already evaluated.
7. **Keep Notes concise — this is a tracker, not a changelog.** Once a
   cherry-pick has landed (or an item has been permanently rejected/deferred),
   collapse its description to a short clause naming the feature/fix and, if
   useful, the source file — do not keep the session-by-session narrative
   (commit SHAs, line-by-line rationale, per-file diffs). That level of detail
   already lives in git history and PR descriptions; re-deriving it here just
   to summarize it again is wasted effort. A Notes cell should distinguish
   only two things an agent actually needs: (a) a one-line summary of what's
   already been cherry-picked/rejected, and (b) any *currently outstanding*
   candidates still worth a closer look, described briefly enough to decide
   whether to investigate further. If a Notes cell exceeds a short paragraph,
   condense it as part of that update instead of appending another session's
   worth of detail on top.
