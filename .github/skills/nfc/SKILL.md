---
name: nfc
description: NFC poller/listener development, ISO15693/NFC-V and PicoPass/iClass transport, authentication and public-default-key provenance, read-result integrity, NFC UI, and validation. Load for NFC drivers, card readers/writers, iClass, NFC scenes, dumps, or storage.
---

# NFC Development

Read `hardware-state-mgmt` for worker lifecycle, `firmware-testing` for host-test
patterns, and `ui-scene-architecture` plus `hardware-in-the-loop` for scene work.
Read `memory-heap` before adding static state.

## Architecture and pure logic

- `NFC/NFC_drv/legacy/nfc_poller.c` orchestrates discovery, card-family reads,
  and transfer into the shared NFC dump context.
- `NFC/NFC_drv/legacy/picopass/` owns PicoPass/iClass commands, authentication,
  key diversification, emulation, and loclass capture/offline recovery.
- `picopass_loclass.c/h` owns the 18-record capture format, public attack CSNs,
  incremental solver, and final all-record master-key verification.
- `m1_csrc/m1_nfc.c` owns scene-integrated UI. Keep classification, parsing,
  and summary decisions in pure helpers rather than adding them inline.
- Reuse the NFC helpers listed in `firmware-testing`. iClass result summaries
  belong in `m1_csrc/nfc_iclass_status.c/h`.
- `m1_csrc/nfc_detect_reader.h` decides which partial MFC identities can start
  Detect Reader and when the listener may transmit an AUTH nonce without a key.
  Unknown-key operation is limited to nonce recovery; keyed emulation retains
  encrypted `aT` and authenticated command TX.
- `documentation/nfc_momentum_parity.md` tracks source-audited Momentum protocol,
  read/write/emulation, workflow, CLI/RPC, and supported-card parser parity.
