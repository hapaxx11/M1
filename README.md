<!-- See COPYING.txt for license details. -->

# M1 Hapax Firmware

Enhanced firmware for the [Monstatek M1](https://monstatek.com) multi-tool device, forked
from the [original firmware](https://github.com/Monstatek/M1) with major feature additions,
Flipper Zero file compatibility, a modern scene-based UI architecture, and stability
improvements.

> **This is a community project and is not affiliated with or endorsed by Monstatek.**

## GitHub-First — What Makes Hapax Different

[![CI Build](https://github.com/hapaxx11/M1/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/hapaxx11/M1/actions/workflows/ci.yml)
[![Unit Tests](https://github.com/hapaxx11/M1/actions/workflows/tests.yml/badge.svg?branch=main)](https://github.com/hapaxx11/M1/actions/workflows/tests.yml)
[![Latest Release](https://img.shields.io/github/v/release/hapaxx11/M1?include_prereleases&label=latest)](https://github.com/hapaxx11/M1/releases/latest)

Hapax uses a **GitHub-centered workflow** for development, releases, and
documentation. GitHub is the primary home for source code, builds, releases,
project discussion, and related project resources:

- **Automated CI/CD** — pushes/merges to `main` trigger a GitHub Actions
  build and publish a versioned GitHub Release with firmware artifacts,
  when firmware or bundled-asset inputs change (pure docs, IDE, and
  workflow-only updates do not trigger releases). No manual compilation, no
  "here's a .bin I built on my laptop."
- **[Web Updater](https://hapaxx11.github.io/M1/)** — a GitHub Pages-hosted
  browser-based flashing tool. Plug in via USB, pick a release, and flash with
  Web Serial — no desktop software required. Release metadata, CRC-enabled
  images, and the SD-card asset ZIP are served from the same site, with no
  third-party CORS proxy; downloads are SHA-256 verified before use.
- **[API Documentation](https://hapaxx11.github.io/M1/docs/)** — Doxygen-generated
  source documentation, auto-deployed on every push to `main` that touches firmware
  source files.
- **OTA from the device** — the M1 itself can browse GitHub Releases over WiFi,
  download firmware, and install it — all without a PC.
- **Automated testing** — host-side unit tests run automatically via GitHub
  Actions on pull requests and pushes to `main` for relevant changes; Doxygen
  docs are deployed on source/docs updates, and static analysis is available
  as a manual, on-demand workflow.
- **Transparent development** — all code, issues, pull requests, security
  advisories, and discussions live on GitHub.  Nothing is hidden behind
  invite-only servers or private channels.

> **🔧 [Flash your M1 — open the Web Updater](https://hapaxx11.github.io/M1/)**
>
> Working browser-based flashing if Hapax is already installed. Plug in via USB-C, open
> Chrome/Edge, pick a release, and flash. For a first install from stock firmware,
> use the stock-compatible binary or DFU method below.
>
> **Required from v0.9.11.0:** install `m1-assets-essential.zip` onto the SD card.
> It contains the external apps, NFC resources, universal IR controls, and Models DB
> used by those features. Keep **Copy SD-card assets → Essentials** checked in the Web
> Updater. A firmware-only installation does not provide these files.

## Highlights vs Stock Firmware

| Feature | Monstatek Stock (v0.8.1.0) | Hapax |
|---------|---------------------------|-------|
| Sub-GHz protocols | ~20 | **218 registry decoders** |
| LF-RFID protocols | ~10 | **26** |
| Flipper `.sub`/`.rfid`/`.nfc`/`.ir` import | ✗ | ✓ |
| Scene-based UI architecture | ✗ | ✓ (all modules) |
| Sub-GHz tools (spectrum, RSSI, scanner, signal ID, Proto Pirate, POCSAG/FLEX and restaurant pagers, weather, TPMS, fixed-code brute force, playlist, multi-button remotes, bind wizard) | ✗ | ✓ |
| CAN bus support | ✗ | ✓ (FDCAN1) |
| OTA firmware download (device WiFi → GitHub Releases) | ✗ | ✓ |
| PicoPass / iCLASS NFC | ✗ | ✓ |
| On-device MFKey32 MIFARE key recovery | ✗ | ✓ |
| AES-256 encryption API | ✗ | ✓ |
| Bad-BT (Bluetooth HID) | ✗ | ✓ |
| WiFi sniffers, attacks, recon & net scan (ESP32 required) | ✗ | ✓ (27 tools) |
| BLE sniffers, wardrive, spam & detectors (ESP32 required) | ✗ | ✓ (20 tools) |
| IR remote database | Separate download (`INFRARED/db/`, IR Database v1) | **1,438** useful remote files available |
| Sub-GHz signal database | — | Capture your own; random device captures are not bundled |
| Sub-GHz playlist database | — | Custom playlists supported; sample playlists are not bundled |
| Browser-based flashing | ✗ | ✓ ([Web Updater](https://hapaxx11.github.io/M1/)) |
| CI/CD auto-releases | ✗ | ✓ (GitHub Actions, firmware-input changes merged to main) |
| Automated unit tests | ✗ | ✓ (GitHub Actions, Unity + ASan/UBSan) |
| Static analysis (cppcheck) | ✗ | ✓ (GitHub Actions, on-demand) |
| Auto-deployed API docs | ✗ | ✓ (Doxygen → GitHub Pages) |

## What's New in Hapax

### Flipper Zero Compatibility
- Import and use Flipper Zero `.sub`, `.rfid`, `.nfc`, and `.ir` files directly
- Drop Flipper files onto the SD card and use them on the M1
- Flipper Music Format (`.fmf`) playback via the Music Player
- Furi compatibility layer for near-direct protocol porting from Flipper

### Sub-GHz Enhancements
- **218 Sub-GHz registry protocols** — Princeton, CAME, Nice Flo, Keeloq, Security+ 1.0/2.0, Linear, Holtek, Hormann, Marantec, Somfy, Ansonic, BETT, Clemsa, Doitrand, FireFly, Allstar Firefly, CAME Twee/Atomo, Nice Flor S/One/O-Code, Alutech AT-4N, Centurion, Kinggates Stylo, Megacode, Mastercode, Chamberlain 7/8/9-bit and tri-state, PPA, Freezer, Faac TM, Proteco, Doorbell32, KeyFinder2, HT680, Prastel, Telcoma/Cardin EDGE, Cardin S508, BelKorn, Urmet, Elero, Somfy-IOHC, RojaFlex, Microchip-HCS361/HCS362, Dooya, Honeywell, Intertechno, Elro, Nord ICE, Acurite (incl. 592TXR/986), Bresser, Oregon v1/v2/v3, LaCrosse, Scher-Khan, Compustar-1WG3R, Toyota/Toyota FoxFW, Treadmill37, Ford V3, MARELLI saved-key replay, Fiat Ducato V0, JLR V2, Renault 1-Button/V1 ARF/V2/xHorse V4, Isuzu Static/Rolling, Kia Mobis/Denso/Forte, Hyundai/Kia RIO, SantaFe 13-16, GM RFA, Subaru V1/V2, Mitsubishi V0/V1, Opel V0/V1/Rolling/Mokka, Chevrolet V0, Porsche Cayenne, VAG Polo/Atlas, Audi V3, BMW/BMW FZV/BMW V2/BMW-Mini V3/BMW CAS3, Mazda V1/V2/Siemens, Siemens-5WY72XX, Sheriff CFM, Honda V4/V5/V6/V7/V9/V10/KR5V2X1X, Hitag2 RKE, Alps-FWB1U545, HondaV2&V3, Continental-KR5V2X, Mercedes V0/V1, Opel V1, GM, Tesla Charge, Nidec RKE, Nissan V0, Chrysler-CarRemote, Datsun Lada, Suzuki TS002, MIC6SC2-CarRemote, CodeAlarm-FRDPC2002, Astrostart-2000, Audiovox-PROOE3B, Volvo S40, Lexus UX, PSA 2-Button, VW-1, LDV V0, Lexus V0, Phoenix V2, Auriol AHFL, GT-WT-02, Kedsum-TH, ThermoPro TX-4, LaCrosse TX141THBv2, Wendox W6726, DITEC GOL4, Honeywell WDB, X10, FireCracker/CM17A, TX-8300, POCSAG pager decode, and more
- **Sub-GHz capture and replay reliability** — ring-buffer and edge-filter handling improve continuous capture; raw timings survive buffer boundaries, malformed or oversized hex inputs are rejected, and Endless TX completes its configured tail after OK release
- **CLI reception, transmission, and offline decoding** — `subghz rx [frequency_Hz [0]]` listens for one second through the AM650 registry decoder and returns up to three results; `subghz rx_raw [frequency_Hz]` returns up to 24 signed mark/space samples; `subghz tx [key_hex frequency_Hz te_us repeat [0]]` provides Momentum-compatible defaults and bounded Princeton key transmission; `subghz tx_from_file [path [repeat [0]]]` transmits Flipper Key/RAW and native PACKET/NOISE files with repeat control; `subghz decode_raw <path>` decodes saved RAW captures through the full protocol registry and reports protocol, key, width, and repeat confidence; key files retain their `Repeat:` setting
- **Sub-GHz application RPC** — native load-file (`0x90`), press (`0x91`), and release (`0x92`) commands validate saved signals, run repeating TX until release, and clean up on release or USB session reset
- **Exact-replay expansion** — 42 decoder-derived/custom replay paths now cover additional Honda, Lexus, Kia, BMW, Renault, gate, home, and fixed-code formats, including Elero's 13 µs FSK PCM and Somfy-IOHC UART framing. Honda V5 168-bit, Lexus V0, Honda V3, Elero, and Somfy-IOHC require their complete persisted Raw frames; older incomplete captures remain receive-only
- **Automotive protocol coverage** — Ford V3 decoding supports US/EU variants across 315/433 MHz and preserves full raw frames with variant metadata in `.sub` and `.sgh` captures; automotive presets include 315 MHz PSA/Ford coverage and 434.25 MHz Ford. Scher-Khan Magic Code/Magicar PRO decodes 35-, 51-, 57-, 63-, and 64-bit AM/FM frames, recovers PRO1/PRO2 fields, and supports 51/57-bit forward transmission with counter advancement
- **Saved-signal details and editing** — Phoenix V2 button/counter editing and protocol info views for Nice FloR-S, CAME Atomo, Alutech AT-4N, and Phoenix V2; Flipper-compatible protocol-name aliases improve file interoperability
- **Nine general modulation profiles** — AM270, AM650, FM238, FM476, FM12K, MSK100K, GFSK10K, Ford FM24K, and HondaFM with complete WDS-generated SI4463 modem, BCR/decimation, raw-data, channel-filter, AGC, and synthesizer configurations; HondaFM replaces the Proto Pirate Models DB's approximate FM476 fallback with its exact custom-profile parameters
- **Expanded Smart ID signatures** — 13 additional automotive, blind, and shutter fingerprints, including Elero's 13 µs FSK and Somfy-IOHC UART. Guided handoff selects MSK100K for Elero and HondaFM for Honda V5 FSK captures, while other FSK protocols retain FM476
- **Restaurant Pager app** — receive Princeton/SMC5326 restaurant pages; edit TD157/TD165/TD174 plus experimental L8R/L8S layouts; replay one pager or explicitly confirmed batches; save named stations by category; and configure pager limits and TX repeats. Uses the onboard SI4463.
- **POCSAG/FLEX Pager app** — live POCSAG 512/1200/2400 and FLEX 1600/2, 3200/2, 3200/4, or 6400/4 reception with BCH correction, two-error sync tolerance, explicit erasures, short/long capcodes, alphanumeric, numeric, tone and binary pages, fragmented-message joining, duplicate suppression, and scrollable details. Six WDS receive profiles cover FM95, narrow/wide POCSAG, FLEX2, and both FLEX4 rates; FLEX4 pairs synchronous `RX_DATA` bits into dibits with bounded buffering and honors the Pagers exclusion group. The action menu also sends POCSAG 512/1200/2400 and FLEX 1600/2, 3200/4, or 6400/4 short-capcode messages with full-message review, explicit confirmation, automatic modem selection, and regional TX checks. FLEX4 uses a two-phase radio-clock-driven synchronous engine with WDS-generated 1600/3200/6400 TX profiles. Exact-address and message-kind filters control display/history admission; the latest ten pages persist on SD; optional MM:SS or full FLEX clock sync uses valid FIW/BIW timing. The latest received page supplies default protocol, address, frequency, and supported baud/function without copying its text, while manual edits remain preserved.
- **Weather Station** — non-blocking receiver with regional frequency hopping enabled by default, automatic OOK/FSK scanning, sensor history and readings, and fixed-frequency configuration when hopping is disabled; decodes Oregon v2, Acurite 606TX/609TXC/592TXR/986, LaCrosse TX141THBv2, Auriol, GT-WT-02, Kedsum-TH, ThermoPro TX-4, Solight TE44, Vauno EN8822C, Emos E601x sensors
- **TPMS app** — M1-native receiver for Schrader GG4 and generic TPMS frames, with bounded sensor history, tire pressure/temperature readings when supported, reception details, and frequency configuration.
- **Spectrum Analyzer** — visual RF spectrum display with zoom, pan, and peak detection
- **RSSI Meter** — real-time signal strength with bar graph and peak tracking
- **Frequency Scanner** — sweep and find active frequencies above threshold
- **Smart ID (signal identifier)** — passive signal identification: fingerprints captured signals by physical characteristics (band, modulation, timing, repetition) and scores against a protocol database with security metadata — including per-protocol signatures for the ProtoPirate automotive keyfob families; works on both sub-GHz and 2.4 GHz domains (BLE/WiFi/802.15.4 via ESP32-C6). Select a sub-GHz hit with OK to open Read at its exact frequency/modulation, or enable **Smart Scan** in Read Config to guide hopping with the identified channels. Evolved from the RF Rosetta project (github.com/joelewis012/RF_Rosetta)
- **Fixed-Code Brute Force** — sequentially transmit candidate codes for fixed-code protocols (Princeton, CAME, Nice FLO, Linear, Holtek, Security+ 1.0 counter)
- **Playlist Player** — load `.txt` playlist files from `SubGHz/playlist/` and transmit each `.sub` file sequentially; supports repeat count, progress display, and Flipper path remapping
- **Multi-button Remote** — operate saved `.rem` files from the Sub-GHz menu
- **Bind New Remote** — guided binding and replay for CAME Atomo, Nice FloR-S, Alutech AT-4N, DITEC GOL4, and KingGates Stylo4k
- **Proto Pirate** — rolling-code analysis toolkit: live capture using registry decoders across Ford, Mazda, Honda, Kia, Renault, Chrysler, Fiat, Subaru, Star Line, VAG, and Scher-Khan families; offline `.sub` decode, timing analysis, saved-capture match/update, receiver-preset models database, a Remote Analyzer frequency finder, protocol-specific key recovery from saved captures (PSA TEA / Renault V1 seed / two-capture Fiat or Hitag2 RKE HiTag2), Flipper-compatible `hitag2_keys.txt` import, and exact-replay or verified-key forward transmission for Fiat V1, Fiat V2, Renault V1, and Hitag2 RKE. Its 25 catalog protocols are included in the 218-entry Sub-GHz registry; the toolkit is separate from fixed-code code-space transmission.
- **Add Manually** — select a protocol, enter a hex key, and transmit a single-burst RF signal
- **Create from Scratch** — protocol picker with per-field editors for KeeLoq/Star Line/Jarolift (serial, button, counter, manufacturer key)
- **Radio Settings** — adjustable TX power, custom frequency entry (300–932 MHz)

### NFC Enhancements
- **Tag Info** — manufacturer lookup, SAK decode, technology identification
- **Supported-card parsers** — built-in Momentum-compatible transit, hotel, game, credit, and access-card details, including HID Classic sentinel-delimited credential decoding with bit length and full credential display
- **T2T Page Dump** — read and display Type 2 Tag memory pages
- **Clone & Emulate** — copy and replay NFC tags; RPC `0x99`/`0x9A`/`0x9B` loads, starts, and stops saved cards with worker-ready and session cleanup
- **PicoPass/iCLASS** — read, authenticate, and emulate HID iCLASS cards (DES key diversification)
- **On-device iCLASS elite key recovery** — capture reader MACs with nine loclass CSNs, save Proxmark-compatible captures, recover and verify the custom key offline with progress and cancellation, then use it for card authentication
- **DESFire, Type 4, EMV, NTAG4xx, and FeliCa specific reads** — Extra Actions offers default-key DESFire and Type 4 Tag reads with wrong-type rejection, NDEF, transaction-log, or block-count metadata, cancellation, and result Save; Unlock DESFire retains custom 16/24-byte keys
- **NTAG authentication choices** — reader capture, manual passwords, Amiibo derivation, and Xiaomi Air Purifier UID/SHA-1 derivation with session cleanup and result Save
- **NFC CLI field detection, scanner, and emulation** — `nfc field` returns `present` or `absent`; `nfc scanner [-t|--tree]` identifies base protocols plus Classic, Ultralight, Plus, DESFire, NTAG4xx, Type 4 Tag, EMV, and SLIX children; `nfc emulate <path>` runs a bounded saved-card listener session with full cleanup
- **NFC Fuzzer** — protocol testing tool
- **NDEF Maker and dump restore** — write URI, text, phone, and Wi-Fi records to Type 2 tags with optional 4-byte NTAG passwords or 16-byte ULC keys; Card Actions → Restore Dump writes valid saved pages with safe config-last ordering, cancellation, and per-page read-back verification
- **Expanded card reads, dumps, and emulation** — FeliCa PMM/system-code discovery, service/area enumeration, block reads, and verified unencrypted saved-block restore; NTAG4xx 28/29-byte GET_VERSION identification with Momentum-normalized 29-byte persistence of NTAG413/424 DNA and TagTamper model details; DESFire GET_VERSION with model identification, application/file discovery with automatic default or user-entered single-DES and 2-key 3DES key-0 authentication, transaction-MAC and additional-access-rights settings, master and per-application key settings/version metadata, bounded 256-byte plaintext standard/backup/value/multi-record file reads with chunk-validated persisted data, and paginated metadata/security/files/app-keys/data Info views; NFC-V dumps with DSFID/AFI/IC Reference and block-security persistence and confirmed saved-block restore with saved-password authentication for protected blocks with SLIX/SLIX-S/SLIX-L/SLIX2 model identification and SLIX capability/privacy and model-aware five-password persistence plus SLIX2 originality-signature and NXP protection/lock-state persistence and typed ST25TB 16/64/128-block reads with model/System OTP persistence and confirmed saved-block restore with read-back verification; Type 4 NDEF reading, Momentum-compatible repeated-line persistence, capability-checked poller writes with NLEN-last commit, plus listener selection/read/update APDUs; and Ultralight C 3DES sample/custom-key authentication with 48-page dumps, bounded NDEF writes, and authenticated listener emulation with AUTH0/AUTH1 access enforcement; MIFARE Plus S/X/SE/EV1/EV2 SL1-SL3 identification with bounded ATS capture and plain ISO-DEP EV GET_VERSION, plus Momentum-compatible metadata, including Classic-compatible SL1/SL2 reads/writes/emulation; encrypted data-plus-parity RFAL transmission for MIFARE Classic authentication, reads, and two-phase writes, plus saved-dump restore with trailer-last ordering and read-back verification; improved dump validity and persistence for NTAG and MIFARE Classic
- **MIFARE Classic Crypto1 support** — Extra → MFC Keys adds, views, and deletes persistent user keys; authenticated reads try UID-specific cached A/B sector keys, then `NFC/system/mf_classic_dict_user.nfc` before the bundled system dictionary; saving a live card writes a Momentum-compatible `.keys` cache
- **On-device MFKey32 key recovery** — after capturing two reader authentication nonces via Detect Reader, recovers the MIFARE Classic sector key entirely on-device using a memory-bounded Crapto-1 solver; saves recovered keys in Proxmark-compatible dictionary format
- **Ultralight C keys and dictionary attack** — persistent user-key Add/Select/Delete with duplicate handling and safe dictionary updates, plus bounded, cancellable user/system dictionary authentication with a public Momentum key dictionary bundled in the release asset ZIP

### RFID Enhancements
- **26 protocol decoders** — EM4100 (+ 32/16-bit variants), H10301, HID Generic, HID ExGeneric, Indala26, Indala224, AWID, Pyramid, Paradox, IOProx, FDX-A, FDX-B, Viking, Electra, Gallagher, Jablotron, PAC/Stanley, Securakey, GProx II, Noralsy, Idteck, Keri, Nexwatch, InstaFob
- **Improved 125 kHz read reliability** — an audit of all 26 decoders improved framing, parity, credential extraction, and long-frame handling; FDX-B CRC and full payloads are preserved through save/load, emulation, and T5577 writing, and EM4100 batch handling is protected
- **Expanded encoder/T5577 write coverage** — 18 previously missing encoder/T5577-write pairs added across the 26-protocol set
- **Pet Scanner** — sweeps LF carriers for ISO 11784/11785 FDX-B animal microchips and presents chip ID, country, and animal fields
- **Clone Card** — write to T5577 tags
- **Erase Tag** — reset T5577 to factory
- **T5577 Info** — read tag configuration
- **T5577 password management** — clear a known password, or use Saved → Write + Password on an unprotected tag with two password entries, explicit confirmation, safe data/password/config write ordering, and protocol read-back verification
- **Saved-key RPC and remote read** — RPC `0x93`–`0x96` load, emulate, stop, and write saved typed/RAW LF-RFID keys; `0x97` performs bounded automatic or carrier-specific reads and returns protocol/credential data, with state rejection and full cleanup
- **RFID Fuzzer** — protocol testing tool
- **Manchester decoder** with carrier auto-detection (ASK/PSK)
- **Carrier-specific reads** — Utilities offers ASK-only and PSK-only modes with automatic mode restored on exit
- **RAW ASK/PSK capture and emulation** — save bounded five-second 125 kHz or 62.5 kHz captures as Momentum-compatible `.ask.rfid` or `.psk.rfid` files; Saved validates complete RAW files, displays their full 32-bit pulse count, and streams files beyond 7,200 pulses through double-buffered emulation, with info, sharing, rename, and delete

### Infrared
- **Universal Remote Database** — pre-built remotes for Samsung, LG, Sony, Vizio, Bose, Denon, and more (see [`ir_database/`](ir_database/))
- **Category Quick Remotes** — visual button grids for TV, AC, audio, projector, fan, and LED, with last-used device persistence and brute-force power scanning
- **Learn, Send & Save** — record IR signals, send them directly from the captured result with RIGHT, and save to SD card with OK
- **Hold-to-repeat** — hold OK on saved or custom remote buttons to repeat parsed and RAW signals until release
- **Expanded IR codec support** — receive/transmit compatibility updates for Sony, JVC, Matsushita, Samsung, RCA, and Pioneer formats, including RCA protocol support
- **Import** Flipper Zero `.ir` files
- **CLI reception** — `ir rx` performs a bounded one-second decoded listen with BACK cancellation and cleanup
- **CLI transmission** — `ir tx <protocol> <address> <command>` sends named protocols with hexadecimal address and command values; `ir tx RAW F:<Hz> DC:<percent> <samples...>` transmits up to 512 raw timings through the interactive or USB-RPC CLI; `ir universal list <remote>` lists unique signal names for the bundled TV, Audio, Projector, and Fan universal assets; `ir universal <remote> <signal>` transmits every variant for the selected brand with bounded cleanup
- **External transmitter (optional)** — drive an external HX-53 IR LED on the expansion header (PA9, 5 V) for higher output via **Settings → LCD and Notifications → External IR**; receive/learn stays on the onboard sensor

### BadUSB
- **DuckyScript interpreter** — run keystroke injection scripts from SD card
- Supports `STRING`, `DELAY`, `GUI`, `CTRL`, `ALT`, `SHIFT`, key combos, and `REPEAT`
- Place `.txt` scripts in `BadUSB/` on the SD card

### CAN Bus (FDCAN)
- **CAN Bus app** — launch from Apps → GPIO to sniff, send, and analyse CAN bus traffic via the J7 (X10) header
- **Sniffer** — real-time CAN frame display with baud rate cycling (125 k / 250 k / 500 k / 1 Mbps)
- **Send Frame** — build and transmit arbitrary CAN frames
- Supports standard 11-bit CAN IDs (Classic CAN)
- **Requires external CAN transceiver** — recommended: [Waveshare SN65HVD230 CAN Board](https://www.waveshare.com/sn65hvd230-can-board.htm) (3.3 V, ESD protected)

> **Note:** The M1 does not include an on-board CAN transceiver. See [`HARDWARE.md`](HARDWARE.md) for wiring instructions.

### External Apps
- **ELF app loader** — load and run third-party apps from SD card
- Browse and launch `.m1app` files from the Apps menu
- **Meshtastic** — bundled UART client with broadcast/direct messages, node roster, signal and telemetry views, notifications, and node configuration; see [`apps/meshtastic/README.md`](apps/meshtastic/README.md) for installation and wiring
- **External game apps** — 2048, Coin Flip, Dice, Flappy, Pong, Queens, Rock Paper Scissors, Snake, Tetris, and T-Rex, bundled in `m1-assets.zip` under `apps/Games/`; see [`apps/games/README.md`](apps/games/README.md)
- **Categorized Apps UI** — Games, Media, GPIO, and Tools folders; Meshtastic and CAN Bus are under GPIO, Music Player is under Media, and Hex Viewer is under Tools

### Games & Entertainment
- The built-in Games menu has been removed. All ten games, including the Hapax-original Queens puzzle, launch through **Apps → Games**.
- **Music Player** — external app under **Apps → Media**, plays Flipper Music Format (`.fmf`) files from `SD:/Music/`.
- **Hex Viewer** — external app under **Apps → Tools**. Clock has been removed.

### WiFi

> **Requires compatible ESP32 firmware.** Feature availability depends on the coprocessor firmware; see the [ESP32 firmware compatibility guide](documentation/esp32_firmware.md).

**Sniffers:**
- Packet sniffers: All, Beacon, Probe, Deauth, EAPOL, SAE/WPA3, Pwnagotchi

**Attacks:**
- Deauth, Beacon Spam, AP Clone, Rickroll, Evil Portal, Probe Flood, Karma, Karma+Portal, PMKID Grab

**Recon:**
- Station Scan, 2.4G Survey, Channel Airtime, Deauth Monitor, passive WPS Auditor,
  experimental CSI Radar, MAC Track, Wardrive, Station Wardrive, Signal Monitor

**Network Scanners:**
- Ping, ARP, SSH, Telnet, Port Scan

**General:**
- Networks (scan & connect), Status, Saved Networks (AES-256 encrypted on SD card)
- **Connect on boot:** First connect to the desired network from **WiFi → General → Join WiFi**;
  a successful connection saves its credentials. In **WiFi → General → Saved Networks**,
  highlight the network and press **RIGHT** (shown as **RIGHT=BOOT** on screen) to make it the
  primary network. Use **WiFi → General → Boot WiFi [x]** to toggle boot-time auto-connect;
  the `[x]` marker shows when it is on. At boot, the M1 makes one connection attempt to the
  primary network in the background; the main-menu WiFi icon and the splash/home status bar
  show an hourglass while it connects, then show WiFi on success or clear on failure. It does
  not try other saved networks as a fallback.
- Firmware Download — browse Hapax, C3, Monstatek, and SiN360 STM32 releases, or
  Hapax, C3, SiN360, and Deauth ESP32 releases. Both download flows offer **Update**
  on completion to validate the image and enter the matching **Flash/Cancel** prompt.
  To update an ESP32 image later, select it under **Settings → ESP32 update → Image File**.
- Set SSID/MAC/channel, Evil Portal HTML config, save/load/clear AP lists

### NFC/RFID Field Detector
- Detect external 13.56 MHz NFC reader fields and ~125 kHz RFID reader fields
- Useful for identifying hidden readers
- Accessible from the **NFC → Field Detect** menu entry

### Signal Generator
- Continuous square-wave output via the buzzer pin (GPIO/speaker)
- 18 frequency presets from 200 Hz to 8 kHz; UP/DOWN to change, OK to toggle on/off
- Accessible from the **GPIO → Signal Gen** menu entry

### Bluetooth & BLE

> **Requires compatible ESP32 firmware.** Feature availability depends on the coprocessor firmware; see the [ESP32 firmware compatibility guide](documentation/esp32_firmware.md).

**BLE Sniffers:** Analyzer, Generic, Flipper, AirTag Sniff/Monitor, Flock

**BLE Wardrive:** Regular, Continuous, Flock

**BLE Spam:** BLE Spam (unified All/Apple/Google/Microsoft), Sour Apple, SwiftPair, Samsung, Flipper, All, AirTag Spoof

**BLE Detectors:** Skimmers, Flock, Meta

**BLE GATT:** Service/characteristic/descriptor discovery, reads, writes, and
notification subscriptions with CSV export

**BLE Config:** Advertise, BLE settings

**Bad-BT (Bluetooth HID):**
- **Wireless DuckyScript** — same scripting as BadUSB but over Bluetooth HID
- Pairs with target device wirelessly, no cable needed

> **Note:** Bad-BT (HID) is under active development. Bluetooth pairing and keystroke delivery
> depend on the target device's BLE HID support.

### Dual Boot
- Two firmware banks with safe boot validation
- Swap between banks from the menu or through the RPC interface
- CRC verification before boot — falls back to working bank on corruption

### Security & Crypto
- **AES-256-CBC encryption** — device-derived keys (from STM32H5 UID) or user-provided custom keys
- WiFi credentials encrypted at rest on SD card
- Crypto API available to external apps via `m1_crypto.h`

### Other Improvements
- **Scene-based UI** — all modules use a stack-based scene manager with push/pop navigation
- **RPC protocol** for USB communication with external tools
- **Settings persistence** — LCD brightness, southpaw mode, ISM band region, NFC key-block visibility, preferences saved to SD card
- **Southpaw mode** — swap left/right button functions
- **Safe NMI handler** — proper ECC fault recovery instead of hard fault
- **Watchdog improvements** — task-level suspend/resume for long operations
- **CI/CD pipeline** — automated builds, tests, and releases via GitHub Actions.

## Included Databases

### IR Remote Database

The [`ir_database/`](ir_database/) directory contains **1,438** infrared remote files for popular devices.

**Categories:** TV (421), AC (238), Audio — receivers, soundbars & speakers (294), Fan (158), Projector (127), LED lighting (169), Streaming devices (25), Blu-ray (2), Monitor (1).

Top-level files per category are M1-curated "universal" remotes (tested on hardware). Brand subdirectories contain model-specific files imported from the [Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB) community database (CC0 license). See [`ir_database/SOURCES.md`](ir_database/SOURCES.md) for full attribution.

### Sub-GHz captures and playlists

Release packages omit device-specific Sub-GHz captures and sample playlists. Capture
signals with your own hardware, or manually copy trusted `.sub`/`.sgh` files and
playlists to `SubGHz/`. The source collections remain in
[`subghz_database/`](subghz_database/) and [`subghz_playlist/`](subghz_playlist/)
for reference, but are no longer release assets. The useful Proto Pirate Models DB
remains in both packages at `SubGHz/models_db/models.txt`.

### Getting the databases onto your SD card

The release includes two asset ZIP profiles. **Essentials (required from v0.9.11.0)** contains
external apps, NFC resources, universal IR controls, the Proto Pirate Models DB,
and source notices. **Full IR remote library** adds the 1,438-file IR collection;
neither profile includes random Sub-GHz captures or sample playlists. Essentials uses
a stored ZIP so the same package works with both browser and on-device installation.

The Web Updater checks **Copy SD-card assets** with Essentials selected by default;
keep this enabled for v0.9.11.0 and later.
Uncheck **Install firmware** for an assets-only copy. If target files already exist,
the updater offers one all-or-none choice to replace every matching file. Choosing
Cancel preserves all existing files while still copying missing ones. Unrelated files
are left untouched, and assets are copied before any selected firmware update reboots
the M1.

For a manual or first-time DFU installation, extract `m1-assets-essential.zip` and copy
its `apps/`, `NFC/`, `IR/`, and `SubGHz/` directories into the SD-card root. Do not copy
the ZIP file itself. The Web Updater performs the equivalent installation automatically.

You can also copy `ir_database/` contents → `IR/` manually for the full library. Copy only
useful Sub-GHz captures/playlists from their reference directories or other trusted sources.
Smart ID signatures are part of the firmware, not a separate SD-card database.

Flipper/doctor-firmware HiTag2 UID keys can be copied to `SubGHz/assets/hitag2_keys.txt`. Each key is verified against the captured hop before use. Fiat V1/V2 recovery in Proto Pirate requires two captures of the same UID with different hops and saves recovered keys to the same file.

## Hardware

- **MCU:** STM32H573VIT6 (Cortex-M33, 250 MHz, 2 MB dual-bank flash, 640 KB RAM)
- **Display:** 128×64 monochrome (ST7567)
- **WiFi/BT:** ESP32-C6 coprocessor (transport depends on firmware — see note below)
- **RF:** Si4463 sub-GHz transceiver (300–932 MHz)
- **NFC:** ST25R3916 (13.56 MHz)
- **RFID:** 125 kHz ASK/PSK reader with T5577 write support
- **IR:** TSOP38238 receiver + IR LED transmitter
- **CAN:** FDCAN1 on J7 header (requires external transceiver)
- **USB:** USB-C (CDC + MSC composite)
- **Storage:** microSD card
- **Hardware revision:** 2.x

> **ESP32 firmware required:** The native [**Hapax**](https://github.com/hapaxx11/m1-esp32-brain/releases/latest) firmware is recommended
> for its broad feature set and uses native M1_RPC. Hapax, C3 brain, MtkCore,
> and SiN360 binary transports are supported. Legacy ESP-AT text firmware is
> excluded from the current STM32 build. Feature availability varies by
> firmware. See [`documentation/esp32_firmware.md`](documentation/esp32_firmware.md)
> for the compatibility matrix and flashing guidance.

## Building

> **Most users don't need to build firmware.** CI automatically builds and
> publishes every non-docs-only merge to `main` as a GitHub Release. See [Flashing](#flashing)
> below to install a release.

### Prerequisites

- **ARM GCC 14.2+** with CMake and Ninja
- **Python 3** (for post-build CRC injection)

### Build with CMake

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The `POST_BUILD` step automatically runs `tools/append_crc32.py` to inject CRC and
Hapax metadata into the binary.

See [`DEVELOPMENT.md`](DEVELOPMENT.md) for detailed build environment setup,
alternative build methods (STM32CubeIDE, Make, macOS), and
[`documentation/mbt.md`](documentation/mbt.md) for SRecord/CRC tooling.

### Running Tests

Host-side unit tests run on x86 with Address Sanitizer and Undefined Behavior Sanitizer:

```bash
cmake -B build-tests -S tests -DCMAKE_BUILD_TYPE=Debug
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

## Code Quality

Hapax runs automated quality checks through GitHub Actions:

| Tool | CI Workflow | Scope | Mode |
|------|-------------|-------|------|
| **cppcheck** | `static-analysis.yml` | `m1_csrc/`, `Sub_Ghz/protocols/` | On-demand (`workflow_dispatch`) |
| **cppcheck MISRA-C** | `static-analysis.yml` | `m1_csrc/` | On-demand (`workflow_dispatch`) |
| **Unity + ASan/UBSan** | `tests.yml` | 279 C test files, 4,500+ registered test cases (Sub-GHz, WiFi, NFC, RFID, IR, BLE, crypto, and more) | Enforced (blocks PR) |
| **Doxygen** | `docs.yml` | Application source | Auto-deploy to Pages |

## Flashing

All firmware releases are published automatically to
[GitHub Releases](https://github.com/hapaxx11/M1/releases) by the CI/CD pipeline.
You never need to compile firmware yourself — just pick a method below.

### Coming from other firmware

- **Stock Monstatek:** copy the release `*_wCRC.bin` file to the SD-card root and select
  it from stock's firmware-update file picker. Do not select `.hex` there: Intel HEX is
  ASCII text and is larger than the binary image accepted by stock's on-device updater.
- **C3, SiN360, or DFU recovery:** perform the first installation with **DFU Mode** and
  the release `.hex` file in STM32CubeProgrammer.
- **After either first-install method:** boot Hapax, open the Web Updater, and install
  once more with **Copy SD-card assets** and **Essentials** checked (the default). This
  asset installation is required from v0.9.11.0, including after a binary or DFU install.
- **Existing Hapax:** use the Web Updater, or **Settings → FW Update → Download** for
  OTA. Hapax OTA downloads and installs the essential assets before offering firmware.
- **Existing files:** unrelated SD-card content is preserved. Browser installs ask before
  replacing matching package files; OTA updates package-owned files only after CRC
  validation. Compatible `.sub`, `.sgh`, `.rfid`, `.nfc`, and `.ir` files from other
  firmware can remain on the card or be copied into the folders shown below.

### Via Web Updater (recommended for updates)

The working Web Updater, its release catalog, and CRC-enabled firmware images are hosted
together on GitHub Pages. Downloads are same-origin and require no third-party CORS
proxy. Each release image is SHA-256 verified before flashing. Requires Hapax firmware
already running on the M1 (connects over USB Serial via the Hapax RPC interface). For
a first install from stock firmware, use **Via DFU Mode** below.

1. Open the **[M1 Web Updater](https://hapaxx11.github.io/M1/)** in a supported browser
2. Power on the M1 normally so it boots to the regular UI
3. Connect via USB-C
4. Click **Connect** and select the M1 serial device
5. Pick a firmware release. Keep **Install firmware** checked to update firmware,
   or uncheck it to install selected data only
6. Keep **Copy SD-card assets** and **Essentials (required)** selected for the core
   apps/resources, or choose **Full IR remote library** to add all model-specific IR
   remotes. Neither package installs random Sub-GHz captures or sample playlists
7. Click **Install**. If asset paths already exist, confirm once to replace all
   matching files; cancel to keep all existing files and copy only missing ones.
   Assets are copied before firmware flashing.

Desktop requires a recent Chrome or Edge version. Android requires Chrome 148+
and a USB OTG adapter/cable. iOS does not support Web Serial.
Do **not** use DFU mode for the Web Updater. If the screen stays dark, the device is in DFU
mode and will usually not appear as a serial port; use the **Via DFU Mode (recovery / first
install)** section below instead.

### Via WiFi (OTA)

Requires compatible ESP32 firmware with WiFi-joining support. This update flow is
confirmed working with Hapax ESP32 firmware; see the
[ESP32 firmware compatibility guide](documentation/esp32_firmware.md).

The M1 can download STM32 firmware updates over WiFi directly from GitHub Releases:

1. Connect to WiFi (WiFi → Networks → join a network)
2. Go to **Settings → FW Update → Download**
3. Select **Hapax**, browse available releases, and select one
4. Wait for both the firmware and essential assets to download and install

The firmware image is saved to the SD card (`Firmware/` directory). Essential apps,
NFC resources, universal IR controls, and the Models DB are installed automatically;
unrelated files are preserved. An asset download, validation, or write failure stops
the flow before flashing. Choose **Update** on the download-complete screen to validate
the image and continue directly to the update flow; no SD-card browsing is needed.
Choose BACK instead to keep the downloaded firmware and installed assets without flashing.

ESP32 coprocessor images have a separate download and update flow under
**Settings → ESP32 update**. Native dual-slot ESP32 self-update is supported by
brain firmware v1.6.0+ after a one-time full factory-image migration; see the
[ESP32 firmware guide](documentation/esp32_firmware.md) for details.

### Via DFU Mode (recovery / first install)
Enter DFU mode using the hardware strap below. In STM32CubeProgrammer, select **USB**,
connect to the device, open the CRC-enabled firmware `.hex` release artifact, and click
**Download**. This is the only first-install path that uses `.hex`; stock's on-device
firmware-update file picker uses `*_wCRC.bin` instead.
After booting, install the essential assets through the Web Updater, or extract
`m1-assets-essential.zip` and copy its `apps/`, `NFC/`, `IR/`, and `SubGHz/` directories
to the SD-card root. This step is required from v0.9.11.0; the firmware image alone does
not include those resources.

### ST-Link Connection

Connect to the GPIO header (pins 1-18):

| ST-Link | M1 GPIO Pin | Function |
|---------|-------------|----------|
| VCC (3.3V) | Pin 9 (+3.3v) | Power |
| GND | Pin 8 or 18 (GND) | Ground |
| SWDIO | Pin 11 (PA13) | Data |
| SWCLK | Pin 10 (PA14) | Clock |

### Quick Development Workflow

1. **Connect ST-Link** to GPIO pins
2. **Connect USB** for power and serial console
3. **Open a serial terminal** at **115200 baud** to view logs
4. **Build firmware** from the repository root:
   ```bash
   ./build.sh
   ```
   The script places firmware artifacts in `artifacts/`.
5. **Flash with STM32CubeProgrammer:**
   - Click **"Connect"**
   - Click **"Open File"** → Select `artifacts/M1_Hapax_v*.hex`
   - Click **"Program"**
6. **Reset via ST-Link:**
   - Click **"Reset"** button in STM32CubeProgrammer
   - **OR** reset the device using its reset control

**Pro tip:** Keep the serial terminal open during testing to see debug messages in real-time.

If the device does not boot after programming:
- Use **Under Reset + Hardware reset** connect mode in STM32CubeProgrammer.
- If PC reads near `0xFFFFFFFE`, the mapped boot vector is invalid (often from flashing an image that does not match post-build CRC metadata). Rebuild with `./build.sh` and reflash the matching HEX from `artifacts/`.

## Entering DFU Mode (Hardware Strap)

If you need to flash the firmware directly via USB using STM32CubeProgrammer (without an ST-Link), you must boot the device into DFU Mode using the hardware strap. The software menu option has been removed for reliability.

1. **Unplug the USB cable** from the M1.
2. **Press and hold the UP button** on the D-pad.
3. While holding UP, **plug the USB cable back in**.
4. You will hear a loud **"tick"** from the speaker. This confirms the hardware strap was detected and the device is now in DFU mode.
5. In STM32CubeProgrammer, select **USB** from the dropdown menu and click Connect.

**To exit DFU mode:** Simply unplug the USB cable and plug it back in without holding any buttons to boot into normal firmware.

## SD Card Layout

```
0:/
├── BadUSB/          DuckyScript .txt files
├── Firmware/        Downloaded firmware images (created by Download feature)
├── IR/              Infrared remote .ir files (see ir_database/)
│   └── Learned/     IR signals recorded by the M1
├── Music/           Flipper Music Format .fmf files
├── NFC/             NFC tag .nfc files
├── RFID/            RFID tag .rfid files
├── SubGHz/          Sub-GHz signal .sub files (see subghz_database/)
│   ├── playlist/    Playlist .txt files (see subghz_playlist/)
│   ├── Pagers/      Restaurant pager .sub files, grouped by category
│   └── pager_history.dat  Last ten unique POCSAG/FLEX pages (auto-generated)
├── System/          System configuration files
│   ├── fw_sources.txt  Firmware download sources (auto-generated, user-editable)
│   ├── settings.cfg  M1 settings, including WiFi boot auto-connect (auto-generated)
│   ├── wifi_creds.bin  Saved WiFi credentials (AES-256 encrypted, auto-generated)
│   └── restaurant_pager.cfg  Restaurant pager max ID and TX repeat settings
├── apps/            External .m1app applications
├── apps_data/       External app settings (including Meshtastic)
```

## Upgrading & Compatibility

> ⚠ Sub-GHz `.sub`/`.sgh` files saved by Hapax builds earlier than **v0.9.0.124**
> contain a zeroed key (`Key: 0x0`) and cannot be emulated — delete and recapture them.
> Check via Sub-GHz → Saved → OK → Info. Files from v0.9.0.124+, stock Monstatek
> firmware, and files manually copied from `subghz_database/` are unaffected.

## Contributing

Contributions are welcome. Please see [`.github/CONTRIBUTING.md`](.github/CONTRIBUTING.md) for guidelines.

If you're building a companion app or tool that communicates with the M1, the RPC protocol
is implemented in `m1_csrc/m1_rpc.c` and `Core/Src/cli_app.c`.

## License

This project is licensed under the GNU General Public License v3.0 — see [COPYING.txt](COPYING.txt) for details.

Sub-GHz and LF-RFID protocol decoders are derived from the [Flipper Zero firmware](https://github.com/flipperdevices/flipperzero-firmware) (GPLv3). Database files are sourced from [Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB) (CC0) and [UberGuidoZ/Flipper](https://github.com/UberGuidoZ/Flipper) (GPLv3). See [`README_License.md`](README_License.md) for full component attribution.