- `nfc mfu rdbl -b <block>` and `nfc mfu wrbl -b <block> -d <8 hex>` provide bounded Type 2 block reads and exact four-byte writes through the shared NFC-A lifecycle; `nfc-cli-mfu` covers malformed input, no-card cleanup, and subsequent RPC without claiming a physical write. `nfc field` provides bounded CLI external-field detection. `nfc emulate [-f|--file] <path>` accepts Momentum's file options and the existing positional form through `nfc_emulate_cli_parse()`, then reuses saved-card RPC load/start/stop for a one-second listener session; `nfc-cli-emulate` covers all three forms plus NFC-V, SLIX, and a synthetic 231-page NTAG I2C card without an external-reader claim. `nfc apdu [-p 4a|4b|15] -d <hex> [hex ...]` parses up to four 256-byte payloads with `nfc_apdu_cli_parse()`, activates ISO14443-4A/4B or ISO15693, and uses bounded RFAL ISO-DEP exchanges or raw NFC-V frames with automatic CRC and manual flag preservation; shared cleanup restores the normal poll profile. `nfc-cli-apdu` checks no-card lifecycle and subsequent RPC, while live responses require a compatible card. `nfc dump [-f <path>] [-t <timeout_ms>]` uses the normal worker read-complete event, shuts the worker down before saving, and writes with `nfc_profile_save_new()` (`FA_CREATE_NEW`) so existing files cannot be replaced; `nfc-cli-dump` covers no-card timeout and file preservation. Dump `-p` supports Momentum's protocol names with `nfc_dump_protocol_matches()` preventing mismatched saves; NFC-A choices use the fast profile and restore normal polling. Dump `-k` accepts exactly 4-byte NTAG passwords through `nfc_ctx_set_manual_pwd()` or 16-byte ULC keys through `nfc_ctx_set_auth_key()`, then clears the selected one-shot value after every attempt; HIL does not claim authentication without a card. `nfc raw -p 14a|iso14a|14b|iso14b|15|felica [-c] [-s] [-k] [-t <fc>] -d <hex>` provides raw NFC-A/B/F/V TX/RX with optional protocol-correct CRC append, automatic receive-CRC validation, manual NFC-V flag preservation, retained response CRC, activation reporting, and bounded cleanup; NFC-A uses fast NFC-A-only polling and `nfc_nfca_raw_format_activation()` emits Momentum's space-separated UID plus ATQA/SAK line. NFC-B uses Momentum's 9000 fc default, selected-card `4096 << FWI` timeout with the FWI=15 fallback, and `nfc_nfcb_raw_format_activation()` emits the UID plus bitrate/protocol/frame-size/Fo/Adc/Fwi line. FeliCa uses the shared nibble-table `crc16_ccitt_update()` with initial value zero, explicit receive-CRC checks, Momentum's 10000 fc default, and exact IDm/PMm selection output reconstructed from SENSF. `-k` reuses the same protocol session without reinitialization and retains the field only after a successful exchange and reacquiring the current activated RFAL device; a lost or absent activation reports no card instead of issuing an invalid exchange. A following non-keep raw command, malformed raw command, or any non-raw NFC command performs full cleanup. `nfc-cli-raw` covers no-card keep/reuse/cleanup, while physical-card responses remain unvalidated. Momentum's raw CLI also accepts whole-byte input, so 7-bit short-frame control is not a CLI parity gap. `nfc scanner [-t|--tree]` uses `nfc_scanner_protocols()` to report base NFC-A/B/F/V and ST25TB plus Type 4A/B, Ultralight, Classic, MIFARE Plus ATS/SAK, and SLIX UID names without logging card contents; a bounded GET_VERSION probe adds MfDesfire/Ntag4xx under Iso14443_4a, with NDEF-AID/PPSE fallback probes for Type4Tag/Emv, and places Plus under that parent; `nfc-cli-scanner` covers no-card reports and cleanup. Always call `m1_field_detect_stop()` after successful or failed initialization; `nfc-cli-field` covers repeated invocation without asserting ambient field state.
- RPC `0xA2` accepts `[protocol][TX length][TX data]` for automatic/4A/4B/15 APDU exchange and returns raw RX via `0xA3`; `nfc-rpc-apdu` covers malformed input and no-card cleanup. `nfc_apdu_session_start()`/`stop()` share CLI activation, card checks, and teardown. RPC `0xA0` reads through `nfc_read_sync()` with a five-second bound and returns found/technology/family/UID via `0xA1`; `nfc-rpc-read` covers malformed input and repeated no-card recovery. CLI dump shares the same helper. Saved-card RPC uses `0x99` load, `0x9A` emulate start, and `0x9B` stop through the deferred RPC task. `menu_nfc_init()` waits for the worker context-ready barrier before file loading; stop and USB reset use the normal bounded listener shutdown. `nfc-rpc-emulate` covers two synthetic 10-byte-UID ISO14443-3A sessions without claiming external-reader validation; its Type 4 fixture also loads ATS interface bytes and historical bytes. `Emu_SetNfcA()`, listener discovery, active-device copies, and UID logging use `nfc_listener_uid_bytes()` so 4/7/10-byte UIDs are preserved through the complete emulation-data path. `nfc_listener_is_t4t_sak()` accepts both `0x20` and `0x60`; active-device NFC-A configuration retains the saved SAK verbatim. `nfc_ats_restore()` validates saved TL/T0/TA/TB/TC/history into RFAL listener activation, preserving defaults for absent or malformed fields and filtering unsupported bitrate bits. `nfc_ats_compose()` emits only the interface bytes selected by T0 and calculates the corresponding TL; host tests cover exact byte round trips and bounded malformed inputs.
- Ultralight/NTAG persistence includes Momentum's 32-byte `Signature`, `Counter 0`–`2`, `Tearing 0`–`2`, and `Failed authentication attempts` fields. Missing legacy fields default to zero; malformed present signature/tearing values are rejected. The fields add 56 bytes to the static NFC context. The listener uses `nfc_mfu_version_capabilities()` to serve saved signatures/counters and EV1 tearing flags, and `nfc_mfu_counter_add()` for bounded EV1 INCR_CNT requests, including maximum-value ACK behavior. NTAG counter reads require NFC_CNT_EN and honor NFC_CNT_PWD_PROT after PWD_AUTH. `nfc_mfu_authenticate()` validates PWD, applies standard/I2C Plus AUTHLIM rules, returns PACK from the final page, and persists failed-attempt state; `nfc_mfu_page_access()` enforces AUTH0/PROT/CFGLCK. Missing configuration fails closed. Unknown, malformed, and rejected commands clear both password and ULC authentication state. General reads try the public `FF FF FF FF` password when AUTHLIM is zero and persist successful PWD/PACK values through `ntag_capture_password()`; CLI counter gating reads the live config page and selects the matching single-counter tearing flag. `nfc_mfu_prepare_write()` rejects UID/static/dynamic-locked writes and applies one-way lock/CC transformations with sector-aware dynamic-lock addresses; `ceT2TWritePage()` uses it for listener WRITE and the 16-byte data phase of compatible WRITE (`A0`). I2C Plus FAST_WRITE (`A6`) accepts only the 67-byte `F0`–`FF` command and does not emulate SRAM. `nfc_mfu_single_counter_read()` increments enabled NTAG counter 2 once per activation and saturates at `0xFFFFFF`; EV1 VCSL returns saved VCTID. `nfc_mfu_mirror_start()`/`nfc_mfu_mirror_page()` implement UID/counter/combined ASCII mirror formatting, bounds, counter/password gating, and sequential reads using listener-local storage. General-read live capture and external-reader validation remain separate.
- Add Manually covers all 18 Momentum generators: UID, original Ultralight, four EV1 variants, NTAG203/213/215/216, four NTAG I2C/I2C Plus variants, and Classic Mini/1K/4K. EV1 defaults and `Mifare version` use host-tested generation/persistence; `nfc_run_ctx_init()` clears stale T2T version state.
- NTAG I2C/I2C Plus saved-card listener supports two-phase SECTOR_SELECT through `ntag_sector_select_step()`, validates selected-sector accesses, and translates session/configuration pages with `ntag_i2c_page()`; `test_nfc_ntag` covers all four layouts and malformed/interrupted selection. General reads use `ntag_i2c_version_page_count()` for model-specific capacities and `ntag_i2c_poller_page()` for Momentum-compatible linear/register mapping, with a 16-bit loop and `rfalT2TPollerSectorSelect()`. Failed GET_VERSION probes distinguish Ultralight C, page-41-responsive NTAG203, and 16-page original Ultralight. Restore uses `ntag_i2c_restore_page()` to write user data then configuration while excluding credential/session pages; restore and bounded NDEF writes share `nfc_poller_t2t_write_linear()` for sector selection and read-back verification. Physical card/reader interoperability remains unvalidated without fixtures.
- `nfc_t2t_pages_draw()` and `nfc_fuzz_draw_common()` share existing UI rendering paths to reduce FLASH; their displayed content and controls remain unchanged.
- NTAG unlock retains reader capture and manual passwords, and supports Amiibo XOR plus Xiaomi UID/SHA-1 derivation through `ntag_generate_xiaomi_pwd()`. Xiaomi uses a session-scoped auth owner and is cleared after completion/cancellation; `nfc-xiaomi-auth-cancel` covers entry/BACK/re-entry without claiming live authentication. `sha1_oneblock.c` is shared with Disney key derivation and covered by standard and Xiaomi host vectors.
- `NFC/NFC_drv/legacy/nfc_ulc_auth.c/h` implements caller-owned Ultralight C
  2-key 3DES-CBC authentication with Momentum-compatible IV and rotation rules.
  `nfc_poller_ulc_authenticate()` performs the RF challenge/request/verify
  exchange. `nfc_ctx_set_auth_key()` / `nfc_ctx_get_auth_key()` carry a one-shot
  custom key shared by mutually exclusive ULC and DESFire sessions from Extra Actions → Unlock Ultralight C; display that key only
  when `settings_show_key_blocks()` is enabled. NDEF Maker uses the same session
  authentication and permits ULC writes only within user pages 4–39. Its
  confirmation screen has a visible Key action: `nfc_ndef_key_parse()` accepts
  exactly 4 bytes for NTAG `PWD_AUTH` or 16 bytes for ULC 3DES, and the entered
  key is shown when `settings_show_key_blocks()` is enabled. ULC Dict Attack
  tries user then system dictionaries using bounded fresh worker read sessions,
  which provide clean tag rediscovery between keys. The public Momentum system
  dictionary is bundled at `NFC/system/mf_ultralight_c_dict.nfc` by
  `scripts/build_web_assets.py`. Keep the
  OpenSSL known-answer, tamper-rejection, malformed-input, and write-range tests
  passing.
- DESFire discovery uses native `5A`/`45`/`64`/`6F`/`F5` over
  `t4t_apdu_transceive()` to select each bounded application and read key/file
  metadata. Key counts use the low nibble, key types the high nibble, and key
  versions are capped at 14. Raw file settings cover all six file types and up to
  14 access-rights records, capped at 44 bytes for eight files in each of eight
  applications, and persist as `App NN files` /
  `App NN file NN settings`; `nfc_desfire_file_settings_parse()` validates every
  loaded/live record. `nfc_desfire_type_name()` maps GET_VERSION hardware fields
  to MF3ICD40/EV1/EV2/EV2 XL/EV3 for the metadata title. `nfc_desfire_format_hex_line()` owns bounded save formatting
  for grouped application IDs, settings, keys, versions, and data. A shared bounded
  loader handles both PICC and per-application key settings and key versions. Native `BD`/`6C` read free-access plaintext standard/backup
  data in 48-byte RF chunks with a 256-byte per-file ceiling, four-byte values, and
  linear/cyclic records via `BB` into the shared dump workspace. The record planner
  uses the current record count and respects both RF and remaining-buffer limits.
  Save a declared `data size` plus repeated 48-byte data chunks; loading validates the
  exact size and falls back to legacy single-line data. Failed reads stay invalid. The PICC and each selected application automatically try the public
  all-zero key 0 or a custom 16/24-byte session key using 2-key then 3-key 3DES `1A`
  an 8-byte single-DES `0A` fallback using the first key block, and AES-128 `AA`
  through the existing tiny-AES CBC core, with `AF` continuation and shared ULC
  session helpers. Extra Actions → Unlock DESFire accepts 16 or 24 hex bytes,
  displays the complete key only under the existing key-display
  setting, and clears it after discovery or cancellation. Repeated DES key halves provide the single-DES
  path; an OpenSSL CBC vector covers it. Successful key-0 authentication permits
  protected plaintext reads. The pinned Momentum poller has no encrypted-session
  file-read post-processing; encrypted file data is an M1 extension opportunity,
  not a baseline parity gap. Info → More cycles metadata, security, files, app keys,
  and data; UP/DOWN selects the application only on the latter three pages.
- `nfc_nfcv_listener.c/h` is the caller-owned ISO15693 listener core. It covers the pinned reference's standard commands: masked/AFI inventory, selection/quiet/reset state, bounded single/multi-block read/write with validity and atomic lock checks, AFI/DSFID updates and locks, block-security reads, option/EOF signaling, and ordered system-information responses; it emits frames without CRC. `nfc_listener.c` selects `EMU_PERSONA_NFCV`, initializes transparent NFC-V framing, uses bounded RX and automatic CRC, and deactivates RF on shared listener teardown; its stack RX buffer is 560 bytes and the session adds 40 bytes of static RAM. `nfc_slix_listener.c/h` handles randomized SET_PASSWORD unlock, raw WRITE_PASSWORD, ENABLE_PRIVACY, PROTECT_PAGE, NXP metadata, and signature reads through the NFC-V custom hook; privacy suppresses inventory until unlocked. `nfc_slix_listener_block_access()` enforces low/high-region read/write passwords, rejects multi-write, and prevents counter locking. Counter increment checks its protection byte and read-password match, updates the 16-bit value without replacing it with the request, and preserves validity. Physical reader/EOF interoperability is pending; host tests and NFC-A/NFC-V/SLIX lifecycle HIL do not claim RF reception.
- FeliCa and ST25TB specific reads share the expected-family worker/result path, report bounded block counts, and offer Save; `nfc-felica-read-cancel` and `nfc-st25tb-read-cancel` cover entry/BACK/re-entry without live-read claims.
- SLIX specific reads additionally require `nfc_slix_type_name()` to identify the UID, rejecting generic NFC-V cards; `nfc-slix-read-cancel` covers lifecycle without a live-read claim.
- MIFARE Plus specific reads use `nfc_mfc_plus_identify_card()` rather than accepting a shared Classic/Type 4 family, covering SL1/SL2/SL3; `nfc-mfc-plus-read-cancel` covers lifecycle without a live-read claim.
- Generic ISO15693-3 specific reads accept the NFC-V base technology independently of SLIX model checks; `nfc-nfcv-read-cancel` covers lifecycle without a live-read claim.
- ISO14443-3A/3B/4A/4B specific reads validate base technology plus ATS or NFC-B ISO-DEP activation as appropriate; ST25TB is excluded from generic 3B. Their `nfc-3a/3b/4a/4b-read-cancel` cases cover lifecycle without live-read claims.
- NTAG4xx specific reads share the expected-family worker/result path and show GET_VERSION confirmation with Save; `nfc-ntag4xx-read-cancel` covers entry/BACK/re-entry without a live-read claim.
- NTAG4xx shares the bounded NXP GET_VERSION reader with DESFire, using `60` then
  `AF` and storing 28/29-byte responses. `ntag4xx_version_valid()` requires
  hardware-type low nibble 4; model mapping covers NTAG413 DNA, NTAG424 DNA, and
  TagTamper. Saved files use `Device type: NTAG4xx` and a Momentum-normalized
  29-byte `PICC Version`, with the optional fab-key byte zero-filled when absent;
  model/HW/SW/storage details appear in Info.
- ST25TB uses UID-based Momentum type identification for 512AT/512AC/X512/2K/4K/X4K,
  reads the corresponding 16/64/128-block range plus System OTP Block, and saves/loads
  `ST25TB Type` and `System OTP Block`. Titles show the compact model name. Restore
  Dump writes valid blocks with cancellation and RFAL read-back verification; OTP is
  excluded. FeliCa saved-card listener configures SENSF from IDm/PMm/system code and
  supports bounded multi-block read/write TX with validity updates. Live-card and
  reader validation remain separate parity work.
- SLIX retains generic NFC-V system-information/block reads. SLIX-L privacy unlock
  uses GET_RANDOM_NUMBER (`B2`) followed by XOR-protected SET_PASSWORD (`B3`), with
  a one-byte success response; temporary password buffers are cleared after use. `nfc_slix_type_name()` identifies SLIX/S/L/2 in RFAL wire
  order or Momentum normalized UID order, and titles show the model. SLIX2 performs
  best-effort `BD` originality-signature reads and saves/loads 32-byte `Signature`
  data. Best-effort `AB` reads capture Protection Pointer/Condition and Lock EAS/PPL
  with Momentum-compatible persistence. Restore Dump writes and verifies valid
  ISO15693/SLIX blocks with confirmation and cancellation; protected blocks may fail.
  Generic NFC-V reads persist optional DSFID/AFI/IC Reference fields and query
  security status in 32-block chunks, saving Momentum `Block Count`, `Block Size`,
  and repeated 16-byte `Security Status` lines;
  unsupported security queries do not block ordinary dumps.
  Capabilities, Password Privacy, and Privacy Mode are loaded/saved with Momentum
  defaults; successful privacy unlock updates the session password and clears privacy
  state. Read/Write/Privacy/Destroy/EAS password fields use model-specific support
  masks and Momentum defaults. Restore detects write-protected blocks using the
  protection pointer/condition and authenticates once with the saved write password
  using randomized, addressed SET_PASSWORD before writing.
- MIFARE Plus SL1/SL2 retains `M1NFC_FAM_CLASSIC` so existing authenticated read,
  write, dictionary, and Crypto-1 listener behavior remains active; SL3 remains Type
  4. `nfc_mfc_plus_identify()` implements Momentum's four ATS historical-byte
  patterns, interface-byte offsets, SAK/ATQA capacity, and SL1-SL3 mapping. Capture
  and save bounded raw ATS. Save Momentum `Card Type`, `Security Level`, and `Memory
  Size`; loading Plus SL1/SL2 restores the Classic family and 16-byte block layout.
  `nfc_mfc_plus_ev_identify()` maps hardware type 2, EV1/EV2 major versions, and
  2K/4K storage. Plain ISO-DEP GET_VERSION with AF continuation is the fallback
  after wrapped NXP probing; persist valid EV responses as `PICC Version`.
- Built-in supported-card parsing includes TRT balance/sale timestamps, Sonicare
  head type/usage time, and MyKey 4K/X4K production, blank/bricked, LockID, operation,
  credit, and newest-first transaction details. CSC parses Classic 1K balance/top-up,
  usage, new-card, backup, and checksum fields. H World verifies Classic trailer keys
  and parses VIP/standard room, check-in, and expiry fields. Metromoney verifies its
  Classic key and parses card number and GEL balance. WashCity verifies its Classic key
  and parses hexadecimal UID and EUR balance. Microel verifies UID-derived keys and
  parses current/previous EUR credit. MiZIP supports Classic 1K/Mini and selects active/
  previous credit blocks. HI verifies its Classic 1K key B and seven-byte UID.
  Aime verifies its Classic key/magic and parses access code/checksum fields. Two Cities
  verifies its 4K key and parses Plantain/Troika numbers and balances.
  Banapass handles blank/value/access-code cards with validity, magic, and checksum pages.
  Umarsh parses card/terminal/refill fields, balance, and optional packed dates. Myki
  validates its DESFire application/file and computes the card-number Luhn digit. ITSO
  preserves 18-digit card text and converts its 1997-based expiry day count. Myki and
  ITSO share `nfc_info_desfire_file()` for application/file lookup and bounded metadata.
  All-In-One parses serial and layout-specific rides-left values. Bip verifies both Classic sector keys, parses card number, balance/flags, trip-window time, and three newest-first top-up/charge records, and exposes summary/top-up/charge Info pages; `nfc-bip-info` uses a synthetic fixture and removes it. Saflok Classic derives UID keys, tries derived key A and `FF` key-B before dictionary fallback, decrypts basic access, and exposes identity/access/restriction/start/expiry/checksum fields on four pages; the UL-C variant remains. Disney Infinity derives its key from a seven-byte UID using bounded one-block SHA-1, probes key A/B before dictionary fallback, and exposes saved-card Info. Skylanders implements the reference UID/sector key derivation, probes fixed/derived keys before the normal dictionary with zero key-B fallback, validates sector zero and nonzero figure IDs, and looks up wrapped names in the bundled `skylanders.nfc` resource with numeric fallback. Zolotaya Korona Online requires the BCD 9643 prefix, preserves the 15-digit suffix, maps eight tariffs, and shows card/tariff/region Info. Zolotaya Korona validates its 24-byte signature and BCD fields, decodes card/region/balance/refill/trip/diagnostic fields including Unix timestamps, and exposes four Info pages. Gallagher validates inverse credential bytes and the Cardax marker on Classic 1K/4K, deobfuscates region/facility/card/issue fields with the reference table, and exposes credential Info. Kazan accepts both sector-8 key pairs used by the v1/v2/v3 reference read sets, decodes card/counter/tariff/validity/last-trip fields, and provides summary/validity Info pages. CharlieCard verifies both Classic sector keys, selects the active balance sector, parses card/type/counter/date fields and half-cent money, rotates ten transactions newest-first, and exposes all 91 reference card types with readable abbreviated labels in summary/date/history Info pages; gate IDs remain numeric and the station-name table remains a parity gap. Smartrider verifies its Classic sector key and required blocks, parses balance/concession/serial/purchase/auto-load values, sorts ten trips by timestamp, converts leap-day dates, and provides bounded summary/history Info navigation; `nfc-smartrider-info` uses a synthetic saved card and removes its fixture. HID verifies the
  sector-1 Classic key and decodes the block-5 sentinel-delimited 1–63-bit
  credential, rejecting empty data and invalid dump pages. `nfc-hid-info` checks
  the exact synthetic credential Info framebuffer and removes its fixture. Opal
  copies its 16-byte packed record into aligned storage and decodes serial/check
  digit, transaction, signed balance, timestamp, weekly journeys, and card flags.
  A second journey page provides Momentum's mode/usage labels, Manly Ferry remapping,
  and unknown handling; `nfc-opal-info` checks the exact summary and opens journey Info.
  `m1_csrc/nfc_supported.c` bounds every page access and honors dump validity bits.
  Public parser entries own result initialization; Classic candidates share one clear.
  Unrecognized cards retain the normal page dump, and `nfc_info_money()` centralizes
  monetary formatting; `nfc_info_date()` formats optional packed dates. MyKey Info → More
  switches between summary and selectable activity history.
  Use synthetic fixtures only and keep private card contents out of logs and test artifacts.
- EMV specific reads share the expected-family worker/result path, show decoded transaction counts, and offer Save; `nfc-emv-read-cancel` covers entry/BACK/re-entry without a live-read claim.
- EMV support starts with bounded BER-TLV and Track 2 helpers in
  `NFC/NFC_drv/legacy/nfc_poller_helpers.c`. They reject truncated/overflowing
  TLVs and malformed BCD tracks, use synthetic host vectors, and must not log PAN,
  cardholder, track, or transaction contents. PDOL substitution uses Momentum's
  terminal values with zero-filled unknown tags, and the bounded GPO builder supports
  an empty PDOL. Recursive response decoding covers PPSE/FCI, both GPO formats,
  and Momentum's persisted application fields with explicit presence flags and
  bounds. Live generic Type 4A reads now attempt PPSE/AID/GPO and at most 32 AFL
  records before NDEF fallback, stopping after PAN discovery or a record error.
  Momentum cardholder/application/PAN/AID/AIP/country/currency/date/PIN fields are
  saved and loaded with strict bounds; EMV Info shows label, decoded PAN, expiry,
  and PIN count. Transaction logs use bounded format-driven decoding for ATC,
  BCD amount, country/currency, date, and time, with at most 16 records and their
  count shown in Info. RIGHT opens transaction details and UP/DOWN select records
  with bounds checks. SFI 2–3 fallback reads skip AFL-read records when searching
  for cardholder data; physical validation remains work.
- NFC-B captures ATQB `Application data` and `Protocol info` using Momentum's exact
  4-byte/3-byte saved layouts. RFAL activates ISO14443-4B with ATTRIB, after which
  the shared bounded ISO-DEP reader captures Type 4 NDEF. Legacy M1 3B files may
  omit activation metadata; 4B imports require both fields. Listener emulation and
  live NFC-B fixtures remain separate parity validation.
- Type 4 specific reads share `nfc_extra_read_ul_common()` using an expected-family selector, reject wrong families, show NDEF byte counts, and offer Save. `nfc-type4-read-cancel` covers entry/BACK/re-entry without a live-read claim.
- Type 4 NDEF Maker uses `nfc_poller_t4t_write_ndef()` after T2T failure when no
  custom key is set. `nfc_ndef_t4t_write_capacity()` validates CC length, NDEF TLV,
  file ID, capacity, and write access. UPDATE BINARY chunks are capped at 32 bytes
  and the CC MLc, use the unpadded message length, and commit NLEN only after all
  payload chunks succeed. Physical writes require a compatible writable T4T card.
  Persist NDEF as `NDEF Data Size` plus repeated 16-byte `NDEF Data` lines; the loader
  scans repeated keys with bounded hex parsing and requires the exact declared size.
  Type 4 Info reports saved NDEF presence and byte count.
- MIFARE Classic live-card saves write `NFC/.cache/<UID>.keys` with Momentum's
  `Flipper NFC keys` header, A/B maps, and per-sector records. Live reads stream
  matching cached keys before user/system dictionaries. Explicit context masks
  distinguish known keys from unreadable trailer bytes and clear with dump state.
  Physical cached authentication and cache creation require a matching card.
- MIFARE Classic poller AUTH responses and encrypted READ commands use
  `mfc_crypto1_pack_frame()` to encrypt data and insert encrypted parity after each
  byte. `mfc_raw_transceive()` sends exact 9-bit-per-byte frames through RFAL with
  manual TX CRC/parity and normal RX parity; received CRC remains available for
  software verification. Keep plaintext and packed output buffers separate.
  `mfc_write_block_crypto()` encrypts WRITE command/ACK then 16 data bytes plus CRC/ACK.
  Saved Classic restore authenticates each sector from saved trailer keys, skips block
  0 and invalid blocks, writes trailers last, supports BACK cancellation, and verifies
  every write through encrypted read-back. Physical validation needs a writable card.
- Add new production sources to `cmake/m1_01/CMakeLists.txt` and corresponding
  host tests to `tests/CMakeLists.txt`.

## PicoPass/iClass RFAL transport

NFC-V discovery leaves RFAL in `RFAL_MODE_POLL_NFCV`. Before sending PicoPass
commands, configure the protocol explicitly:

```c
rfalSetMode(RFAL_MODE_POLL_PICOPASS, RFAL_BR_26p48, RFAL_BR_26p48);
rfalSetErrorHandling(RFAL_ERRORHANDLING_NONE);
rfalSetGT(RFAL_GT_PICOPASS);
rfalSetFDTListen(RFAL_FDT_LISTEN_PICOPASS_POLLER);
rfalSetFDTPoll(RFAL_FDT_POLL_PICOPASS_POLLER);
```

These mode and timing values are required. In NFC-V mode, RFAL decodes with the
standard ISO15693 CRC and can reject valid PicoPass responses before the
PicoPass software CRC check runs. Do not substitute MCU clock changes for
protocol-mode and frame-timing configuration.

PicoPass framing differs from ISO15693:

- Use `RFAL_TXRX_FLAGS_NFCV_FLAG_MANUAL`; there is no ISO15693 flags byte.
- Keep TX and RX CRC handling manual and retain received CRC bytes.
- Request CRC uses init `0xE012`, no final inversion, and covers payload bytes
  after the command byte. Response CRC covers the response data.
- ACTALL, READCHECK, and CHECK have command-specific no-CRC behavior. Preserve
  their existing framing rather than routing every command through one helper.
- Keep PicoPass mode active after a recognized read so block writes continue in
  the authenticated mode. Before falling back to an ordinary ISO15693/NFC-V
  read, call `rfalNfcvPollerInitialize()` to restore NFC-V CRC and timing.

## Saved UID normalization

Keep RF UIDs in device wire order internally, but always save Momentum-normalized UIDs.
ISO15693 saves `E0`-first and accepts either order when loading. ST25TB typed files use
Momentum order; untyped legacy M1 files retain wire-order interpretation. The Flipper
import path converts to internal wire order before the normal save path runs.

## Read-result and UI integrity

- Mark a PicoPass block valid only after a successful read or when its value is
  securely derived from successful authentication. Failed, locked, skipped, and
  hidden key blocks must not become zero-filled valid data.
- Propagate `PicopassData.valid_mask` through `g_nfc_valid_bits`; the dump UI
  and read counter rely on those bits.
- Use `nfc_iclass_status_from_dump()` for read/unread counts, Kd authentication,
  legacy detection, and capacity text. Keep malformed or truncated validity
  maps bounded and gate fixed config/AIA/Kd accesses on `block_count`.
- Display `Unread` when the firmware cannot distinguish a locked block from an
  RF read failure. Do not label every invalid block as locked.
- Preserve the existing Retry/More actions and shared bottom-bar helpers.

## Loclass capture and offline recovery

- Capture two reader MACs for each of the nine public loclass CSNs. Keep the 18
  records in bounded RAM during RF activity; do not perform SD writes between
  READCHECK/CHECK and the reader's next command.
- Detect a standard-key reader and direct the user to normal NFC Read instead of
  attempting elite recovery. For keyroll readers, solve the even and odd nine-CSN
  series independently and verify every record in the selected series.
- Save Proxmark-compatible 24-byte records only after listener shutdown. Check
  open, short-write, and close results; remove partial files and never relabel an
  SD failure as an invalid card result. Retain completed captures on recovery
  cancellation/failure and offer Recover on re-entry; only New capture may reset
  the resident records.
- Run `picopass_loclass_solver_step()` in bounded chunks with watchdog yields,
  progress, and BACK cancellation. `picopass_loclass_solver_finish()` must verify
  the recovered master key against every record before exposing it.
- Keep capture/solver state caller-owned except for the listener's bounded capture
  buffer. Reuse the existing DES/MAC primitives and avoid large lookup tables;
  flash and static RAM headroom are both constrained.
- Recovered elite keys are session-scoped in the poller and may be written to SD
  only as an intentional user artifact. Never print or commit them.

## Keys and sensitive card data

`picopass_keys.h` is limited to widely published default/research keys, with
public provenance in the file. These public defaults may remain in source;
build-secret injection provides no confidentiality for them. Never commit
site-specific, user-provisioned, recovered, or otherwise private keys. Runtime
recovered keys use the session poller API and intentional SD artifacts only.

Never emit real card serial numbers, diversified keys, PACS contents, dumps, or
ambient identifiers in chat, tests, fixtures, screenshots, logs, or HIL reports.
Use synthetic card data in host tests and redact validation artifacts.

## Worker lifecycle

Every stop path must reach the NFC worker's `NFC_STATE_DONE` handling so
`nfc_deinit_func()` runs and `EN_EXT_5V` is released. Handle every new stop event
in `NFC_STATE_PROCESS`; do not rely on deleting the worker for cleanup.
`menu_nfc_deinit()` calls `nfc_worker_shutdown()`, which queues `Q_EVENT_NFC_STOP`
and waits up to 250 ms for the worker and queue to become idle. If that wait
expires, it deletes the task before calling the current role's deinit function,
releases `EN_EXT_5V`, and resets the worker to the poller/WAIT state.

Only actual card detection posts `Q_EVENT_NFC_READ_COMPLETE` to `main_q_hdl`.
`NFC_Polling_DeInit()` handles RF cleanup without generating a UI completion, so
cancellation and role changes cannot leave a delayed result for a later screen.
`NFC_SwitchRole()` cleans up and selects function pointers without initializing;
the worker's `NFC_STATE_INITIALIZE` state is the single initialization owner.
`nfc_emulate_start_role()` must preserve `NFC_ROLE_PICOPASS_LISTENER` and
`NFC_ROLE_PICOPASS_LOCLASS`; never route every emulate start through the generic
NFC-A listener. Select the requested card role with
`nfc_emulation_role_for_card()` before queueing emulation so NFC-A explicitly
resets stale PicoPass state. Use `NFC_SetRole()` and let the worker own
initialization so capture state is not reset twice.

## Verification

For PicoPass changes, run at least:

```bash
cmake -B tests/build-tests -S tests -DCMAKE_BUILD_TYPE=Debug -DENABLE_SANITIZERS=ON
cmake --build tests/build-tests --target test_picopass_cipher test_picopass_poller test_picopass_loclass test_nfc_iclass_status test_nfc_listener
ctest --test-dir tests/build-tests -R '^(picopass_cipher|picopass_poller|picopass_loclass|nfc_iclass_status|nfc_listener)$' --output-on-failure
```

Run the full host suite for shared NFC context, storage, or UI-helper changes.
Build firmware after source changes and inspect the linker RAM summary.

`nfc-menu-audit` is the registered lifecycle case for NFC Read and safe iClass
Keys entry/cancel/re-entry. `nfc-read-stability` additionally checks repeated
Read cancellation, module exit, and re-entry without a card, and fails if a
stale completion changes the fresh Read screen. `nfc-ndef-key-editor` checks the
normal NDEF URL confirmation and its flexible Key editor entry/cancel/re-entry
without writing a tag. `nfc-desfire-info` loads a synthetic saved two-application
card, checks metadata/security/files/app-keys/data paging and application selection, and removes
its fixture. `nfc-desfire-key-editor` checks custom-key entry/cancel/re-entry without
RF; `nfc-desfire-read-cancel` covers default-key Read entry/BACK/re-entry and
subsequent RPC. Live native-command discovery and authentication still require a DESFire card.
`nfc-ntag4xx-info` loads a synthetic 29-byte NTAG424 DNA version including the
optional fab-key byte, opens model Info, and removes its fixture; live detection
still requires a compatible NTAG4xx card. `nfc-st25tb-info` loads a synthetic X4K
with 128 blocks and System OTP Block, opens model Info, and removes its fixture;
live type-specific reads still require a compatible ST25TB card.
`nfc-felica-restore-cancel` checks FeliCa restore confirmation/BACK without a card
write; physical writes require a compatible unencrypted-service FeliCa card.
`nfc-st25tb-restore-cancel` checks Restore confirmation/BACK without a card write;
physical restore needs a compatible writable ST25TB card. `nfc-nfcv-restore-cancel`
checks a password-bearing, write-protected SLIX2 restore confirmation/BACK without
a tag write; physical restore needs a compatible writable NFC-V card. `nfc-slix-info`
loads a synthetic Momentum-order SLIX2 UID, 32-byte signature, privacy/capability
fields, all five password fields, NXP protection/lock fields, and block-security
metadata, and DSFID/AFI/IC Reference, opens model Info, and removes its fixture; live detection still requires a
compatible SLIX card.
`nfc-mfc-plus-info` loads a synthetic Plus X SL2 Momentum file through Classic
blocks and removes its fixture; `nfc-mfc-plus-ats-info` covers SL1 with ATS interface
bytes; `nfc-mfc-plus-ev-info` covers EV1 SL3 version loading; live authenticated
reads require compatible cards. `nfc-nfcb-info` loads synthetic Momentum
ISO14443-4B ATQB metadata and NDEF, opens activation Info, and removes its fixture;
live ATTRIB/APDU exchange requires a compatible NFC-B card.
These cases do not prove iClass
transport, result rendering, reader capture, or offline recovery without
compatible physical hardware. Record those functional paths as skips unless
they were exercised; never convert safe menu responsiveness into an iClass read
or recovery pass. Actual validation must use synthetic/redacted reporting and
bounded cleanup.
