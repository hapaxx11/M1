<!-- See COPYING.txt for license details. -->

# Changelog

All notable changes to the M1 project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.9.11.2] - 2026-12-31

### Fixed

- **HIL: recursive menu reliability** — Verify WiFi selection transitions with bounded retries, handle missing capture/peer preconditions explicitly, accept identical single-BSSID Cycle AP frames, and normalize Protocol Filter's dynamic ignored-group count. Accept the expected Settings reboot disconnect and retry Main Menu entry once if the first post-reboot connection encounters USB teardown.
- **Text Size readability** — Use readable NokiaSmallPlain text throughout the regular UI, restore a compact Large font, align text centrally within selection highlights, keep menu labels within their rows, and scroll selected overflowing labels using the configured Text Scroll behavior.
- **Hapax OTA: large GitHub release responses** — Stream and compact release-note bodies so catalogs such as v0.9.11.0 retain their release and asset metadata within the existing response buffer.
- **WiFi: Saved Networks connection flow** — Successful saved-network connections now open Connected Menu directly; failed attempts retain a user-visible failure message.
- **Installation: stock migration and DFU images** — Direct stock's binary-only on-device updater to the bank-compatible `_wCRC.bin` instead of the larger ASCII Intel HEX file. Generate DFU/release HEX from the final CRC-enabled image so it includes stock compatibility, Hapax integrity, and build metadata.

## [0.9.11.1] - 2026-12-31

### Changed

- **Settings: Secondary LED color** — Rebranded LowBatt Clr as Sec Color in the LCD settings and hex editor. The setting is saved as `led_sec`; existing `led_lowbatt` values remain supported.

### Fixed

- **Release build:** Restored keyed firmware releases by retaining only the ESP32-C6
  flasher-stub payloads used by M1, reclaiming about 56 KiB of STM32 flash. Release
  and PR builds now use the same ARM toolchain, and PR CI exercises synthetic
  release-shaped key data so flash regressions are caught before merge.

## [0.9.11.0] - 2026-12-30

### Added

- **Updater: curated asset bundles** — Essentials keeps apps, NFC resources, universal IR controls, and the Sub-GHz model database in an OTA-compatible stored ZIP. The full profile adds the useful IR remote library. Random device-specific Sub-GHz captures and sample playlists are no longer packaged; manually copied captures and playlists remain supported.
- **CLI: continuous radio sessions with Ctrl+C** — Add an atomic CDC/UART ETX abort signal and typed input ring. IR, NFC emulation, RFID read/write/emulation/RAW capture, Sub-GHz RX/carrier/chat, and finite replay sessions support Ctrl+C/BACK cleanup with watchdog servicing. RAW RFID Ctrl+C retains the new capture; bounded RPC semantics remain intact. HIL injects ETX on the active RPC connection.
- **Infrared: offline RAW decoding** — `ir decode <input> [output]` streams `.ir` files through the host-tested IRMP decoder, copies existing parsed records, preserves undecoded RAW signals, writes up to four decoded messages per RAW record, and supports console-only decoding.
- **Infrared: Momentum-compatible parsed CLI TX** — added `ir tx <protocol> <address> <command>` with strict named-protocol and hexadecimal-argument validation, plus focused `ir-cli-tx` on-device coverage.
- **Infrared: bounded CLI TX cleanup** — the new command and legacy `mtest 40` now share a three-second bounded TX path that handles cancellation, releases encoder buffers once, and always deinitializes the timers.
- **Infrared: Momentum-compatible RAW CLI transmission** — `ir tx RAW F:<Hz> DC:<percent> <samples...>` accepts up to 512 positive timings through interactive or USB-RPC CLI, validates carrier and duty-cycle bounds, and uses bounded transmission with cleanup. Long CLI input now preserves space for every timing and its terminating NUL.
- **Infrared: decoded CLI reception** — `ir rx` reports decoded protocol/address/command results and `ir rx raw` reports unsigned RAW edge durations. Both listeners run until Ctrl+C or BACK with watchdog service and full receive cleanup.
- **Infrared: universal CLI signal listing** — `ir universal list <remote>` lists each brand once for TV, Audio, Projector, and Fan. The asset builder aggregates existing per-command signals into deterministic `IR/Universal/` files without duplicating source assets, and on-device coverage verifies duplicate suppression, invalid-name rejection, and fixture cleanup.
- **Infrared: universal brand CLI transmission** — `ir universal <remote> <signal>` transmits every saved variant for a TV, Audio, Projector, or Fan brand through generated per-brand assets and the shared bounded Send All workflow, with safe-name validation and BACK cancellation.
- **Infrared: custom-button reordering** — Custom Remote button actions now include Move with a destination picker; forward and backward moves stream through a backup/rollback file rewrite while preserving parsed and RAW signal data.
- **Infrared: Debug RX** — continuously displays decoded protocol, address, command, and repeat state, or RAW sample counts. Debug RX and Learn share the receive/display lifecycle, including watchdog service and BACK cleanup; Custom Remote uses the same Reading screen.
- **Infrared: main Learn RAW fallback** — Unknown protocols now retain raw mark/space timings in the main Learn screen, show a sample count, save a Flipper-compatible RAW `.ir` record, and transmit with RIGHT using the existing bounded TX lifecycle.
- **Infrared: send learned signals from the capture result** — RIGHT transmits the decoded signal through the bounded parsed-TX path while OK retains Save. The captured result returns after transmission so the signal can still be saved, and receive hardware is restarted safely.
- **Infrared: additional Momentum quick remotes** — Add dedicated Blu-ray/DVD, Monitor, and Digital Sign categories with reference grid controls, fallback command names, last-used persistence, and the pinned Momentum universal databases in the asset archive. Includes source/routing tests and recursive menu coverage. Physical receiver validation requires an IR fixture.
- **Infrared: application RPC** — Add native RPC load-file, held button press/release, and one-shot press-release commands (`0x9C`–`0x9F`) with name or uint16-index selection for parsed and RAW `.ir` signals. Includes streaming selection tests, active-state rejection, repeat servicing, nonblocking one-shot/release teardown under normal watchdog supervision, and USB-session cleanup. `ir-rpc-tx` verifies the complete lifecycle and final RPC health without claiming external IR reception.
- **Infrared: saved and custom remote hold-to-repeat** — holding OK repeats parsed or RAW signals until release, preserves saved protocol repeat flags, and supports RPC-driven hold/release with disconnect cleanup.
- **NFC: AIC S-PAD and access-code decoding** — Bundle Momentum's 7,404-byte substitution/access-code tables as an SD resource and decode them through bounded seek/read callbacks without static table RAM/FLASH cost. Saved AIC cards now show the raw access code, decoded serial, BCD/preamble status, and CRC result. Known-answer host tests and `nfc-aic-info` verify the real asset, exact decoded screen, five-page navigation, and temporary-fixture cleanup; physical-card validation requires a compatible FeliCa fixture.
- **NFC: AIC FeliCa identification** — Recognize FeliCa Lite/Lite-S Amusement IC cards from PMM and captured ID-block data, identify all five Momentum vendor variants, and expose a wrapped vendor/type Info page. Synthetic host tests cover accepted and rejected inputs; `nfc-aic-info` verifies the exact saved-card vendor screen and navigation. S-PAD/access-code decoding is included; physical-card validation requires a compatible FeliCa fixture.
- **NFC: ISO14443 base-protocol reads** — Extra Actions adds ISO14443-3A/3B/4A/4B selections with activation-aware card checks, cancellation, and result Save.
- **NFC: Bip supported-card parsing** — Added Classic 1K key validation, card number, balance/flags, packed trip-window timestamps, and three top-up/charge history slots with dedicated summary/top-up/charge Info pages. Synthetic tests and saved-card HIL cover newest-first history sorting, parsing, and navigation.
- Added Momentum's 281 CharlieCard gate-to-station mappings as a bundled SD resource, with numeric fallback and exact saved-card screen coverage.
- **NFC: CharlieCard supported-card parsing** — Added Classic 1K key validation, active-balance selection, serial/type/trip counters, issue/expiry timestamps, half-cent balances and fares, and ten newest-first rotated transaction records with dedicated summary/history Info pages. Synthetic host and saved-card HIL fixtures cover parsing and navigation. All 91 reference card types have readable labels, including compact zone/pass ranges. Gates retain numeric IDs; Momentum's station-name table remains follow-up work.
- **NFC: CLI APDU exchange** — `nfc apdu [-p 4a|4b|15] -d <hex> [hex ...]` sends bounded ISO-DEP payloads to a detected Type 4A/4B tag or raw frames to an ISO15693 tag, prints TX/RX bytes, supports up to four 256-byte payloads, and reliably releases the NFC hardware after completion or failure.
- **NFC: CLI dump-to-file** — `nfc dump [-p <protocol>] [-f <path>] [-t <timeout_ms>] [-k <hex>]` reads a detected card through the normal NFC worker and saves a new `.nfc` file without overwriting existing captures, with Momentum protocol-name selection and mismatch rejection, automatic `dump-NNN.nfc` naming, bounded timeouts, 4-byte NTAG passwords or 16-byte ULC keys, and complete worker/key cleanup.
- **NFC: Momentum-compatible emulation file options** — Accept `nfc emulate -f <path>` and `nfc emulate --file <path>` alongside the existing positional form, with bounded parsing and device lifecycle coverage.
- **NFC: CLI field detection** — added `nfc field` for bounded external-field reads through the existing ST25R detector, with usage validation and start-failure cleanup. Added `nfc emulate <path>` for bounded saved-card listener sessions through the validated RPC lifecycle, with repeated HIL coverage for both commands.
- **NFC: MIFARE Ultralight block CLI** — Added `nfc mfu rdbl -b <block>` and `nfc mfu wrbl -b <block> -d <8 hex>` with bounded 0–255 block parsing, exact four-byte writes, shared NFC-A activation/cleanup, and no-card HIL coverage. Physical write validation requires a compatible writable tag.
- **NFC: raw CLI exchange** — `nfc raw -p 14a|iso14a|14b|iso14b|15|felica [-c] [-s] [-k] [-t <fc>] -d <hex>` sends raw ISO14443-A, ISO14443-B, ISO15693, or FeliCa frames with optional protocol-correct CRC append and receive validation, Momentum-compatible NFC-A UID/ATQA/SAK and NFC-V UID activation reporting, frame timeout control, retained CRC bytes in responses, and bounded no-card cleanup. NFC-A exchanges use NFC-A-only activation. NFC-B selection reports ATQB-derived metadata and uses Momentum's 9000 fc default or selected-card FWI timeout. FeliCa uses the shared nibble-table CCITT helper with Momentum's 10000 fc default and reports IDm/PMm activation data. `-k` keeps the field and protocol session for the next raw command; the next non-keep or non-raw NFC command performs bounded cleanup.
- **NFC: CLI protocol scanner** — `nfc scanner [-t|--tree]` performs bounded tag discovery and reports Momentum-compatible protocol names or hierarchy for NFC-A/B, Type 4A/B, Ultralight, Classic, MIFARE Plus, ISO15693/SLIX, FeliCa, and ST25TB, with complete RF cleanup.
- Added Clipper DESFire card/mobile details and indexed ride-history Info, expanded bounded file reads to 512 bytes, and enforced 48-byte RF read chunks.
  - Preserved loaded DESFire payloads instead of clearing them during page/body parsing; exact Opal saved-card framebuffer coverage now validates the retained data.
- **NFC: 3-key 3DES DESFire authentication** — added 24-byte session keys and editing, automatic 2-key/3-key attempts with the existing single-DES fallback, complete key display under Show Keys, bounded storage, and OpenSSL-backed host vectors. Live authentication requires a compatible DESFire card.
- **NFC: DESFire AES-128 authentication** — added bounded native `0xAA`/`0xAF` challenge-response using the existing tiny-AES CBC core, including 32-byte request framing and OpenSSL-backed host vectors. Physical-card validation remains fixture-dependent.
- **NFC: Complete DESFire file-settings layouts** — Parse transaction-MAC files with optional two- or four-byte counters and up to 13 additional access-rights records with strict length checks. Consider every parsed right for free plaintext reads, retain raw settings, display transaction files, and cover the layouts with host vectors and synthetic on-device persistence.
- **NFC: Custom DESFire key authentication** — Extra Actions now accepts a session-scoped 16-byte key and tries 2-key 3DES followed by single-DES for key 0 on the PICC and each application. The existing key-display setting controls on-screen key visibility; cancellation and completed discovery wipe the session key. Host and no-card HIL coverage are included; authenticated-card validation requires a compatible fixture.
- **NFC: Default DESFire DES/3DES authentication** — Automatically attempt the public all-zero key 0 using 2-key 3DES `1A` followed by single-DES `0A` for the PICC and each selected application, with `AF` continuation and existing session helpers. Successful authentication enables key-0-protected plaintext reads. Host tests cover access decisions, RF wiring, and an OpenSSL single-DES CBC vector; live authenticated-card validation requires a compatible fixture.
- **NFC: DESFire application file discovery** — Select up to eight discovered applications, enumerate up to eight file IDs per application, and read/validate standard, backup, value, and record file settings over native ISO-DEP commands. Persist raw settings in `.nfc` files and add a RIGHT-cycled Info page with UP/DOWN application selection. Host tests cover bounded IDs, Momentum-compatible field lengths/decoding, malformed lengths, and unsupported settings. `nfc-desfire-info` validates saved-file loading and all Info pages on-device with a synthetic fixture; live RF discovery remains a populated-card skip.
- **NFC: DESFire key metadata** — Read and persist master and per-application key settings plus up to 14 key versions with native `45`/`64` commands. Preserve low-nibble key counts and high-nibble key types across save/load cycles, show master security details and a fourth application-keys Info page, and cover parsing, RF/storage wiring, page navigation, and synthetic saved-card HIL.
- **NFC: Larger and multi-record DESFire data** — Read up to 256 bytes per plaintext file using bounded 48-byte RF chunks, assemble all available linear/cyclic records, and save data as declared-size chunks with exact-length reload validation and legacy-file fallback. Host tests cover record planning and an on-device fixture covers 64-byte standard and two-record files.
- **NFC: DESFire version and application discovery** — Read and validate the full 28-byte GET_VERSION response across 7/8/13-byte native-command responses, enumerate up to 8 three-byte application IDs, persist both in `.nfc` files, and show version/application metadata under Info → More. Host tests cover field offsets, bounded records, truncation, and overflow; physical DESFire validation and per-app key/file/authentication workflows remain tracked.
- **NFC: DESFire model identification** — Decode GET_VERSION hardware fields using Momentum's MF3ICD40, EV1, EV2, EV2 XL, and EV3 rules, and show the identified model in the metadata title while retaining version and application details. Host vectors cover known and unknown hardware; saved-card HIL covers the metadata navigation path.
- **NFC: DESFire plaintext file data** — Read free-access standard/backup files in bounded 48-byte captures and value files as four-byte values, reject protected/failed data, and persist actual bytes in `.nfc` files. Add a fifth Info page with a 16-byte preview, host access/framing tests, and on-device synthetic saved-file paging coverage. Live card reads and larger/record/encrypted files remain tracked.
- **NFC: default-key DESFire reads** — Extra Actions provides Read DESFire without requiring a custom-key prompt, rejects mismatched card families, and offers Save on successful reads; the existing custom-key action remains available.
- **NFC: DESFire record reads** — Read record zero from free-access plaintext linear/cyclic files with native `BB`, bounded to one 48-byte record. Reuse validated RF response handling and existing data persistence/preview, with host framing/access tests and a synthetic on-device record fixture. Multi-record and larger record reads remain tracked.
- **NFC: DESFire capacity and master-key settings** — Read free memory with native command 0x6E and master-key flags/max-key count with 0x45, validate response status/length, persist both, and show them on a RIGHT-cycled DESFire security page. Host tests cover little-endian free-memory parsing, key settings, and malformed lengths; physical card validation remains a fixture skip.
- **NFC: Disney Infinity support** — Added bounded one-block SHA-1 UID key derivation, saved-card recognition and Info, and live Classic reads with key-A/B selection before dictionary fallback. Fixed-vector and malformed-input tests plus saved-card HIL cover the workflow; physical card reception requires a compatible fixture.
- **NFC: EMV specific reads** — Extra Actions adds Read EMV through the shared worker, with wrong-family rejection, decoded transaction-log counts, cancellation, and result Save.
- Add live EMV PPSE/AID selection, PDOL/GPO exchange, bounded AFL record reads, Momentum-compatible application-field persistence, and an EMV Info view while retaining Type 4 NDEF fallback. Read transaction-log format and up to 16 records, decoding ATC, amounts, country/currency, dates, and times with bounds checks. Add transaction selection and detail paging for records, amounts, country/currency, dates, and times. Add bounded cardholder fallback reads with duplicate-record suppression.
- **NFC: FeliCa ID-block capture** — Read FeliCa Lite/Lite-S block `0x82` after ordinary data blocks and preserve it as Momentum-compatible block 130 with an explicit validity bit for AIC identification and saved dumps. Host tests cover command layout and poller integration; physical capture requires a compatible FeliCa fixture.
- Add FeliCa saved-card SENSF emulation with IDm/PMm/system-code configuration and bounded multi-block read/write responses backed by saved data.
- **NFC: FeliCa specific reads** — Extra Actions adds Read FeliCa with wrong-family rejection, bounded block counts, cancellation, and result Save.
- **NFC: FeliCa saved-block restore** — Card Actions → Restore Dump supports FeliCa block dumps using RFAL's validated unencrypted update command, with confirmation, validity filtering, cancellation, and exact read-back through the existing FeliCa parser. Includes lifecycle tests and a cancellation-only on-device fixture; physical writes require a compatible card and service.
- **NFC: FeliCa service and area enumeration** — Add cursor-based LIST_SERVICE_CODE scans with 12-byte requests, little-endian service/area parsing, and 0xFFFF termination. Persist up to 16 services and 8 areas, use the first discovered service for block reads, and provide RIGHT-cycled systems/services/areas pages under Info → More. Host vectors cover request layout, area ranges, terminators, and malformed lengths; physical validation requires a compatible card.
- **NFC: FeliCa system information and persistence** — Capture the 8-byte PMM from SENSF_RES, request and validate all returned system codes (up to 8), persist PMM/system codes in saved `.nfc` files, and display them under Info → More alongside existing block dumps. Synthetic host vectors cover request/response layout, identity/count validation, and truncation; physical card validation is a fixture skip. Service/area enumeration and listener emulation remain tracked separately.
- **NFC: Gallagher supported-card parsing** — Added Classic 1K/4K credential inverse and Cardax marker validation, Momentum's substitution-table decoding, and region/facility/card/issue display. Synthetic host tests cover both capacities and malformed data; saved-card HIL covers the Info workflow.
- Add ISO14443-3B/4B ATQB application and protocol metadata with Momentum-compatible saved files, NFC-B activation Info, and Type 4B ISO-DEP NDEF reads.
- **NFC: Kazan supported-card parsing** — Added Classic 1K v1/v2/v3-compatible key validation, little-endian card/counter fields, six tariff labels, purse/trip/time-specific counters, validity dates, and conditional last-trip timestamps. Summary and validity Info pages, synthetic parser tests, and saved-card HIL cover the workflow.
- **NFC: MIFARE Classic Mini generation** — Add Manually supports 20-block Mini cards; generated Classic dumps now include UID-size ATQA, block-0 activation fields, and Momentum-compatible default-key sector trailers.
- **NFC: NTAG I2C generation** — Add Manually supports I2C 1k/2k and I2C Plus 1k/2k with reference version, NDEF, register, authentication, and password defaults.
- **NFC: NTAG203 generation** — Add Manually supports 42-page NTAG203 cards with Momentum's internal byte and capability-container defaults.
- **NFC: Ultralight EV1 11/H11 generation** — Add Manually supports both 20-page variants with reference configuration and version data; Ultralight version data is now saved and stale version state is cleared for new cards.
- **NFC: Ultralight EV1 21/H21 generation** — Add Manually supports both 41-page variants with reference configuration, tearing defaults, and persistent version data.
- **NFC: original MIFARE Ultralight generation** — Add Manually supports the original 16-page card with Momentum's default page-4 contents.
- **NFC: MIFARE Classic per-card key cache** — saved live cards write Momentum-compatible UID-specific key maps and per-sector A/B keys; subsequent reads try cached keys before the user and system dictionaries, including Mini, 2K, and 4K layouts.
- **NFC: persistent MIFARE Classic user keys** — Extra → MFC Keys adds, views, and deletes 6-byte keys in `NFC/system/mf_classic_dict_user.nfc`; the existing reader tries these before the system dictionary. Includes duplicate prevention, Show Keys-aware text, a 512-key/3 KiB picker bound, strict canonical formatting, and backup/restore deletion preserving comments and unrelated keys. Host parser/formatter tests and on-device synthetic add/view/delete/cleanup pass; personal dictionaries skip HIL mutation.
- **NFC: MIFARE Plus ATS identification** — Capture and save bounded ATS responses, identify Plus S/X/SE at SL1 and SL3 using Momentum-compatible historical-byte, SAK, and ATQA rules, and persist model/security/capacity metadata. SL1 joins SL2 on the Classic-compatible workflow; SL3 remains Type 4. Host vectors and on-device SL1/SL2 saved-file cases are included; live-card validation requires compatible fixtures.
- **NFC: MIFARE Plus EV1/EV2 version reads** — Detect Plus EV hardware after wrapped NXP probing using bounded plain ISO-DEP native GET_VERSION with AF continuation. Identify EV1/EV2, 2K/4K capacity, and SL1/SL3, and persist PICC Version with model metadata. Pure parser tests and synthetic on-device EV saved-file coverage are included; live reads require compatible cards.
- **NFC: MIFARE Plus specific reads** — Extra Actions adds Read MIFARE Plus with SL1/SL2/SL3 identity validation, block counts, cancellation, and Save.
- **NFC: MIFARE Plus X SL2 support** — Identify Plus X 2K/4K cards by SAK while preserving the compatible MIFARE Classic authenticated read/write/emulation path. Save and load Momentum-compatible Card Type, Security Level, and Memory Size metadata, with synthetic host and on-device saved-file coverage. Plus EV1/EV2 and other security levels remain parity work.
- **NFC: MIFARE Classic block writes and dump restore** — Add encrypted two-phase WRITE/ACK support and saved-card restore using recovered sector-trailer keys. Restore skips block 0 and invalid blocks, writes trailers last, supports cancellation, and verifies every block with encrypted read-back. Simulated host writes cover both frames and failure paths; physical validation requires a writable card.
- **NFC: MIFARE Classic user dictionary precedence** — Streaming authenticated reads now try `NFC/system/mf_classic_dict_user.nfc` before `mf_classic_dict.nfc`, fall through at user EOF, and restart at the user dictionary on every sector/key rewind. Source regressions cover fallback and rewind wiring; physical authentication order needs a compatible card.
- **NFC: NTAG counter reads and EV1 VCSL** — Enabled NTAG single counters now increment once per activation across ordinary and fast reads, saturate at the 24-bit maximum, and persist; EV1 listeners return the saved VCTID for bounded VCSL requests.
- **NFC: NTAG default-password and credential capture** — Password-capable Ultralight/NTAG reads now try Momentum's public default password when AUTHLIM permits, and successful PWD_AUTH responses persist the actual PWD/PACK values in the saved dump while keeping on-screen credential masking unchanged.
- **NFC: MFU info CLI** — Add `nfc mfu info` with direct page 0–3 reads and optional GET_VERSION. Reports type, UID/vendor, BCC0/BCC1, NDEF capability-container/version/size/access fields, and version vendor/product/protocol/subtype/storage details through a bounded synthetic-tested formatter. Model-specific counters/tearing and ECC signatures use read-only commands with exact response validation. Counter access reads the live NTAG config page, and single-counter NTAG tearing output uses counter 2's captured flag. Existing read/write and no-card cleanup are preserved; physical-tag validation requires a compatible fixture.
- **NFC: Ultralight listener counters and signatures** — Saved-card emulation now serves model-gated ECC signatures, 24-bit counters, EV1 tearing flags, and bounded EV1 counter increments from persisted card state.
- **NFC: Ultralight session metadata** — Save and load Momentum-compatible signatures, three counters, three tearing flags, and failed-authentication counts for Ultralight/NTAG cards; older files retain zero-filled defaults.
- **NFC: additional Type 2 write commands** — Added two-phase compatible writes for supported non-I2C cards and bounded FAST_WRITE acknowledgement for NTAG I2C Plus; compatible-write data commits through the same authentication and lock checks as ordinary WRITE.
- **NFC: Flexible NDEF authentication** — NDEF Maker's confirmation screen now has a visible Key action accepting either a 4-byte NTAG password or a 16-byte Ultralight C 3DES key. Show the entered credential according to the existing key-visibility setting, authenticate before writing, and report NTAG versus ULC authentication failures distinctly.
- **NFC: ISO15693 saved-card listener** — Added bounded NFC-V inventory, session state, block read/write, locking, security, AFI/DSFID, and system-information responses through the existing NFC worker and transparent RFAL transport. Physical reader interoperability requires a compatible fixture.
- **NFC: generic ISO15693-3 specific reads** — Extra Actions adds Read ISO15693-3 for non-SLIX NFC-V tags, with block counts, cancellation, and result Save.
- **NFC: ISO15693/SLIX saved-block restore** — Restore Dump now writes valid NFC-V blocks with confirmation and cancellation, then reads each block back and requires exact length/data matching. Protected blocks may fail without affecting other card workflows. Includes lifecycle tests and a cancellation-only SLIX2 on-device fixture; physical writes require compatible hardware.
- **NFC: NFC-V block-security persistence** — Query ISO15693 security status in bounded 32-block chunks without preventing ordinary reads when unsupported. Save/load Momentum-compatible Block Count, Block Size, and repeated 16-byte Security Status lines with strict count validation. Includes parser/lifecycle tests and synthetic on-device coverage.
- **NFC: complete NFC-V system-information persistence** — Capture optional DSFID, AFI, and IC Reference values from the standard system-information response and save/load them using Momentum field names and presence flags. Includes optional-field parser tests, lifecycle contracts, and synthetic on-device fixture coverage.
- **NFC: NTAG ASCII mirroring** — Saved NTAG213/215/216 listeners now mirror UID, counter, or combined uppercase ASCII data with mirror-page/byte bounds, counter enablement, and password-protection fallback across READ and FAST_READ.
- **NFC: NTAG I2C sector selection** — Saved NTAG I2C and I2C Plus emulation now handles both SECTOR_SELECT phases, validates selected-sector page ranges, and maps session/configuration registers with bounded host-tested state and address logic.
- **NFC: complete NTAG4xx version persistence** — Capture the optional 29th fab-key byte and save Momentum-compatible 29-byte PICC Version data. Legacy 28-byte files remain readable and gain a zero-filled optional byte. Synthetic on-device coverage loads the full response; live-card validation still requires compatible hardware.
- **NFC: NTAG4xx identification and saved metadata** — Detect NTAG4xx separately from DESFire using the NXP GET_VERSION hardware type, identify NTAG413/424 DNA and TagTamper models, persist the common PICC version, and display model/HW/SW/storage details. The shared reader uses proper AF continuation and accepts the optional final version byte. Synthetic host and on-device saved-file coverage are included; live-card detection requires a compatible fixture.
- **NFC: NTAG4xx specific reads** — Extra Actions adds Read NTAG4xx with wrong-family rejection, GET_VERSION confirmation, cancellation, and result Save through the shared reader.
- **NFC: Opal journey labels** — Added Momentum's transport-mode and usage text, Manly Ferry usage remapping, unknown-value handling, and a wrapping journey Info page. The existing exact-screen summary assertion remains, with host coverage for all labels and saved-card HIL for both pages.
- Added Plantain purse, refill, and dual PPK ticket Info with Momentum-compatible station assets; PPK parsing is restricted to 4K dumps to prevent out-of-range 1K reads.
- Added SZPPK, SKPPK, and SevPPK key-specific parsing with shared dual-ticket Info, marker labels, status handling, and bundled station resources.
- **NFC: RPC APDU exchange** — RPC 0xA2 accepts protocol and bounded TX data, returning raw RX bytes through 0xA3; CLI and RPC share activation, card-type checks, and cleanup.
- **NFC: saved-card RPC emulation** — added deferred RPC `0x99` load, `0x9A` start, and `0x9B` stop operations with a worker-ready barrier, strict paths/state, shared UI/RPC startup, full listener shutdown, USB-reset cleanup, and two-cycle synthetic ISO14443-3A HIL coverage.
- **NFC: RPC card reads** — RPC 0xA0 performs a bounded worker read and returns found status, technology, family, and up to ten UID bytes through response 0xA1; CLI dump shares the same lifecycle helper.
- Added Saflok Ultralight C credential decoding with model-gated checksum validation, synthetic regression coverage, and four-page Info navigation.
- **NFC: Saflok Classic support** — Added UID-derived keys, exact basic-access decryption, credential/flag/restriction fields, creation/expiry date rollover, and checksum reporting. Four Info pages and saved-card HIL cover the record; live reads use derived key A, `FF` key-B, then dictionary fallback. Saflok Ultralight C remains follow-up work.
- **NFC CLI: Type 4 Tag and EMV scanner detection** — unidentified ISO14443-4A cards receive bounded NDEF-AID and PPSE selects, with strict `9000` checks and Type4Tag/Emv tree results under the correct parent.
- **NFC CLI: specific Type 4A scanner results** — a bounded GET_VERSION probe distinguishes MfDesfire and Ntag4xx under Iso14443_4a, preserves base results on failure, and places MIFARE Plus under the correct parent.
- **NFC: live Skylanders key derivation** — Classic reads now probe the fixed sector-zero key, use UID-derived keys for later sectors, try the reference zero key-B fallback, and retain normal dictionary fallback for all cards. Source integration and fixed-vector tests pass; physical card reception requires a compatible fixture.
- **NFC: Skylanders figure support** — Added Momentum's UID/sector key derivation, sector-zero validation, nonzero figure IDs, and an Info view with wrapped names from the bundled `skylanders.nfc` resource plus numeric fallback. Host tests include fixed key vectors and malformed cards; saved-card HIL covers lookup navigation and cleanup.
- **NFC: SLIX model identification** — Identify SLIX, SLIX-S, SLIX-L, and SLIX2 from NXP UID fields in both RFAL wire order and Momentum normalized order, and show the model for live and saved cards. Includes host tests and a synthetic Momentum-order SLIX2 on-device fixture; typed metadata and live detection still require additional work or compatible hardware.
- **NFC: SLIX listener extensions** — Added privacy-aware inventory, randomized password unlock and write, privacy enable, page protection, NXP metadata, and originality-signature responses through the saved-card NFC-V listener. Protected read/write/lock paths enforce region passwords and reject multi-write. Counter increment enforces its protection password and preserves response semantics. Physical reader validation remains separate work.
- **NFC: complete SLIX password metadata** — Load and save Read, Write, Privacy, Destroy, and EAS passwords using Momentum names and defaults. Per-model masks prevent unsupported fields from being emitted, malformed present values clear their valid bit, and successful privacy unlock updates the shared password set. Includes model/default tests and synthetic on-device coverage.
- **NFC: SLIX privacy metadata persistence** — Load and save Momentum-compatible Capabilities, Password Privacy, and Privacy Mode fields with default-value fallback. Successful privacy unlocks retain the entered session password and clear privacy state for subsequent saves. Includes model, lifecycle, and synthetic on-device fixture coverage.
- **NFC: password-aware SLIX protected-block restore** — Detect write protection from NXP pointer/condition metadata, authenticate once with the saved write password using randomized SET_PASSWORD, then write and read back each valid block. Unprotected and non-SLIX NFC-V restores retain their existing path. Includes protection/payload tests and cancellation-only on-device coverage; physical writes require compatible hardware.
- **NFC: SLIX specific reads** — Extra Actions adds Read SLIX with UID-based model validation, block counts, cancellation, and result Save.
- **NFC: SLIX2 protection metadata** — Read NXP system information with command AB, capturing Protection Pointer, Protection Condition, and EAS/PPL lock state without blocking ordinary dumps when unsupported. Save/load Momentum-compatible fields with strict boolean parsing, host tests, and synthetic on-device coverage; live reads require a compatible SLIX2 card.
- **NFC: SLIX2 originality-signature capture** — Read the optional 32-byte signature with NXP command BD without preventing ordinary block dumps when unavailable, and save/load Momentum-compatible Signature data. Includes bounded parser tests and a synthetic on-device fixture; live RF capture requires a compatible SLIX2 card.
- **NFC: Smartrider supported-card parsing** — Added Classic 1K key/block validation, balance, concession, serial, purchase and auto-load values, plus ten timestamp-sorted trip records with leap-day conversion and bounded Info history navigation. Synthetic host tests and saved-card HIL cover the workflow without real card data.
- Added Luhn-validated Social Moscow identity, OMC and validity details, plus shared Mosgortrans Metro/Ground parsing and Info navigation.
- **NFC: ST25TB specific reads** — Extra Actions adds Read ST25TB with wrong-family rejection, typed block counts, cancellation, and result Save.
- **NFC: ST25TB saved-block restore** — Card Actions → Restore Dump now supports typed ST25TB files with confirmation, validity filtering, cancellation, and RFAL write/read-back verification. System OTP data is preserved rather than written. Includes lifecycle tests and a cancellation-only on-device fixture; physical writes require a compatible card.
- **NFC: typed ST25TB reads and persistence** — Identify all six Momentum card types from the UID, read the correct 16/64/128-block range and System OTP Block, show the compact model name, and save/load ST25TB Type and OTP metadata alongside block dumps. Includes host mapping/lifecycle tests and a synthetic 128-block on-device fixture; live reads and block writes require compatible hardware.
- Add bounded TRT, Sonicare, MyKey, CSC, H World, Metromoney, WashCity, Microel, MiZIP, HI, Aime, Two Cities, Banapass, Umarsh, Myki, ITSO, and All-In-One supported-card parsers with synthetic tests and Info views for transit, hotel, game-card, balance/credit, UID, access-code, date, and card-number details.
- Add the Momentum HID Classic parser with sector-key verification, sentinel-delimited 1–63-bit credential decoding, synthetic boundary/invalid-input tests, an exact-screen `nfc-hid-info` case, and a dedicated bit-length/credential Info view.
- Add the Momentum Opal DESFire parser with aligned packed-record decoding for serial/check digit, transaction, signed balance, timestamp, numeric mode/usage IDs, weekly journeys, and card flags; include host boundary/invalid-input tests and exact-screen `nfc-opal-info` coverage.
- **NFC: restore saved Type 2 Tag dumps** — Card Actions → Restore Dump writes valid NTAG/Ultralight pages with optional 4-byte NTAG or 16-byte ULC authentication, user-data/key/config ordering that avoids premature lockout, per-page read-back verification, and BACK cancellation with partial-write reporting. Invalid pages, NTAG PWD/PACK, and unknown all-zero ULC key pages are skipped. Host tests cover ordering and write eligibility; physical verification requires a writable T2T fixture.
- **NFC: Type 4 Tag NDEF listener emulation** — ISO-DEP listeners now handle NDEF application selection, CC/NDEF file selection, partial READ BINARY, and bounded UPDATE BINARY with standard status words instead of routing APDUs to the T2T handler. Selection resets on activation and responses use RFAL TX completion. Host tests cover application/file selection, CC/NLEN/data reads, updates, malformed lengths, and capacity errors; physical T4T reader validation requires a compatible fixture.
- **NFC: Type 4 NDEF persistence** — Save Momentum-compatible `NDEF Data Size` and repeated 16-byte `NDEF Data` lines, reload them with bounded exact-length validation, and show saved message size in Type 4 Info. Host wiring and an on-device repeated-line fixture cover the workflow.
- **NFC: Type 4 Tag NDEF writing** — NDEF Maker now falls back from Type 2 to Type 4 tags when no custom key is set. It validates writable CC metadata and capacity, sends bounded MLc-aware UPDATE BINARY chunks, and commits NLEN only after the complete payload succeeds. Host tests cover CC validation and RF sequencing; physical writes require a compatible writable card.
- Added bounded two-block decoding for every Momentum Mosgortrans layout (2, 6, 8, A, C, D, E1–E6, FCB, and F0B), plus Troika 1K/4K key checks and Metro/Ediny/TAT Info pages.
- **NFC: Type 4 Tag specific reads** — Extra Actions adds Read Type 4 Tag through the shared worker, with wrong-family rejection, NDEF byte counts, cancellation, and result Save.
- **NFC: Ultralight C dictionary attack and bundled keys** — Try user and system 16-byte-key dictionaries in bounded, cancellable fresh read sessions. The release asset ZIP now installs Momentum's public ULC dictionary at `NFC/system/mf_ultralight_c_dict.nfc` with source provenance.
- **NFC: persistent Ultralight C user keys** — Extra → ULC Keys adds, lists/selects, and deletes 16-byte keys in `NFC/system/mf_ultralight_c_dict_user.nfc`; selected keys integrate with authenticated reads and listener emulation. Prevents duplicate additions, honors Show Keys for key text, bounds picker allocation to 512 keys/8 KiB, and preserves comments/unrelated keys with backup/restore deletion. Host formatting tests and on-device synthetic add/select/delete/cleanup pass; existing personal dictionaries skip HIL mutation.
- **NFC: Ultralight C authenticated listener emulation** — Emulate both ULC 3DES AUTH stages with Momentum-compatible IV chaining, retain successful session keys for emulation, enforce AUTH0/AUTH1 read/write restrictions, and reset authentication between reader activations. Corrects reader-side final-response IV verification to use the encrypted request block. Host tests cover OpenSSL vectors, full reader↔listener interoperability, tampering, wrong keys, and page access; physical reader validation requires a ULC-compatible fixture.
- **NFC: MIFARE Ultralight C authentication** — Detect Ultralight C with the 3DES AUTH command, authenticate using Momentum's published sample key or a custom 16-byte key from Extra Actions, read the 48-page layout, and write NDEF only within authenticated user pages 4–39. Protect key pages 44–47 with the existing key-visibility setting. Includes known-answer, tamper-rejection, malformed-input, and write-range tests.
- Added Ventra product, OTP ride state, RTC-aware expiry, TVM/count details, and two ordered transaction pages with deterministic parser tests.
- **NFC: Xiaomi Air Purifier authentication** — Extra Actions adds Momentum-compatible UID-and-SHA-1 password derivation with session cleanup and result Save; shared one-block SHA-1 code also serves Disney Infinity key derivation.
- **NFC: Zolotaya Korona supported-card parsing** — Added signature and strict BCD validation, full card text, region, current/previous balances, refill amount/counter/machine/timestamp, trip track/validator/timestamp, and status/sequence/discount fields. Four dedicated Info pages, synthetic host tests, and saved-card HIL cover the workflow.
- **NFC: Zolotaya Korona Online parsing** — Added strict BCD card-number validation with the required 9643 prefix, 15-digit suffix formatting, eight tariff mappings, region decoding, and a dedicated Info view. Synthetic host and saved-card HIL fixtures cover valid and damaged cards.
- **OTA: essential asset installation** — Hapax firmware downloads now also install the release-matched essentials package before offering the update. The bounded stored-ZIP installer accepts only apps, NFC resources, universal IR controls, and the Models DB; verifies every file CRC; uses temporary files and cleanup; and leaves unrelated SD-card content untouched.
- **RFID: Carrier-specific reads** — Utilities now offers Read ASK Only (125/128/134.2 kHz) and Read PSK Only (62.5 kHz). Filtered reads start on the correct carrier and restore automatic carrier cycling on exit.
- **RFID: CLI RAW analysis** — Add `rfid raw_analyze <path>` with bounded chunk streaming, pulse/duration statistics, decoder-registry attempts, protocol data output, and file cleanup.
- **RFID: CLI RAW capture** — Add `rfid raw_read <normal|ask|indala|psk> <path>` using the existing bounded five-second streaming writer, direct noninteractive paths, existing-file protection, and complete radio/partial-file cleanup.
- **RFID: Momentum-compatible typed CLI** — Add `rfid read [normal|ask|indala|psk]`, typed `write`/`emulate`, and `raw_emulate <path>` with bounded parsing and direct worker initialization, without temporary files.
- **RFID: Saved RAW emulation and info** — Load valid Momentum-compatible RAW ASK/PSK files into the existing 7,200-pulse TX buffer, emulate with BACK cancellation and re-entry, and show frequency, duty cycle, and pulse count. Saved RAW actions omit protocol-only Write/Edit. Includes strict chunk decoding, malformed-input tests, bounded temporary storage, and on-device lifecycle/file-cleanup validation; off-air decoding requires a receiver fixture.
- **RFID: RAW ASK/PSK capture and file compatibility** — Capture five seconds at fixed 125 kHz or 62.5 kHz into Momentum-compatible `.ask.rfid` or `.psk.rfid` files with bounded cancellation, overrun detection, and partial-file cleanup. Includes header, varint-pair, chunk, malformed-input, and on-device file validation.
- **RFID: Stream large RAW files** — Validate complete files, show the full 32-bit pulse count, and emulate beyond 7,200 pulses using two banks from the existing allocation. ISR bank-switch notifications trigger task-only SD refills, retained chunks resume by pair offset, and stop/deinit releases the file and chunk buffer. `rfid-raw-emulation` passes with 7,201 synthetic pulses; independent RF decode remains a receiver-fixture skip.
- **RFID: Incremental RAW stream parser** — Preserve partial level/duration varints across arbitrary input chunks, reject malformed or incomplete records, propagate callback failures, and count beyond the legacy 7,200-pulse buffer limit with fixed storage. Host tests cover every split position and 7,201 pulses; interrupt-safe TX prefetch integration remains tracked.
- **RFID: saved-key RPC emulation** — added deferred RPC `0x93` load, `0x94` start, `0x95` stop, `0x96` typed T5577 write, and `0x97` bounded read operations with protocol/credential responses for saved typed and RAW ASK/PSK LF-RFID keys, with strict paths/state, bounded startup, synchronous carrier teardown, USB-reset cleanup, and synthetic typed/RAW HIL coverage.
- **RFID: write saved cards and set T5577 passwords** — Saved → Write + Password accepts and confirms an 8-hex-digit password, requires explicit write confirmation, writes data blocks before the block-7 password and password-enabled config, then uses the existing protocol read-back/retry flow. Rejects layouts that need block 7 for card data and preserves normal writes and RAW actions. Host tests cover sequence ordering and invalid layouts; on-device entry/cancel/re-entry passes without a write. Physical password/read-back validation requires a writable T5577 fixture.
- **Sub-GHz: Momentum-compatible carrier CLI tools** — added bounded `subghz tx_carrier` and `subghz rx_carrier` sessions with frequency validation, regional TX enforcement, BACK cancellation, RSSI reporting, complete radio cleanup, and opt-in `subghz-cli-carrier` hardware coverage.
- **Sub-GHz: packet chat CLI** — Add `subghz chat [frequency] [0] [message]` with the Momentum GFSK10K profile and sync word, variable-length CRC-protected 1–60-byte packets, interactive line editing and Enter-to-send packet TX, plus Ctrl+C/BACK cleanup. The optional message supports one-shot automation.
- **Sub-GHz: file encryption CLI** — Add `subghz encrypt_keeloq` and `encrypt_raw` with strict source/destination/IV arguments. Both write M1's AES-256-CBC encrypted container using the requested IV, with bounded allocation, failure cleanup, and host/on-device fixtures.
- **Sub-GHz: Momentum-compatible Princeton CLI TX** — added `subghz tx` with Momentum defaults, bounded repeat/frequency/timing validation, internal-device selection, temporary-key cleanup, and focused `subghz-cli-tx` hardware coverage.
- **Sub-GHz: file-based CLI transmission** — added Momentum-compatible `subghz tx_from_file` defaults and validation, key-file repeat overrides, complete Flipper/native RAW repetition, cancellation, direct native NOISE streaming, and `subghz-cli-tx-file` hardware coverage.
- **Sub-GHz: live CLI receiving** — added Momentum-style `subghz rx [frequency_Hz [0]]` with AM650 decoding, a one-second bounded listen window, up to three full-width results, Protocol Filter support, non-radio event preservation, complete radio cleanup, and focused repeated-invocation HIL coverage.
- **Sub-GHz: live RAW CLI capture** — added `subghz rx_raw [frequency_Hz]` with a one-second/24-sample bound, signed mark/space output, shared radio cleanup, and repeated no-fixture HIL coverage that never logs ambient samples.
- **Sub-GHz: offline RAW CLI decoding** — added `subghz decode_raw <path>` using the full protocol registry, with decoded key/protocol/repeat output, bounded result storage, heap-backed pulse workspace, and focused `subghz-decode-raw` hardware coverage that preserves Protocol Filter settings.
- **Sub-GHz: key Repeat persistence** — Flipper and native key files now retain and honor `Repeat: 1..255` through generic, custom, and KeeLoq replay paths; omitted fields retain protocol defaults.
- **Documentation:** added a source-audited Momentum Sub-GHz parity matrix covering protocol registries, file formats, workflows, CLI, RPC, and validation.
- **Sub-GHz: application RPC transmission** — added native load-file, press, and release commands with validated Flipper/native inputs, repeating TX, completion-event servicing, state/error responses, and release or USB-reset cleanup; added two-cycle `subghz-rpc-tx` hardware coverage.

### Changed

- **External apps: bounded API export table** — Source-audited all 14 bundled app ELFs and retained the 98 firmware symbols their relocations require. Removed unreferenced exports and reduced the fixed table capacity from 256 to 128 entries, reclaiming flash and static RAM while preserving bundled-app loading and core font assignments.
- **BadBT: shared DuckyScript parsing** — Reuse the tested BadUSB key-name, modifier, and line-count parsers, removing duplicate firmware code while preserving script behavior.
- Moved all 91 CharlieCard type labels into a bundled SD resource, recovering 792 bytes of FLASH while preserving exact type display and unknown-ID fallback.
- **Build: shared CLI token parsing** — NFC APDU/raw/dump and IR decode now share bounded option, hex, decimal, and path token helpers, reclaiming 96 bytes of FLASH without changing accepted command forms.
- **CLI: reduced flash usage** — consolidated the ten `mtest` help functions and dispatch branches into a table-driven group handler and rewrote every group as a concise command list, reclaiming firmware space without dropping commands. Redundant `mtest` diagnostic prefixes are removed while retaining the result text, identical missing-parameter responses share one helper, and redundant command-announcement logs are removed while errors and measurements remain visible.
- **NFC CLI: compact command overview** — retain command-specific usage errors while shortening the general NFC command list to reclaim FLASH for protocol work.
- Moved Clipper agency and zone/station labels into bundled SD resources, recovering 1,064 bytes of FLASH while retaining exact on-device label coverage and fallbacks.
- **NFC/RPC: shared CCITT CRC helper** — Reused one nibble-table CRC-16/CCITT implementation for RPC framing and raw FeliCa exchange, preserving RPC behavior and reducing the shared lookup table from 256 to 16 entries.
- **Firmware update UI: shared helpers** — Reuse source/release loading, ESP32 lifecycle, message, confirmation, progress, result, and error implementations for STM32 and ESP32 downloads, preserving the existing update UX while reducing flash usage.
- Documentation: Mark `m1-assets-essential.zip` as required from v0.9.11.0 in README, the Web Updater, development guidance, and generated releases. Add explicit manual/DFU extraction instructions for copying `apps/`, `NFC/`, `IR/`, and `SubGHz/` to the SD-card root.
- **Build: smaller Release firmware and apps** — Enable constant folding and remove an unreachable duplicate T2T command dispatcher whose active path remains `ceT2TDirectLoop()`. The shared toolchain applies the same options to local and GitHub builds.
- **Radio/system math: smaller firmware** — Use exact integer synthesis for Si4463 frequency registers and float-only battery/profile calculations, and disable FatFs' unused floating-point and long-long `f_printf` formatters. Register-value fixtures cover all frequency bands and common channels.
- **Display: shared bold font** — Main/run menus, the splash, games, and Meshtastic use the existing squeezed bold font, removing the separate Helvetica payload while retaining selected-text contrast.
- **UI: shared game text font** — bundled games and the existing scripting font alias now use the shared bold font with the same ascent and lowercase coverage, removing a separate 1,264-byte payload.
- **UI: shared regular sub-menu font** — built-in and external apps use the regular squeezed payload for normal text, while the existing `NokiaSmallPlain_tf` scripting name remains as an alias with the same ascent and lowercase coverage.
- **Settings: shared large-menu font** — Large text uses the existing readable `profont17_tr` payload, preserving lowercase text and row spacing while reclaiming the separate large-menu font storage.
- Consolidated the large-text macro and bundled games on the existing 17-pixel `profont17_tr` font, removing the duplicate `VCR_OSD_tu` payload while preserving text height and source-level app compatibility.
- Reused the existing reduced-charset `helvB08_tr` bold font for main-menu text and removed the duplicate full `helvB08_tf` payload. ASCII glyphs and bundled-app compatibility are preserved while freeing FLASH for the additional quick remotes.
- **Display: shared main-menu logo font** — The two-character M1 label uses the existing 6x10 font, removing the dedicated Pixellari payload while retaining the logo layout.
- **Display: shared power-warning font** — consolidated Reboot and Power Off warnings on the existing large `profont17_tr` payload, preserving centered readable layouts while reclaiming FLASH for user-facing features.
- Consolidated run-menu and bundled-game text on the existing 8-point bold `helvB08_tr` font, removing the duplicate full `courB08_tf` payload and recovering FLASH. All 14 external-app launch checks plus CAN and legacy app HIL coverage pass.
- **Display: shared font payloads** — Main-menu/keyboard text now reuses the existing sub-menu font, while the in-repo 6×10 app/logo users and the existing app API alias reuse the 5×8 payload. This preserves lowercase coverage and symbol compatibility while reclaiming 542 bytes before code-generation variance.
- **Display: unused font payload removed** — Removed the `spleen5x8_mf` application API export after source-auditing core and bundled apps found no users. This unlinks 1,586 bytes of font data without changing existing display-role assignments or fonts used by repository apps.
- **NFC/RFID: shared Gallagher table** — Use one descramble table for Gallagher card and credential decoding, preserving both parsers while reducing flash usage.
- **Infrared: consistent error dialogs** — unsupported protocol and RAW loading errors use the standard BACK-dismissed message box, reclaiming flash for hold-to-repeat support.
- **Internal memory consolidation:** shared the IR Favorites/Recent path-list workflow and bounded persistence codecs, and consolidated repeated NFC Info drawing exits, preserving their UI while keeping new protocol features within the flash limit.
- **Infrared: remove unreachable legacy browser** — Removed the unused recursive directory browser superseded by the active file-browser path, simplifying maintenance without changing reachable menu behavior.
- **Infrared: shared Flipper file loading** — Universal Remote and Quick Remote now use one bounded loader for both Flipper signal and library files, removing duplicate adapters, header/parsing loops, and named-RAW searches while reclaiming firmware flash. Custom Remote error screens and Universal Remote RAW/TX result screens also use shared renderers with unchanged text and timing.
- **Infrared: shared protocol mapping** — consolidated Flipper/IRMP protocol names and aliases while preserving strict universal-browser parsing and case-insensitive compatibility APIs, reclaiming firmware flash for further IR features.
- **Documentation:** added a source-audited Momentum infrared parity matrix covering protocols, saved/learned workflows, quick remotes, CLI, RPC, validation, and memory.
- **Infrared: reduced remote flash usage** — consolidated duplicate any-key/BACK dismissal loops across universal and quick remotes into one shared key-event helper, preserving TX and cancellation behavior while reclaiming 256 bytes of firmware flash.
- **Infrared: shared navigation and smaller persistence code** — Quick Remote now uses the existing navigable file picker, and Universal, Quick, and Custom action menus share one submenu navigator. Last-used paths use bounded FatFs line I/O while preserving blank category entries. These consolidations preserve IR workflows and provide flash headroom for supported NFC card parsers.
- **Infrared: shared TX implementation** — CLI, Custom, Quick Remote, and Universal Remote now use common parsed/RAW start and bounded-wait helpers while retaining scene-driven completion. Removing Quick Remote's duplicate RAW buffer reclaimed 1,040 bytes of RAM and 696 bytes of flash; `ir-raw-tx` covers repeated saved-RAW transmission and cleanup.
- **Build: single-partition LTO** — Link the firmware with `-flto-partition=one` to enable whole-image optimization and deduplication, preserving all NFC MFU functionality within the FLASH limit.
- **Sub-GHz: shared Manchester helpers** — Link single decoder, waveform-row, and bit-reversal implementations instead of emitting identical copies across protocol modules, recovering firmware flash without changing codec behavior.
- **NFC CLI: shared exchange dispatch** — raw, MIFARE Ultralight, and APDU commands now share parse/run/result handling with unchanged usage errors and cleanup.
- **NFC: Smaller DESFire persistence path** — Consolidate version, application, file, key, and data hex serialization into one bounded helper with truncation rejection and host vectors. Share PICC/application key loading, UID/PMM/FeliCa formatting, and FeliCa/DESFire Info page setup while preserving the existing `.nfc` representation and display layouts, reclaiming firmware flash for further protocol work.
- **NFC: smaller bounded hex formatting** — Replace per-byte and line-wrapper printf formatting with direct bounds-checked hex writes, preserving saved-file and Info output while reducing firmware flash use and formatting overhead. Includes exact-capacity and malformed-input regression tests.
- **NFC: consolidated saved-card loading** — unified text and binary profile path construction, storage error handling, and context path persistence while retaining both formats and reclaiming 8 bytes of flash.
- Documentation: Added a source-audited Momentum NFC capability matrix covering protocol read/write/emulation, tools, CLI/RPC, and supported-card parsers.
- **NFC: smaller raw activation formatting** — Reduced raw NFC-A activation-reporting FLASH use by 148 bytes while preserving Momentum-compatible output and bounded maximum-length UID handling.
- **NFC: shared specific-read display paths** — Classic and the other specific readers share prompt and result drawing helpers, reducing flash use without changing their actions.
- **NFC UI: shared data rendering** — Consolidated Type 2 page views and Fuzzer setup/running headers to reclaim FLASH while preserving their content and controls.
- **NFC: shared specific-read lifecycle** — Classic, Ultralight, DESFire, Type 4, EMV, NTAG4xx, and FeliCa share bounded read completion/cancellation, prompt/result drawing, and existing hex formatting, reclaiming flash while preserving their actions.
- **NFC: smaller private storage paths** — Compile out storage-layer trace logging that could include card UIDs and file paths. Load/save error return codes and UI behavior are preserved, while firmware flash use is reduced for additional protocol work.
- **NFC: recover protocol flash headroom** — Compile out PicoPass poller/listener, NFC worker, application-init, and RFAL listener trace logs while preserving their status handling and RF behavior. Default firmware logging is error-only with a compile-time `M1_LOG_LEVEL` override that can restore warnings and verbose logs, while normal CLI output remains enabled. This avoids card-content traces and frees flash for remaining Momentum parity work. Supported-card result initialization and monetary rendering are also shared across parsers to reduce flash growth.
- Documentation: Add first-install DFU and essential-asset instructions for users coming from stock Monstatek, C3, and SiN360. README and every generated release now explain browser/OTA installation, compatible saved-file migration, overwrite choices, and preservation of unrelated SD-card content.
- **Firmware: bounded parser consolidation** — Replace selected NFC, profile, BadBT, and Sub-GHz `sscanf` paths with shared bounded token/numeric helpers, reducing duplicated parser code and improving malformed-input handling.
- **Build: smaller profile float parsing** — Replaced the libc `strtod()` dependency with a bounded parser for the profile format's three-decimal values, reclaiming flash while retaining decimal and exponent input support.
- Documentation: Added a source-audited Momentum 125 kHz RFID matrix covering every protocol, encoders/T5577 writers, RAW workflows, carrier-specific reads, password operations, RPC, and file interoperability.
- **Firmware: reclaimed diagnostic storage** — Removed redundant SD-buffer trace messages without changing buffering, queueing, writes, or error handling.

### Fixed

- **CLI: RPC-safe Ctrl+C input** — Distinguish raw terminal input from binary RPC frames so sequence bytes and file payloads containing `0x03` no longer trigger false cancellation. Single-byte ETX and interactive text remain supported, with host regression coverage.
- **External apps: font compatibility** — Resolve legacy `VCR_OSD_tu`, `courB08_tf`, and `helvB08_tr` symbols through existing shared font payloads and use those fonts directly in bundled apps. The external-app HIL now rejects the observed missing-symbol screen.
- **Tests: NFC host stub dependency** — Include the RFAL base types in the NFC host stub so full clean test builds compile the production NFC header chain. The Crypto-1 host targets also include the directory providing `mfc_layout.h` for clean rebuilds.
- **Infrared: CLI watchdog/boot-loop fix** — replaced parsed/RAW TX and universal-remote `sscanf` paths with bounded token and numeric parsing. Malformed commands, decoded reception, parsed/RAW/512-sample/legacy TX, and subsequent RPC now pass on-device without watchdog resets.
- **Infrared RPC watchdog reliability** — Removed the RPC task's blocking one-shot/send-release waits. Both operations now complete through the existing asynchronous TX poll and immediate bounded hardware cleanup, so no IR watchdog exemption is needed. The full HIL case plus five fresh-boot stress cycles pass with final PING health and fixture cleanup.
- **Infrared: reliable multi-signal Send All** — file-level and CLI brand transmission now share the proven parsed/RAW completion and cancellation wrapper, and the 200 ms inter-frame delay occurs before the next transmitter initialization so subsequent signals complete reliably.
- **NFC: preserve 10-byte NFC-A UIDs during emulation** — emulation-data storage, saved-card listener discovery, active-device data, and UID formatting now retain RFAL's full 4/7/10-byte lengths instead of reducing 10-byte identities to four bytes. Synthetic RPC and existing CLI emulation sessions cover the change.
- **NFC: saved ATS restoration** — Type 4 listener emulation now restores valid saved FSCI, FWI, SFGI, DID, optional interface-byte presence, and historical bytes, with bounded malformed-input handling and RFAL-supported bitrate filtering.
- **NFC: DESFire single-DES fallback** — corrected native `0x0A` authentication to use an 8-byte DES schedule for arbitrary keys instead of inheriting 2-key 3DES behavior, with an independent OpenSSL CBC regression vector.
- **NFC: legacy Ultralight detection** — Type 2 reads now follow Momentum's page-41 probe after GET_VERSION and Ultralight-C detection fail, reading 42-page NTAG203 or 16-page original Ultralight layouts instead of assuming an NTAG213-sized tag.
- **NFC: MIFARE Classic encrypted-parity poller frames** — AUTH responses and encrypted READ commands now encrypt data and parity together and transmit exact 9-bit-per-byte frames through RFAL. Host vectors verify cipher ordering, parity, 18-byte bounds, and invalid inputs; physical card validation requires a compatible fixture.
- **NFC: Type 2 lock-aware emulation writes** — Enforce read-only UID pages, static/dynamic lock bits, AUTH0/PROT/CFGLCK, and Momentum-compatible one-way static-lock, dynamic-lock, and capability-container updates across selected sectors.
- **NFC: Ultralight password and access enforcement** — Saved-card PWD_AUTH now validates the stored password, tracks auth limits, returns the actual PACK, and enforces AUTH0/PROT/CFGLCK plus protected-counter access; unavailable configuration fails closed. Unknown, malformed, and rejected commands now clear both password and Ultralight-C authentication state, matching Momentum's command post-processing.
- **NFC: MFU GET_VERSION layout** — Correct the report field offsets to Momentum's header/vendor/product/subtype/major/minor/storage/protocol order and add realistic NTAG213 coverage. Model classification now selects UL11/UL21, NTAG213/215/216, and NTAG I2C/I2C Plus capabilities for counter, tearing, and signature output.
- **NFC: NTAG I2C general reads** — Added model-specific 1K/2K and Plus capacities, Momentum-compatible linear-to-sector/register mapping, and 16-bit page iteration using RFAL sector selection. This fixes 2K page-counter overflow and permits bounded reads across sector and session-register boundaries.
- **NFC: NTAG I2C dump restore** — Restores now translate saved linear pages to the correct sector and physical register addresses, write configuration last, skip credential/session pages, and verify every write by read-back. NDEF Maker uses the same sector-aware verified writes and rejects records that would cross into configuration or session pages.
- **NFC: retained raw-session validation** — Reacquire the activated RFAL device before reusing a keep-field raw session, returning a no-card error after lost activation instead of an internal protocol error.
- **NFC: Read and reader-detection reliability** — Prevent stale read-complete notifications after cancellation, initialize listener roles once, and stop and clean up the NFC worker before module exit. Allow MIFARE Classic Detect Reader to transmit AUTH nonces and recover keys from partial card reads without requiring a completed dump.
- **NFC: Momentum-compatible saved UID order** — Always save ISO15693 UIDs E0-first and ST25TB UIDs in Momentum-normalized order while retaining wire order for RF commands. Load either ISO15693 direction, distinguish typed ST25TB files from legacy untyped M1 dumps, and normalize Flipper imports. Adds reversal, identification, and saved-card regression coverage.
- **NFC: correct SLIX privacy unlock transaction** — Replace the prior single-command flow with Momentum-compatible GET_RANDOM_NUMBER (B2) and XOR-protected SET_PASSWORD (B3), including response validation and temporary-key cleanup. Host tests cover random parsing and a known payload vector; live unlock requires a compatible SLIX card.
- **NFC: preserve NFC-A listener type and NFC-DEP selection** — saved Type 4 cards using SAK `0x60` now enter the Type 4 listener instead of the Type 2 path, and active-device configuration retains the saved SAK instead of forcing every non-Type 4 card to Type 2. Host tests and mixed-type RPC emulation cover the change.
- **Tests: isolated PCAP auto-index fixture** — Run the PCAP auto-index test in a unique temporary directory so shared directory permissions or stale captures cannot cause false failures.
- **Radio and OTA review fixes** — Bound every ISO-DEP response copy to its destination; insert an idle slot instead of replaying an exhausted LF-RAW bank; retain NFC fields only after a successful exchange with a current activated device; and use shared backup/rollback file replacement so failed OTA renames preserve existing assets.
- **RPC/Sub-GHz: prevent converter stack watchdog reset** — Increase the RPC task stack from 16 KB to 20 KB after measuring only 230 bytes free before key-encoder dispatch. Also release raw-sampling buffers on initialization errors and skip ProtoPirate/Hitag2 preparation for unrelated protocols.
- **Settings: Text Size view restoration** — changing between Small, Medium, and Large recomputes the minimal scroll offset for the selected row, so cycling back restores the original visible items.
- **Sub-GHz: strict bounded CLI parsing** — replaced `sscanf`/`%n` parsing in TX, RX, carrier, and file commands with shared bounded token helpers. This preserves Momentum defaults and device-0 handling, rejects malformed/trailing input with unchanged outputs, and removes watchdog-prone scanner paths.
- **Sub-GHz: replay watchdog and idle timeout** — Blocking TX now services the watchdog while waiting, aborts after ten seconds without events, returns an error, and performs normal queue/radio cleanup instead of resetting during CLI replay. Large Sub-GHz file-parser contexts use checked, bounded heap allocations to reduce CLI stack pressure.
- **Settings: Update image browsing** — STM32 and ESP32 image pickers now open at the SD-card root so images can be selected from any folder.

## [0.9.10.3] - 2026-12-24

### Added

- **NFC: on-device iClass elite key recovery** — Capture reader authentication MACs with loclass CSNs, save checked Proxmark-compatible capture files, recover and verify custom elite keys offline with progress and cancellation, and use recovered keys for subsequent card reads.

### Changed

- **Documentation: NFC contributor skill** — Add NFC transport, public-default-key provenance, read-result integrity, lifecycle, testing, and HIL guidance to the modular skill index.

### Fixed

- **NFC: iClass/PicoPass read reliability** — Configure RFAL's dedicated PicoPass mode and timing, restore NFC-V before standard-tag fallback, preserve unreadable-block validity, and show 2Kbit capacity, Kd/legacy authentication status, and read/unread counts on the result screen.

## [0.9.10.2] - 2026-12-24

### Fixed

- **OTA WiFi readiness** — Reconcile the STM32 cached connection flag with the native ESP32's live station state before HTTP and OTA operations. This prevents stale state from blocking Hapax and third-party firmware catalogs after reboots, transport reinitialization, or external connection changes. Hold the ESP32 foreground lease across each OTA operation to prevent relay contention during sequential native HTTP requests. Add exhaustive state tests, release-parser coverage, and opt-in Hapax/SiN360 catalog HIL cases that cancel before download.

## [0.9.10.1] - 2026-12-24

### Added

- **Firmware Download: SiN360 sources** — Added SiN360 STM32 and ESP32 GitHub releases to new and existing source catalogs. STM32 downloads use the CRC-augmented `_SD.bin` asset; ESP32 downloads use `m1_esp32_merged.bin` and its MD5 sidecar.

### Changed

- **Firmware: flash consolidation** — Unified AES-128 and AES-256 on the existing tiny-AES core and packed Sub-GHz registry flags/type/filter into one 16-bit word, retaining all protocol and crypto behavior while reclaiming flash space.
- **Build: release toolchain** — Restored the distribution ARM toolchain packages; keyed release size comparisons use the measured 6,244-byte injected-key cost rather than attributing that difference to compiler versions.

### Fixed

- **Settings: SD-card firmware updates** — Fixed STM32 image-path corruption and stale file-browser selection caching, and made valid STM32/ESP32 image selections proceed directly to a Flash/Cancel prompt. Cancelling closes the image without flashing; focused HIL coverage exercises both paths with temporary validated fixtures.
- **UI: WiFi connecting indicators** — Replaced the ambiguous main-menu and splash/home hourglass bitmaps with clearer framed icons containing visible upper and lower sand chambers.
- **Release build flash headroom** — Compress the ESP32 ROM-stub payloads and expand them into temporary heap memory only during upload, recovering enough FLASH for keyed release builds without removing firmware functionality. Add host regression coverage plus `esp32-stub-decode` and `esp32-stub-upload` on-device HIL cases.

## [0.9.10.0] - 2026-12-23

### Added

- **Sub-GHz: Alps FWB1U545** — add 433.92 MHz FSK Manchester reception with
  preamble/button/ID validation and timing tolerance. Save FoxFW-compatible keys
  with complete Raw frames, and import legacy FoxFW keys without Raw.
- **Sub-GHz: Astrostart 2000** — add 372.4 MHz PPM reception with inverse-byte
  and ID-checksum validation, FoxFW-compatible saved keys, and three-copy replay.
  Add the 372.40 MHz preset with legacy settings-index migration.
- **Sub-GHz: Audi V3 keyed TX** — verify owner-supplied BCM2 AES key, car value,
  and key ID against captures, then transmit counter + 3 frames with button selection,
  fresh MAC, and checksum.
- **Sub-GHz: Audi V3** — add FoxFW and BCM2 AM/FM reception with sum validation,
  inverted/lost-final-bit recovery, and `Btn`/`Cnt`/`Chk`/`Data` key persistence.
- **Sub-GHz: Audiovox PRO-OE3B** — add 303 MHz OOK PWM reception with inverted
  ID/button validation, FoxFW-compatible saved keys, and three-copy sync-aware
  replay. Host tests include actual rtl_433 recording pulses.
- **Sub-GHz: Renault 1-Button and Isuzu Static** — add capture-validated
  Manchester reception, XOR/header/lead and repeated-frame timing gates, and
  Renault's auxiliary check-byte persistence in Flipper/native captures.
- **Sub-GHz: BelKorn rolling-code codec** — add validated 118-bit reception, per-remote origin recovery, next-counter and one-hot-button TX, and wide `Data` persistence with exhaustive counter tests.
- **Sub-GHz: BMW CAS3 PPM** — add variable-length 64–128-bit AM reception and
  exact three-copy replay with `Key`/`Data` persistence and tail-aware frame sync.
- **Sub-GHz: BMW** — add 128-bit Manchester reception with sync/button/fixed
  field validation, full auxiliary-word persistence, and three-copy TX that
  restamps buttons while preserving the 17-bit counter and encrypted hop.
- **Sub-GHz: BMW FZV** — add 64-bit AM reception with differential-Manchester
  recovery, two-copy confirmation, duplicate suppression, and cleartext ID output.
- **Sub-GHz: BMW/Mini V3** — add AM/FM Manchester reception with sliding header
  recovery, CAS3 XOR validation, release/type handling, and 64-bit key persistence.
- **Sub-GHz: BMW V2** — add 56-bit AM Manchester reception with framing and
  rolling-field validation, plus `Serial`/`Cnt`/`Hdr`/`Trl` key persistence.
- **Sub-GHz: BMW/Mini V3 keyed TX** — verify owner-supplied CAS3 credentials,
  recover stale full counters, and transmit four next-code frames using `Hitag2 Key`,
  `Hitag2 UID`, and `Hitag2 Counter` fields.
- **Apps: CAN Bus moved to GPIO** — Meshtastic and CAN Bus now install under `apps/GPIO`; the empty Sub-GHz app category is removed. CAN sniffer, send, and saved screens run as an external app, and the built-in CAN scene is removed to recover firmware flash. HIL covers sniffer start/stop/re-entry and Send Frame/Saved lifecycle without transmitting.
- **Sub-GHz: Chrysler Car Remote** — add 315 MHz row-wise PWM reception with
  checksum and multi-button validation, two-packet press reporting, ID recovery,
  and saved-capture support. This air format is separate from Chrysler V0.
- **Sub-GHz: Code Alarm FRDPC2002** — add OOK Manchester reception with exact
  60-bit framing, tolerance-aware row handling, folded 24-bit remote IDs, native
  button codes, and saved-capture support.
- **Sub-GHz: Compustar 1WG3R** — add row-aware OOK PWM reception with inverse-byte
  validation, duplicate suppression, secondary-mode batches, FoxFW-compatible
  36-bit keys, and three-copy replay. Valid Compustar frames now bypass the
  overlapping Scher-Khan static decode.
- **Sub-GHz: Continental-KR5V2X** — add checksum-gated 112-bit FSK Manchester
  reception with sequence/button recovery, complete Raw persistence, and FoxFW
  Continental RKE key compatibility.
- **Sub-GHz: Datsun Lada** — add verified 88-bit FSK reception, rolling
  next-counter/button transmission with counter tails, and complete Raw key files.
- **Sub-GHz: Fiat Ducato V0** — add 71-bit Manchester reception with preamble,
  serial, and CRC-status handling plus CRC/Hop/full-frame Data persistence in
  native and Flipper formats.
- **Sub-GHz: Telcoma/Cardin EDGE and Cardin S508** — add channel-aware EDGE reception/transmission and S508 128-bit FSK reception with both sync polarities, level-biased timing, and `Key`/`Data` persistence.
- **Sub-GHz: Elero receiver** — decode variable-length FSK PCM blind/awning
  remote frames with PN9 de-whitening, CRC validation, command/counter recovery,
  high-rate capture support, and an exact 869.4 MHz preset.
- **Apps: categorized external games, media, and tools** — bundle ten games, Music Player, Hex Viewer, and CAN Bus as relocatable `.m1app` files in Games, Media, GPIO, and Tools folders, with Meshtastic and CAN in GPIO. The Apps UI now browses categories, and the main Games and built-in CAN menus are removed. External apps compile without LTO, and asset packaging rejects empty or malformed app ELFs and deduplicates shared source notices.
- **Sub-GHz: GM PPM remote** — add rolling 112-bit reception with both
  additive integrity checks, field recovery, full-tail persistence, and exact
  raw replay with a closing pulse before the guard gap.
- **Sub-GHz: GM RFA and Subaru V1** — add skew-corrected GM Manchester
  reception with prefix persistence, plus Subaru V1 checksum-validated RX and
  three-copy TX with 20-bit counter advancement and button mapping.
- **Sub-GHz: Microchip HCS361/HCS362 receivers** — support all six HCS361
  PWM/PIWM variants and HCS362 PWM/Manchester frames with CRC, KeeLoq field,
  noise-gate, and status-bit persistence.
- **Sub-GHz: Honda KR5V2X/1X** — add CRC-validated FSK Manchester reception for
  313.55/314.15/433.66/434.18 MHz remotes, with event, ID, counter, rolling-code,
  and complete-frame persistence. Honda V5 retains decode priority.
- **Sub-GHz: Honda V10** — add sliding 96-bit AM/FM Manchester reception with
  structural gates, Continental checksum suppression, and Flags/Status/Tail/
  full-frame Data persistence.
- **Sub-GHz: HondaV2&V3** — add runtime-selected V2/V3 Manchester reception with
  V2 sync/button gates and fixed/hopping V3 folded-CRC validation.
- **Sub-GHz: Honda V4** — add 51-bit low-width PWM reception with preamble and
  inverse-button integrity gates, 48-bit early completion, and Serial/Btn/Cnt
  persistence.
- **Sub-GHz: Honda V5** — add 135/168-bit AM/FM Manchester reception with
  standard and reflected CRC gates, field/auxiliary persistence, and priority
  over the legacy Honda Static interpretation.
- **Sub-GHz: Honda V6** — add matched-copy Miller reception, same-block OEM-frame
  transmission, and FoxFW variant-2 Key/DataHi conversion with native/Flipper
  persistence and malformed-stream tests.
- **Sub-GHz: Honda V7** — add 88-bit LSB-first PWM reception with byte reversal,
  integrity gates, and Mode/CRC/Tail/full-frame Data persistence in native and
  Flipper formats.
- **Sub-GHz: Honda V9** — add 134–136-bit burst Manchester reception with
  polarity, CRC, serial, and fingerprint gates plus 17-byte Data and FoxFW
  metadata persistence.
- **Sub-GHz: Hyundai/Kia RIO** — add checksum-validated 64-bit reception and
  three-copy transmission with Serial/Btn field overrides, packed-key fallback,
  and native/Flipper persistence.
- **Sub-GHz: Isuzu Rolling** — add skew-corrected differential-Manchester
  reception with exact 105-cell framing, matching-copy timing, field recovery,
  and trailer persistence in Flipper/native captures.
- **Sub-GHz: Hitag2 RKE and additional keyed/fixed-code TX** — add adaptive Hitag2 RKE reception, complete keystream persistence, two-capture UI key recovery, and verified-key next-counter TX; identified-key HCS361/HCS362 fresh-frame TX in every decoded line variant; and exact two-packet Chrysler-CarRemote transmission.
- **Sub-GHz: Doorbell32, KeyFinder2, HT680, and Prastel** — add measured-TE doorbell RX/TX, mixed-width key-finder RX/TX, validated HT680 reception/TX, and Prastel rolling-code reception with next-counter/button-aware TX.
- **Sub-GHz: KAT-derived PPA, JLR V2, and Chamberlain codecs** — add PPA static/rolling reception and next-counter TX, JLR V2 open/encrypted reception with open-key next-press TX, and clock-tolerant Chamberlain 7/8/9-DIP plus tri-state reception and TX, with host waveform coverage.
- **Sub-GHz: Kia Mobis, Denso, and Forte** — add polarity-tolerant FSK
  Manchester reception with KAT's sync, repeated-frame, and timing gates;
  recover serial/button/counter fields and preserve auxiliary frame prefixes
  in Flipper/native captures.
- **Sub-GHz: LDV V0** — add wide-timing 128-bit AM Manchester reception with
  fixed-field/button validation and serial, counter, and hop recovery.
- **Sub-GHz: Lexus UX** — add 256-bit differential-Manchester FSK reception with
  skew/polarity recovery, CRC-16 validation, and code/ID/button extraction.
- **Sub-GHz: Lexus V0** — add 224-bit AM reception with serial recovery,
  structural gates, and complement verification preserved across decoder resets.
- **Sub-GHz: MARELLI saved-key replay** — load and transmit existing MARELLI
  captures as three Manchester copies with Extra/TE persistence, key-derived
  fields, reference long-frame rebuilding, and CRC regeneration.
- **Sub-GHz: Mazda Siemens** — add pair-based Manchester reception with
  Siemens XOR/deinterleave and additive-checksum recovery, plus four-copy
  next-counter/button TX and the `MazdaSiemens` key-file alias.
- **Sub-GHz: Mazda V1** — add polarity-tolerant 71-bit AM/FM reception, Mazda V2
  delegation, complete-frame persistence, and exact three-copy replay.
- **Sub-GHz: Mazda V2** — add strict normal/inverted reception, table-driven
  next-counter/button transmission, and Flipper/native `Hdr`/`Disp` persistence.
- **Sub-GHz: Mercedes V0 and Opel V1** — add Mercedes 112-bit FM Manchester
  command replay with Unlock follow-up and tail persistence, plus Opel's
  sliding 93-bit XTEA-validated receive decoder and frame persistence.
- **Sub-GHz: Mercedes V1** — add 122-bit FM Manchester reception with
  polarity, field, exact-length, and constant-run gates, plus four-copy TX
  that restamps only the button while preserving counter and hop state.
- **Sub-GHz: MIC 6SC2 car remotes** — add 315 MHz OOK Manchester reception with
  preamble/checksum validation, reflected button and sequence recovery, repeated
  frames, and complete 48–88-bit capture persistence.
- **Sub-GHz: Mitsubishi V0** — add 96-bit PWM reception with field recovery,
  complete raw-frame persistence and five-copy replay; delegate 61-bit files
  to the existing Kia V0 encoder with frame-type metadata intact.
- **Sub-GHz: Mitsubishi V1** — add generalized 96-bit AM/FM reception, four-copy
  same-frame replay, and complete 42-bit hop persistence in Flipper/native key files.
- **Sub-GHz: Nice One and O-Code** — add 72-bit CRC/tail reception and
  16-parcel transmission, installer-code masking, counter permutation, and
  Flipper/native persistence for `Data`, `IC`, and KAT's numeric
  `CounterMode` transitions, with exact-counter `Static` replay retained.
- **Sub-GHz: Nissan V0** — add 64-bit AM differential-Manchester reception with
  structural validation and same-frame suppression; BMW FZV retains decode priority.
- **Sub-GHz: Opel V0 and Chevrolet V0** — add Opel burst-width reception
  with 62–66-bit framing and Chevrolet skew-corrected Manchester reception
  with preamble/tail and anti-preamble gates plus seed persistence.
- **Sub-GHz: Opel Mokka** — add FSK Manchester reception with exact 268-bit
  framing, twin key-ID validation, event recovery, and complete first-packet
  persistence for encrypted HITAG-AES-style remotes.
- **Sub-GHz: Opel Rolling** — add press and held-frame reception, integrity
  checks, and three-copy next-counter/button transmission with key persistence.
- **Sub-GHz: Porsche Cayenne** — add 64-bit PWM reception, full 16-bit
  counter recovery, and four-frame VAG transmission with button mapping;
  accept `Porsche AG` and both `Counter`/`Cnt` key-file conventions.
- **Sub-GHz: PSA 2-Button** — add validated 76-bit AM reception, next-counter
  transmission with the built-in cipher table, and raw replay fallback.
- **Sub-GHz: Renault V1 (ARF)** — add typed and confirmed Dynamic 82-bit reception,
  exact ten-upload replay, and ARF key persistence while retaining HiTag2 Renault V1.
- **Sub-GHz: Renault V2** — add the sync-gated 82-bit Manchester-like receiver
  with full encrypted-frame persistence through KAT/FoxFW `Data2` and M1
  `Key_2` fields; key-file transmission remains disabled.
- **Sub-GHz: Renault/xHorse V4** — add validated 88-bit AM Manchester reception,
  duplicate suppression, and complete `Data2`/`Data` capture persistence.
- **Sub-GHz: Freezer, Faac TM, and Proteco** — add KAT/RogueMaster-derived fixed-code reception and transmission with repeat validation, measured Faac timing, Proteco guard validation and button mapping, and protocol-specific TX repeat defaults.
- **Sub-GHz: RojaFlex receiver** — decode CRC-checked remote/shutter frames and
  Token-II-checked bridge frames, including FSK carrier-off zero-tail recovery.
- **Sub-GHz: SantaFe 13-16** — add CRC-gated 80-bit AM/FM reception and
  three-copy transmission with Rolling/Serial/Cnt/Btn overrides and complete
  native/Flipper capture persistence.
- **Sub-GHz: Sheriff CFM** — add validated KeeLoq reception and rolling TX
  for ZX-750/ZX-930 models, using the existing manufacturer-key store and
  taking priority over generic KeeLoq when a model validates.
- **Sub-GHz: Siemens 5WY72XX** — add 315 MHz OOK Manchester reception for
  DaimlerChrysler remotes with sync-position, complete-payload, and checksum gates,
  plus ID, button flags, sequence, and encrypted-frame persistence.
- **Smart ID: expanded protocol fingerprints** — Added 13 signature rows for Honda V5/V9, JLR V2, Elero, Somfy-IOHC, RojaFlex, Opel V0/V1, Volvo S40, Lexus UX/V0, LDV V0, and BMW FZV. Guided handoff now selects MSK100K for Elero's high-rate FSK and HondaFM for Honda V5's capture-validated Honda1 FSK; other FSK signatures retain FM476.
- **Sub-GHz: Somfy-IOHC receiver** — decode FSK UART io-homecontrol messages
  with stop-bit and KERMIT CRC validation, source/command/counter recovery, and
  shared high-rate PCM capture infrastructure.
- **Sub-GHz: Subaru V2** — add bounded differential-Manchester reception
  with KAT's twin-sync framing gate, key-ID recovery, and complete 128-bit
  frame persistence across `Key` and `Key_2`.
- **Sub-GHz: 42 exact-replay paths** — Added decoder-derived/custom TX for X10/FireCracker, additional Opel, JLR, Honda, Lexus, Kia, BMW, Renault, Toyota, gate, home, and fixed-code formats, including RojaFlex, Elero, and Somfy-IOHC. Complete saved frames drive waveform regeneration with TX→decoder and file round-trip coverage; opaque rolling fields are replayed without inventing fresh codes. Honda V5 168-bit, Lexus V0, Honda V3, Elero, and Somfy-IOHC require complete Raw persistence, while older incomplete captures remain receive-only.
- **Sub-GHz: Suzuki TS002** — add 72-bit reception with counter/ID mask recovery,
  fixed-bit status, and four-copy next-press TX with Lock/Unlock and held-button handling.
- **Sub-GHz: Tesla Charge and Nidec RKE** — add Tesla's fixed-code five-copy
  TX/RX and Nidec's FSK mark-width reception with truncated-frame padding,
  sanity gates, and security-word persistence.
- **Sub-GHz: Toyota FoxFW** — add Tundra NRZ and Prius/Corolla PWM reception,
  variant-specific validation, frame restart handling, and `Toyota`/`Tail` key persistence.
- **Sub-GHz: Urmet codec** — receive wake/PPM frames with inverted-USART
  validation and transmit saved captures using their persisted Raw/Gaps timing.
- **Sub-GHz: VAG Polo and VW Atlas** — add 80-bit Manchester reception with
  Polo/Atlas sync and button gates plus Serial/Hdr/ButtonRaw/full-frame Data
  persistence in native and Flipper formats.
- **Sub-GHz: Volvo S40** — add strict 64-bit AM reception with down-counter,
  sum/parity recovery, and preamble/gap/ID validation; receive-only as upstream.
- **Sub-GHz: VW-1** — add strict 60-bit PWM reception, UID/LFSR recovery, and
  three-copy next-state/button transmission with ordinary key persistence.

### Changed

- **Documentation: KAT coverage** — record Cardin-S466's 27.195 MHz hardware
  exception against the SI4463's 300 MHz minimum supported frequency.
- **Firmware: codec flash headroom** — replace per-protocol Info renderer pointers
  with an indexed lookup. Exclude Snake, Tetris, T-Rex Runner, Pong, Dice, 2048,
  Flappy Bird, Coin Flip, and Rock Paper Scissors from the firmware target and Games
  menu while retaining their sources for future external-app conversion. Queens,
  Music Player, Hex Viewer, and Clock remain available.
- **Build: link-time optimization** — release firmware now uses GCC LTO,
  reducing flash usage from 99.78% to 93.42%. Heap wrappers are explicitly
  preserved so malloc/free/calloc/realloc redirection remains intact.

### Fixed

- **Apps: native file browsing** — Music Player and Hex Viewer now use an app-native FatFs picker instead of the firmware main-queue browser that could leave external apps unresponsive. Added a layout-safe directory-read API, bounded navigation, and launch/BACK regression coverage.
- **Apps: legacy installations and picker controls** — discover existing root-installed `.m1app` files in a conditional Legacy category while preserving the four standard categories, and label the shared file picker's LEFT navigation as Prev. HIL now checks legacy launch/cleanup and native RPC while Meshtastic remains open.
- **Meshtastic: reliable app launch and USB control** — keep native USB RPC responsive while the app owns USART1, bound the bridge handoff, and avoid redundant UART/DMA reinitialization when the active configuration already matches.
- **Sub-GHz: Security+ 1.0 and Chamberlain registry identities** — register the real ternary Security+ 1.0 decoder under its upstream name, remove the generic LiftMaster placeholder, and route `Cham_Code` files exclusively to the actual DIP codec.
- **Sub-GHz: live save and replay integration** — use validated key metadata in the actual Saved→Emulate converter, preserve complete Raw frames from live Elero/Somfy-IOHC/Lexus V0/HondaV2&V3 captures, and retain the mandatory LDV V0 and PSA 2-Button auxiliary words. Added production-path decoder→save→reload and TX→decoder integration coverage.
- **Sub-GHz: raw capture serialization** — Non-Urmet decoded frames now use their protocol-specific Raw serializer instead of the Urmet writer, and the Read/Save Name scenes share one capture mapper for consistent persistence. Also restored four embedded NUL bytes in `flipper_subghz.c` to explicit `'\0'` character literals, removing source-text corruption and compiler warnings.
- **Build: release flash headroom** — removed the double-precision power-library dependency from float formatting and compacted protocol descriptors so release firmware with embedded key data fits in flash.

### Removed

- **Games: Clock removed** — remove the Clock utility and its Games-menu delegate. Music Player, Hex Viewer, and Queens are external apps.
- **ESP32: legacy ESP-AT text firmware support** — removed from the STM32 build with `M1_ESP32_AT_ENABLE=0`, recovering flash and RAM for protocol work. Hapax, C3 brain, MtkCore, and SiN360 binary transports remain supported, and the firmware guide and agent instructions now document the policy.
- **Games: main Games menu removed** — all ten games now launch through Apps → Games; Music Player is in Apps → Media and Hex Viewer is in Apps → Tools.

## [0.9.9.2] - 2026-12-21

### Fixed

- **Firmware Update: C3 image compatibility** — recognize and verify C3's CRC2 header layout so C3 firmware can be flashed and selected for boot; add opt-in HIL coverage that boots C3 and restores Hapax.

## [0.9.9.1] - 2026-12-18

### Changed

- **Tests: Infrared protocol integrity** — Cover malformed NEC inverse-byte classification
  while preserving valid Apple and Onkyo frames and all enabled encoder/decoder round trips.

### Fixed

- **RFID: protocol emulation and decoding** — Publish EM4100 waveform lengths, use the
  correct Manchester polarity, preserve Indala224 leading-phase framing, and emit complete
  InstaFob frames. Add encoder/decoder round trips and malformed parity, checksum, preamble,
  and Manchester-symbol tests across the protocol registry.
- **NFC: NDEF parser bounds** — Reject oversized type and ID fields before advancing the
  input cursor, preventing malformed records from wrapping the cursor and reading unrelated
  message bytes.
- **WiFi: NTP calendar validation** — Reject impossible dates and out-of-range minute or
  second fields while accepting valid leap-year dates.

## [0.9.9.0] - 2026-12-18

### Fixed

- **Sub-GHz: protocol decoding and replay** — Repair reference framing, timing, polarity,
  integrity checks, field extraction, and auxiliary-payload handling across custom weather,
  alarm, gate, pager, and automotive decoders. Add full synthetic waveform regressions for
  previously uncovered decoders. Fix KeeLoq-family wire-key creation/editing, serial extraction,
  and counter increments; validate Oregon measurements and preserve multi-word captures from
  live and offline saves. Preserve weather/TPMS hopping, ignore filtering, and receiver state
  across retunes.

## [0.9.8.8] - 2026-12-16

### Fixed

- **Sub-GHz: Weather Station reception** — Restored reliable live decoding across automatic modulation and frequency scans, kept USB controls responsive during reception, and made TPMS honor the saved receiver configuration.

## [0.9.8.7] - 2026-12-15

### Changed

- **WiFi: Show boot connection status on the splash/home screen** — mirror the main-menu
  hourglass, connected WiFi, and cleared failure indicators in the splash/home status bar.

## [0.9.8.6] - 2026-12-15

### Changed

- **WiFi: Non-blocking boot auto-connect** — connect to the configured primary network in the
  background, show an hourglass in the main menu while connecting, and restore the WiFi icon
  only after a successful connection.

## [0.9.8.5] - 2026-12-15

### Fixed

- **Sub-GHz: Weather Station reception** — Keep frequency hopping optional and
  start at the selected frequency when enabled. Always scan both OOK and 2FSK,
  show modulation as automatic, and hold channel changes briefly after signal
  activity. Hide Smart Scan from filtered receiver configs where Smart ID-guided
  hopping does not apply; keep hopping and Smart Scan available in the Proto
  Pirate receiver.

## [0.9.8.4] - 2026-12-14

### Added

- **Web Updater: SD-card asset bundle** — Releases include the latest IR and
  Sub-GHz databases, playlists, external apps, and bundled upstream source and
  license notices. The updater copies installable assets in one action and asks
  once before replacing existing matching files; declining preserves existing
  files while still copying missing ones.

### Fixed

- **Web Updater: Preserve hidden and system files** — Require firmware support for
  complete directory listings before installing assets, preventing silent
  replacement of existing hidden or system files.

## [0.9.8.3] - 2026-12-14

### Fixed

- **Sub-GHz: Context-aware modulation choices** — Weather Station, TPMS, and pager configuration now show modulation profiles relevant to their protocol scope, while Read and Read Raw retain their broader choices.

## [0.9.8.2] - 2026-12-14

### Added

- **Web Updater: optional SD-card content installs** — copy the IR database,
  Sub-GHz signals, playlists and Proto Pirate Models DB, or the release-matched
  Meshtastic app. Data-only installs are supported; selected same-path files
  are replaced without disturbing unrelated SD-card files.

### Changed

- Documentation: Clarify how to select a saved WiFi network for boot-time auto-connect, describe the Web Updater as working, and correct the documented SD card settings and credential paths.
- **WiFi: Boot auto-connect control** — Add a visible General-menu toggle for enabling or disabling boot-time WiFi connection, and show the RIGHT-button shortcut in Saved Networks.

## [0.9.8.1] - 2026-12-14

### Fixed

- **WiFi: Primary network startup reconnect and clock sync** — Successful native
  ESP32 RPC joins now update station state before NTP synchronization, and the
  selected saved network reconnects at startup under the ESP32 foreground lease.

## [0.9.8.0] - 2026-12-11

### Added

- **Sub-GHz: Fiat V2 capture and transmission** — Preserve complete 14-byte FCA and Maserati frames, decode real button flags and checked layouts, and transmit the documented wake/frame waveform. Saved captures replay exactly, while verified known-key captures support counter advancement and fresh hop generation.
- **Sub-GHz: Ford FM24K modem profile** — Add a WDS-generated 2FSK profile for Ford V3's 240 µs half-bit timing (24 kHz deviation, 4.167 ksps, 219.87 kHz WDS filter), integrated with Config, settings, Models DB, guided hopping, saved captures, and raw replay; covered by host tests and the focused subghz-fm24k-rx HIL case.
- **Sub-GHz: HiTag2 key import and recovery** — Verify Flipper/doctor-firmware `hitag2_keys.txt` records against captures and use them for fresh Fiat V1, Fiat V2, and Renault V1 transmissions. Add cancellable two-capture Fiat V1/V2 key recovery in Proto Pirate, with all Fiat V2 IV variants and no large search buffers. Unverified captures retain exact replay behavior.
- **Sub-GHz: exact Honda modem profile** — Added a WDS-generated HondaFM SI4463 profile matching the Proto Pirate Models DB custom CC1101 parameters (15.362 ksps, 15.874 kHz deviation, 67.708 kHz nominal RX bandwidth), replacing the FM476 approximation throughout Models DB, Config, guided Read/hopping, settings, raw recording/replay, and registry modulation masks.
- **Sub-GHz: Pager filtering, persistent history, and clock sync** — Added exact RIC/capcode and message-kind display filters, atomic SD persistence for the latest ten unique pages, and optional MM:SS or full FLEX clock synchronization from validated FIW/BIW timing. Added an opt-in FLEX4 HIL case covering authorized RF transmission at both rates and on-target digital decode, without claiming self-RF reception or independent off-air validation.
- **Sub-GHz: POCSAG and FLEX message transmission** — Added pager action-menu composition with destination, function, baud, polarity, full-message review, and explicit Send confirmation. Host-tested POCSAG 512/1200/2400 and FLEX 1600/2, 3200/4, or 6400/4 short-capcode encoders round-trip through the existing receivers. POCSAG/FLEX2 uses the WDS pager-TX profile and async binary DMA path; FLEX4 uses WDS-generated 1600/3200/6400 profiles with a two-phase, radio-clock-driven synchronous engine, regional checks, cancellation, and receiver-profile restoration.
- **Sub-GHz: pager TX defaults from received pages** — Send Message now defaults to the latest received page's protocol, RIC/capcode, matching frequency preset, and supported baud/function settings when no manual override is active. Received message text is never copied, unsupported FLEX rates leave settings unchanged, and manual edits remain preserved.
- **Sub-GHz: WDS pager profiles and FLEX4 reception** — Added exact WDS-generated profiles for FM95, narrow/wide POCSAG, FLEX2, FLEX4-3200/6400, and direct pager TX sampling. Pager Config now selects all six receive profiles; FLEX4 pairs synchronous `RX_DATA` bits into dibits with bounded ISR-to-scene buffering, overrun recovery, Pagers-group exclusion, and safe mode transitions.
- **Sub-GHz: Scher-Khan Magic Code and Magicar PRO** — Add 35/51/57/63/64-bit AM/FM decoding with PRO1/PRO2 field recovery, complete capture metadata and filtering, and 51/57-bit forward transmission with counter advancement; typed 81/82-bit responses are decoded but not transmitted.

### Changed

- **Sub-GHz: automotive channel coverage** — Add the 434.25 MHz Ford preset, 315 MHz PSA/Ford V3 coverage, and FM reception metadata for Mazda V0 and Kia V2; widen frequency masks to support the added preset without dropping existing channels.
- **Documentation: Sub-GHz HIL protocol coverage** — The recursive Sub-GHz audit now defaults to CAME Atomo and KeeLoq Add Manually representatives instead of all 20 protocol editors. Full-matrix validation requires an explicit `M1_SUBGHZ_FULL_ADD_MANUALLY=1` opt-in, keeping routine modem and pager HIL focused on affected destinations and lifecycle behavior.

### Fixed

- **Sub-GHz: Ford V3 reception** — Accept real US Escape and EU/LDV variants, reject trailing-frame and Revers RB2 false positives, and preserve complete 13-byte Raw captures with Variant metadata in both .sub and .sgh formats.
- **Sub-GHz: Pager TX and FLEX4 lifecycle fixes** — Preserve every serialized duration across line wraps, implement numeric and tone-only POCSAG functions, enable FLEX4 data input and restore charger interrupts, honor Pager Config frequency, and restore general settings after send-first sessions. HIL helpers now enter each receiver profile and retain reconnected clients.
- **Sub-GHz: Review follow-up fixes** — Migrate legacy frequency preset indices without remapping current files, accept HondaFM on reload, preserve UID keys after SD read errors, account for Scher-Khan’s implicit start bit, retain manual pager channel selection, return reconnected TX clients, and verify every pager profile in the receiver.
- **Web Updater: reliable startup and direct firmware downloads** — fixed a JavaScript
  syntax error that prevented initialization, and replaced third-party CORS proxies
  with CRC-enabled firmware images and a SHA-256 manifest hosted alongside the updater
  on GitHub Pages. Release downloads are now same-origin and integrity-checked before
  direct USB flashing on desktop or Android.

## [0.9.7.3] - 2026-12-10

### Changed

- **OTA download workflow** — Downloaded STM32 and ESP32 images can be validated and updated directly from the completion screen without browsing the SD card. GitHub release browsing uses offset-based pagination with a ten-release ceiling and twelve-request maximum instead of silently truncating or repeatedly fetching responses. ESP32 app-only OTA routing remains valid after file-selection scenes release their scratch buffers.

### Fixed

- **Infrared and update UI consistency** — Universal Remote lists now use the standard font-aware submenu controls, portrait quick-remotes have readable rounded action hints, and firmware download/update progress bars use rounded corners with narrow-fill guards. Shared action bars fit the bottom of portrait displays without clipping command rows.

## [0.9.7.2] - 2026-12-10

### Added

- **File Browser: animated long filenames** — Selected names now scroll far enough to reveal their rightmost characters, with Momentum-style `Marquee` (default) and `Standard` modes under Settings → LCD & Notifications → Text Scroll. The preference persists across reboots.

### Changed

- **HIL: targeted cases and readiness barriers** — All current and future HIL selections now default to focused behavior cases. Recursive audits are coverage libraries rather than default suites, and unfiltered/full regression runs require a specific request or recommendation. PR tooling uses explicit case IDs instead of unrelated default tests, and shared reboot/connection helpers wait for RPC readiness instead of fixed startup sleeps.

### Fixed

- **Text Scroll: review hardening** — Fit full mode names and arrows at every text size, keep Show Keys on the correct setting, wait for Main Menu readiness before HIL navigation, and cover animation, suffix visibility, reboot persistence, and cleanup in `settings-text-scroll`.
- **Sub-GHz: bounded CTS wait** — A stuck or faulty SI4463 CTS line no longer causes an unbounded wait that can hang firmware radio paths.

## [0.9.7.1] - 2026-12-09

### Added

- **NFC: Optional key-block visibility** — Added a persisted **Settings → LCD & Notifications → Show Keys** option, off by default. When enabled, PicoPass KD/KC, MIFARE Classic trailer keys, and NTAG PWD/PACK data are visible in reads and emulation; Classic access bits and all authentication/write behavior remain unchanged.

### Changed

- **Documentation: Settings HIL color editors** — LED Color and Low Battery Color audits now open and cancel the hex editor without changing values, allowing the recursive settings audit to reach all destinations.

### Fixed

- **NFC: Show Keys review fixes** — Mask NTAG PWD/PACK in loaded-card info views without modifying stored dumps, support settings on hardware without RGB backlight, reject missed HIL navigation, and behaviorally test visibility-setting persistence.

## [0.9.7.0] - 2026-12-04

### Changed

- **Sub-GHz: Multi-frequency receiver defaults** — Weather Station and TPMS now enable regional frequency hopping by default, while retaining fixed-frequency reception when hopping is disabled. Pager receivers keep their channel-specific timing and manual tuning behavior.

### Fixed

- **Infrared: Protocol reliability and Flipper compatibility** — Added host-tested RCA and Pioneer codecs, enabled Matsushita and Samsung48, fixed Sony 12/15/20-bit transmission and variant persistence, and corrected JVC decoder state handling. Added encode/decode round-trip coverage for all enabled IR codecs and their NEC, Samsung, Sony, RC5/RC6, Denon, JVC, Kaseikyo, Bose, and LG Air variants. Physical-remote compatibility still requires per-remote validation.
- **NFC/RFID: Protocol reliability** — Audited all registered LF-RFID decoders and corrected framing, parity, credential extraction, long-buffer handling, and EM4100 batch safety. Improved PicoPass cryptography and authenticated emulation, fixed NTAG/MIFARE Classic/NFC-V/ST25TB dump validity and persistence, added FeliCa block reads and Type 4 NDEF reads, and corrected NFC listener routing and identity handling. Physical-card compatibility still requires per-card validation.
- **NFC/RFID/Infrared: Frame and credential safety** — Rejected unknown MIFARE Classic key bytes during authentication, protected NTAG213 credential pages, removed decoder look-ahead from seven RFID emulation and T5577 write paths, bounded Manchester decoding at frame boundaries, and corrected Denon repeat buffer lengths while sharing production IR mark/space masks in host tests.
- **NFC/RFID/Sub-GHz: Review hardening** — Preserved NFC-V block geometry and partially known Classic bytes, masked PicoPass key blocks during emulation, retained legacy RFID filenames, and corrected Gallagher, Jablotron, and InstaFob credential programming. Kept Weather and TPMS hopper retunes from overriding settings or discarding input events, preserved POCSAG partial-message status, and strengthened four-phase FLEX regression coverage.
- **Sub-GHz: Pager decoder reliability** — POCSAG now tolerates up to two sync-word errors and preserves unrecoverable message words as explicit `?` erasures without losing later character alignment. Added host wire-format coverage for FLEX 3200/4 and 6400/4; hardware FLEX 4-FSK reception remains dependent on a validated Si4463 sampler and modem profile.
- **Sub-GHz: Protocol coverage and saved-signal editing** — Added the Allstar Firefly decoder and Flipper-compatible protocol-name aliases, implemented Phoenix V2 button/counter editing, and added Nice FloR-S, CAME Atomo, Alutech AT-4N, and Phoenix V2 info renderers. Added waveform, upstream-vector, and registry regression coverage; physical-radio validation still requires the corresponding devices.
- **NFC/RFID: Validity and write bounds** — Bounds-checked NFC-V unit-validity lookups for block sizes below four bytes and limited PAC/Stanley T5577 writes to the 16-byte wire frame instead of including decoder look-ahead.

## [0.9.6.4] - 2026-11-22

### Added

- **Sub-GHz: Flipper modulation profiles** — Added FM12K, MSK100K, and GFSK10K presets and implemented complete WDS-generated SI4463 profiles for all seven Momentum modulations, including exact data-rate/deviation settings, BCR/decimation, raw-data path, AGC, channel filters, and synthesizer configuration, plus Models DB and persistent Config support.
- **Sub-GHz: Smart ID-guided capture** — Select an identified signal to open Read at its exact frequency and modulation, or enable Smart Scan to guide Read and Proto Pirate hopping with the identified channels.

### Changed

- **Sub-GHz: hardware-in-the-loop coverage** — Added single-device Read Raw startup, FM238 tuner stability, independent clean-boot checks for the other six modem profiles, Smart Scan configuration, and empty-cache hopper lifecycle tests, with guided live-transmitter plans for Smart ID handoff and Honda V1/Kia capture.

### Fixed

- **Sub-GHz: final capture stability fixes** — preserve raw chunks through bounded SD queue retries, correct the MSK100K 325 kHz WDS profile, prevent long-press Smart ID Clear from opening Read, discard stale guided-hop RX events, and harden HIL restoration and hop assertions.
- **Sub-GHz: follow-up review fixes** — Guard named-band retuning against the end-of-list sentinel, preserve selected band frequency during CUSTOM conversion, select the FSK base for all FSK-family modulations, correct the Protocol Filter HIL destination check, and validate AM650 selection against the AM270 baseline.
- **Sub-GHz: FSK capture stability** — Route demodulated FSK data to TIM1 and filter only very short noise edges in decode mode, preventing queue-flood watchdog resets without discarding valid 50–71 µs protocol symbols.
- **Sub-GHz: receiver hopping and modulation** — Apply the first hopper frequency before RX, use a long-frame-safe dwell, reset partial decodes between channels, and honor FSK/OOK selection on every preset so slow automotive and weather signals are not missed.
- **Sub-GHz: modulation filtering** — Read and Proto Pirate configuration now allow FM12K, MSK100K, and GFSK10K whenever a protocol supports the FM family, instead of restricting selection to FM238 and FM476.
- **Sub-GHz: direct-RX configuration** — Enabled WDS raw/nonstandard mode and direct asynchronous data sourcing for FM238, and switched FSK-family GPIO0 to `RX_DATA` (`0x14`) to match Silicon Labs' Direct RX demodulated-output example.
- **Sub-GHz: Read Raw startup** — Zero-initialize heap path storage so fresh Read Raw sessions reliably start in REC mode instead of opening garbage filenames in Loaded/Send mode.
- **Sub-GHz: Read Raw sample display** — Show the actual captured duration count and advance the waveform whenever edges are captured, even below the RSSI threshold; include the final partial flush so recordings no longer display zero samples while their files contain data.
- **Sub-GHz: review stability fixes** — Resolve operation-specific modem profiles and named-band retuning, drain the complete Read Raw backlog on Stop, preserve GFSK/MSK presets through recording and replay, and scale edge filters for high-rate GFSK/MSK signals.
- **Sub-GHz: WDS radio-configuration audit** — Validated the band-specific OOK and FSK/TX headers against fresh Silicon Labs WDS calculations; preserved M1-specific RSSI behavior and corrected the 345 MHz header metadata to match its actual 200 kHz receive bandwidth.

## [0.9.6.3] - 2026-11-11

### Changed

- Documentation: CI uses preinstalled host tools and a direct ARM GNU toolchain archive to avoid package-mirror failures during setup.

### Fixed

- **Sub-GHz: harden replay and parsing** — finish Endless transmission when OK is released, repair hex-to-binary conversion and input guards, and handle extreme RAW timing values without signed overflow.

## [0.9.6.2] - 2026-11-11

### Changed

- **HIL test selection** — use focused cases for isolated fixes, recursive module audits for structural or shared-lifecycle changes, and broad suites only for cross-cutting regression risk. Add `rfid-read-stability` for targeted RFID Read and Pet Scanner lifecycle validation.

### Fixed

- **125 kHz RFID: restore reliable tag reading** — fix the TIM5 interrupt priority that caused an IWDG reset, restore the stock FDX-B frame decoder for pet chips, and prevent EM4100 normalization from overflowing its temporary event buffer. Preserve complete protocol payloads through save/load, emulation, and T5577 writing, and keep FDX-B waveform edges intact across repeated emulation.
- **USB CLI: use ISR-safe task notifications** — prevent invalid RTOS calls when USB CDC data arrives in CLI mode.

## [0.9.6.1] - 2026-11-11

### Added

- Documentation: Add opt-in recursive HIL visual-geometry auditing with privacy-preserving inverted-header, separator, and bottom-bar findings for every navigated destination.
- Documentation: Add an explicitly opt-in transmit-scene HIL audit for authorized WiFi, Bluetooth, NFC, Infrared, and Sub-GHz transmit flows with bounded cleanup and destructive-action exclusions.

### Fixed

- **UI: Excluded-scene source audit** — Correct Back labels and action presentation in Bind, Remote, bank-swap, Pong, and 2048, with source-only regressions for transmitter, receiver, signal settings, and other HIL-excluded scenes.
- **UI: Scene visual standards** — Correct inverted headers, redundant Back/OK hints, physical-button mapping, and custom selector layouts across games, Infrared, RFID, NFC, Sub-GHz, and firmware download screens. Use shared font-aware submenu navigation and rounded action bars with regression coverage.
- **UI: Review follow-up** — Reflow analyzer labels and graphs without overlap, preserve Restaurant Pager status feedback, verify playlist start/stop and latest-client cleanup, observe manual HIL destinations, and retain visual findings across checkpoint resumes.
- **UI: Review caption and countdown fixes** — Shorten action-button captions and separate Bind instruction, timer, countdown bar, and action-button pixel regions.
- **UI: Dialog and Sub-GHz status readability** — use rounded message-box buttons and move RSSI text below the status-bar separator.

## [0.9.6.0] - 2026-11-10

### Changed

- Documentation: Keep the active BLE spam lifecycle test discoverable but opt-in only, so default HIL runs and unfiltered PR updates never start proximity-pairing advertising without explicit test selection.
- Documentation: Add a recursive single-device HIL audit for 22 safe Bluetooth menu destinations, including Config/Edit, the unified BLE spam picker, sniffers, detectors, GATT, and Bad-BT cancellation. Active advertising/spam is confined to the explicitly authorized `ble-spam` lifecycle test with a measured active dwell and stop/re-entry checks.
- Documentation: Use identical full destination IDs for miscellaneous and manual-editor HIL checkpoint filtering and logging, and invalidate checkpoints when shared HIL driver or execution files change.
- Documentation: Require registered HIL coverage for every menu feature and audit updates whenever menu coverage or behavior could have changed, add an authoritative menu-to-test mapping for PR authors and reviewers, and require exact unchecked HIL case IDs in PR descriptions and review suggestions.
- Documentation: Recursive HIL menu audits now save per-destination checkpoints, resume after failures without repeating passed destinations, and support `--fresh` for intentional full reruns.
- Documentation: Add a recursive non-Sub-GHz HIL audit for 40 static destinations plus conditional safe Infrared saved-file and custom-remote actions across Infrared, GPIO/CAN, games, BadUSB, and Apps, with external app/script execution and RF transmissions excluded.
- Documentation: Correct Sub-GHz HIL reporting so MoreRAW actions are skipped only for parsed saved files, with raw/parsed regression coverage.
- Documentation: NFC recursive HIL now skips unsupported saved files and verifies a responsive action menu before auditing saved-item actions, preventing false-positive results.
- Documentation: Add recursive single-device HIL audits for 37 RFID and 26 NFC menu destinations, covering all manual protocol/card-type editors, utilities, extra actions, and NDEF record types without tag or file modifications.
- Documentation: Add a recursive single-device HIL audit for 26 safe Settings destinations, including all LCD options, storage, power, firmware/ESP32 download pickers, and Bluetooth Direct, with format, update, backup, swap, and power-off actions excluded.
- Documentation: Add a recursive Sub-GHz HIL audit for 29 static scenes, protocol filtering, all 20 Add Manually editor entries, the KeeLoq editor chain, and conditional saved/MoreRAW actions, with RF transmissions, emulation, brute-force execution, and destructive edits excluded.
- Documentation: Add a recursive single-device HIL audit covering safe static WiFi menu destinations, passive selected-AP Target actions, Peer Link submenus, and connected-only Net Scan actions, with destination assertions, bounded cleanup, and active RF operations explicitly excluded.

### Fixed

- **Bluetooth: Bad-BT native lifecycle** — Start and require the legacy AT task only for negotiated AT firmware, preventing native-brain BLE HID startup from resetting the coprocessor and improving connection cancellation responsiveness.
- **Bluetooth: BLE spam watchdog reset** — Route native brain firmware through RPC instead of misclassifying it as AT, restore the legacy AT task before spam commands, and cover the unified picker with the correct native mode mapping. Prevents a NULL request semaphore from triggering assertion 1673 and an IWDG reset.
- **UI: Delete confirmation cancellation** — Split slash-formatted OK/Cancel labels into distinct choices for Infrared saved files, custom remotes/buttons, and Sub-GHz MoreRAW. HIL delete audits now dismiss with BACK only, preventing accidental confirmation.
- **Sub-GHz: POCSAG/FLEX entry hard fault** — Bound pulse batches and sleep for one RTOS tick after each batch so BCH error correction cannot monopolize the scene task under RF noise, and avoid pre-dequeuing the next event at the batch boundary. Restores USB RPC, keypad handling, periodic ticks, and clean exit/re-entry.
- **Sub-GHz: Recording allocation failure cleanup** — Stop reporting a batch as flushed when its save allocation fails, allowing recording stop to reach SD task cleanup instead of looping without progress.
- **Sub-GHz: Raw recording stop under queue pressure** — Drain all pending samples on stop even when control-slot backpressure suppresses earlier flush notifications, preventing captured data loss while preserving keypad responsiveness.
- **RFID: Add Manually editor crash** — Size and bound the hex-input buffer for every supported UID length, including 12-byte HID Ex Generic and 28-byte Indala224 entries, preventing stack corruption and RPC/reset failures when entering or leaving the editor.
- **Sub-GHz: Control events during RF noise** — Reserve 32 main-queue slots for keypad and control traffic so POCSAG and other active receivers cannot bury BACK and RPC behind continuous pulse events.
- **WiFi: native attack transport routing** — Use the negotiated transport for scans, connections, and attacks instead of treating WiFi-join capability as AT detection, and restore the legacy AT task only for AT firmware. Prevents native-brain operations such as Rickroll from entering an invalid AT path and becoming unresponsive.

## [0.9.5.5] - 2026-11-07

### Added

- **ESP32 OTA: Hapax preferred source** — Added Hapax SPI Brain to the firmware source catalog and made the loader move it to the top of the source-selection list for both new and existing `fw_sources.txt` configurations. The source uses the merged Hapax ESP32 release factory image.
- **Hardware-in-the-loop: Native USB tooling** — Add a reusable Python RPC tool and agent skill for screen/button automation, ESP32 initialization, STM32 dual-bank flashing, and verified ESP32 OTA image staging without qMonstatek.
- **ESP32: Native radio tool suite** — Added raw BLE scan/advertising and lab
  Find My spoofing, active PMKID capture with PCAP export, native network
  scanners, GATT discovery/read/write/notifications, passive WPS auditing,
  channel airtime/deauth monitors, and experimental CSI motion/presence radar.
- **ESP32: Dual-slot native OTA** — Added app-only self-update over M1_RPC with
  rollback validation, while preserving HTTP release downloads and full-factory
  ROM updates. The first v1.6.0 install requires a one-time factory migration.
- **Testing: Single-device HIL workflow** — Added a native-USB HIL runner with repeatable WiFi/BLE lifecycle smoke tests, local artifacts, and PR checklist reporting. Suitable single-device HIL cases are now required for future hardware changes, while unavailable hardware reports an unchecked skip and never blocks CI or merge. Non-draft PRs strongly recommend local HIL execution and result updates.

### Fixed

- **WiFi: brain ESP32 clock synchronization** — allow the native SNTP request to finish before the RPC timeout and permit a complete retry, so connecting to WiFi sets the clock reliably.
- **ESP32: Bluetooth Direct** — prevent a coprocessor panic when Direct is disabled before NimBLE starts, preserving WiFi connectivity and firmware downloads.
- **ESP32: Native OTA reboot and cleanup sequencing** — Finish the OTA RPC before the host performs the single controlled ESP32 reset, pause the desktop/brain relay during updates, skip the legacy AT task and ROM-only UART reinitialization on native RPC updates, and bracket 15-second ESP32 init/deinit lock waits with watchdog kicks.
- **ESP32: WiFi and Bluetooth lifecycle responsiveness** — Avoid unnecessary legacy AT task resets for native RPC scenes, pause background relay polling during every foreground WiFi/Bluetooth operation, enforce acquire → deinit → release ordering for all delegate macros and custom scenes, clean up Target and ESP-NOW transitions, and clear custom Recon framebuffers to prevent stale pixels and long entry stalls.
- **ESP32: USB RPC initialization** — Support the `ESP_INFO` initialize action so qMonstatek and native USB clients can bring up the radio and refresh capabilities without on-device CLI commands; empty status requests remain unchanged.
- **ESP32: Hapax firmware downloads** — match the released factory image name and retain compatibility with earlier Hapax source configurations.
- Documentation: **HIL tooling** — flush and eject staged media before remounting, redact captures and public errors, enforce transition budgets, preserve unexecuted checklist entries, and keep recovery failures in test results.
- **WiFi: Handshake capture validation** — WPA captures now complete only when
  EAPOL M1 and M2 belong to the same station and replay-counter exchange,
  preventing unrelated or retransmitted frames from producing false positives.
- **WiFi: PMKID export** — validate the declared EAPOL body length before accepting a PMKID KDE, rejecting malformed or truncated captures.
- **ESP32: Additional review hardening** — Reject app-only updates when native OTA is unavailable, preserve PMKID station addresses and provide standalone scan/selection, keep CSI station links available, correct Find My address order and feature-disabled WiFi builds, handle GATT permission/cancellation safely, replace raw association injection with a supported association attempt, and require identity-checked HIL screens with bounded failure recovery.
- **ESP32: Review follow-up fixes** — Prime capabilities and release transport resources on every native OTA path, keep ROM loader cleanup out of native updates, make GATT discovery cancellable, distinguish pending raw BLE scans from completion, and align GATT address/subscription payloads. Companion firmware hardens boot validation, GATT procedure/notification synchronization, CSI snapshots, and WiFi monitor lifecycle behavior.
- **ESP32: firmware source catalogs** — prevent duplicate Hapax migration at capacity, preserve custom sources, accept both factory image names in either configuration, and recommend Hapax brain v1.6.0.

## [0.9.5.4] - 2026-11-05

### Fixed

- **OTA downloads: support native CD3 brain firmware** — Release listings and
  firmware downloads now use streaming M1_RPC HTTP requests on CD3 instead of
  sending unsupported ESP-AT commands that timed out and were misreported as
  DNS failures. HTTPS redirects and chunked responses are handled by the
  ESP32, downloads stream directly to SD in bounded chunks, and older brain
  firmware reports that an update is needed rather than failing as DNS. The
  CD3 source also accepts both factory-image names used by GitHub releases,
  including on devices with an existing `fw_sources.txt`.
- **OTA: Native CD3 HTTP reliability** — Preserve existing Wi-Fi connections, enforce response-wide deadlines, clean up ambiguous HTTP streams, accept exact-fit chunked responses, and report SD-card close failures.

## [0.9.5.3] - 2026-10-31

### Added

- **Sub-GHz: FLEX pager reception** — Added FLEX 1600/2 and 3200/2 decoding to the POCSAG pager scene, including BCH correction, short/long capcodes, alphanumeric, numeric, tone and binary pages, fragmented-message joining, duplicate suppression, scrollable long-text details, and POCSAG/FLEX channel presets through 931.9375 MHz. FLEX 4-FSK modes are not included.

### Fixed

- **Sub-GHz: FLEX fragment and payload integrity** — Preserve bracketed payload suffixes, mark truncated or out-of-sequence joins partial, retain incoming fragments during expiration, and strengthen BCH correction coverage.
- **Sub-GHz: pager decoder hardening** — Fixed oversized-vector and long numeric bounds, long POCSAG text counters, clean-copy recovery of partial pages, truncated binary identity, fragment expiration without new frames, and detail-scroll reset when new pages arrive.

## [0.9.5.2] - 2026-10-31

### Fixed

- **Sub-GHz: Weather Station button labels** — Removed an overlapping BACK hint so the bottom action buttons remain readable.

## [0.9.5.1] - 2026-10-31

### Added

- **Meshtastic external app** — Added a bundled UART Meshtastic client with messaging, node roster, signal and telemetry views, notifications, and node configuration; firmware builds now produce `m1-meshtastic.m1app` and expose the required header-UART app API.

### Fixed

- **Meshtastic: preserve fractional roster SNR** — Keep node signal-to-noise values as floating-point dB through roster storage and display.
- **Meshtastic: serialize UART bridge DMA handoff** — Prevent USB-to-UART DMA startup from racing app ownership changes.

## [0.9.5.0] - 2026-10-29

### Changed

- **Games: Queens visibility and difficulty** — Added solid-filled queen regions with dashed adjacent boundaries, density-ranked reshading, and a current-cell icon; fixed title clipping, limited small regions on Hard/Expert, and defaulted new high-score initials to the last used or HPX.

## [0.9.4.22] - 2026-10-29

### Added

- **Diagnostics: preserve reset, boot-stage, fault, and fault-PC details across resets** — show an on-screen report only after abnormal startup, watchdog reset, or captured fault while keeping normal successful boots free of diagnostic banners.

### Changed

- **Documentation:** update local Windows build-tool references for STM32CubeCLT 1.22.0.
- **Home screen: move bottom status text down 2 pixels** — prevent diagnostic and watchdog messages from overlapping the status icon.

### Fixed

- **ESP32 RPC: bound the complete transaction lock chain to the caller’s response-timeout budget** — return busy instead of blocking the RPC watchdog on the RPC transaction, M1 Link lifecycle, or legacy AT mutex.
- **Logging: harden startup resource and interrupt lifecycle** — enable GPDMA1 first, use a statically allocated log queue, initialize resources before IRQs, and defer DMA/UART interrupts and formatted log output until the logger task exists.
- **RPC: prevent a startup freeze during home-screen rendering** — treat screen streaming as inactive until the routing mutex exists instead of waiting forever on an uninitialized mutex.
- **RPC: stop healthy polling from triggering the task watchdog** — preserve heartbeat runtime across short ESP32 probe transitions, charge early notification wakeups against the configured wait budget, and allow one full reporting window after a long suspended probe before enforcing the minimum runtime.
- **SD card: prevent startup crashes from early card-detect interrupts** — enable the interrupt only after its queue exists and ignore unexpected early events instead of calling FreeRTOS with a NULL queue.
- **Startup: increase the system-init task stack to 4 KB** — prevent stack corruption in the deep diagnostics, display, and peripheral-initialization call chain while leaving other task stacks unchanged.
- **Watchdog: make boot-loop recovery visible** — shorten the recovery banner and prevent oversized home-screen status text from underflowing its X coordinate and rendering off-screen.
- **Startup and RPC review hardening** — use supervised wall time for RPC watchdog reports, share one deadline across each RPC lock and response path, keep successful-boot completion sticky, preserve fault details, guard RPC-disabled diagnostics, and capture hard faults from the original exception stack.
- **RPC and diagnostics: complete review fixes** — avoid reducing the M1 Link response budget before lock and abort processing, and correct the extended exception-frame test fixture to read the fault PC from index 6.

## [0.9.4.21] - 2026-10-24

### Added

- **Games: Queens puzzle** — LinkedIn-Queens-style logic game with unlimited
  procedurally generated puzzles (unique-solution verified) in 4 difficulties
  (Easy 6x6 to Expert 9x9), pattern-shaded regions for the monochrome screen,
  per-game timer, per-difficulty top-3 high scores with 3 initials, date and a
  no-mistakes checkmark persisted to SD, auto-exclude assist option, and
  pause/resume/give-up flow with solution reveal.

## [0.9.4.20] - 2026-10-24

### Fixed

- **Sub-GHz: ProtoPirate Kia V6 and VAG decoders tolerate the trailing
  inter-packet gap** — the live packetizer appends the closing gap to the
  pulse buffer before decode, which previously invalidated the whole Kia V6
  stream (any unclassifiable post-sync pulse) and clipped VAG's final
  Manchester cell when the frame's last low pulse merged into the gap.
  Both decoders now treat a full window followed by an unclassifiable
  trailing duration as end-of-frame and pad the merged-away trailing
  cell(s), restoring decode of live captures.

## [0.9.4.19] - 2026-10-23

### Fixed

- **ESP32: brain CD3 (m1-native) WiFi scan and all M1_RPC features broken** — the
  M1 Link SPI mutex was never initialised (its init function had no call site), so
  every M1 Link transfer failed before clocking a byte and AP scans always ended
  with "AP scan failed". The lock now creates the mutex lazily on first use.
- **ESP32: multi-second freeze and watchdog boot loops with Bluetooth Direct
  enabled** — the ESP32 probe chain (reachable from the high-priority RPC task
  during Bluetooth Direct bring-up) busy-spun in HAL_Delay, up to ~10 s at a
  stretch in the AT-fallback retry loop, starving the UI and the watchdog feeder.
  Those waits now yield to the scheduler once it is running.
- **ESP32: RPC status poll now honours its timeout argument** —
  m1_esp32_rpc_rpc_status_timeout() ignored its timeout_sec parameter and always
  used a hardcoded 1 s budget.
- **ESP32: RPC transport hardening** — m1_esp32_init()/m1_esp32_deinit() now take
  the RPC transaction mutex with a bounded wait instead of portMAX_DELAY, so a
  stuck transaction can no longer wedge (de)init forever; the brain-CD3 WiFi scan
  worker stack grew from 512 to 768 words (the old margin sat ~200 B above the
  worst-case call chain), and the AP-scan UI wait is now bounded with a cancel +
  drain path instead of polling the worker forever.
- **Testing: source-invariant ESP32 test suites tolerate CRLF checkouts** — the
  source-grep read_file() helpers normalise CRLF to LF, so the suites pass on
  Windows working trees with core.autocrlf=true, matching CI behaviour.
- **ESP32: RPC-task watchdog supervision suspended around the Bluetooth Direct
  boot probe** — the multi-second ESP32 bring-up / capability probe runs on the
  watchdog-supervised RPC task and could starve its heartbeat even with yielding
  waits; supervision is now suspended around the probe and the heartbeat
  baseline reset afterward, mirroring the ESP32 flash-op pattern.
- **WiFi: bounded AP-scan wait can no longer free resources under a live
  worker** — the brain-CD3 scan job (async context, results buffer, semaphore)
  moved to the heap; a worker that outlives the cancel+drain window has its job
  orphaned and reaped on the next scan only after it signals completion,
  eliminating the use-after-free in the drain-timeout path.

## [0.9.4.18] - 2026-10-23

### Added

- **Sub-GHz: Smart ID fine-sweep refinement** — After the pre-scan, Smart ID now
  re-centers the 8 strongest detected frequencies with the Remote Analyzer's
  31-point fine sweep (±300 kHz, 20 kHz steps) and uses the sweep's AM/FM
  verdict (preferred over the burst-based classifier) when identifying the
  signal.  The Remote Analyzer scene's fine stage now shares the same radio
  sweep helper (behavior unchanged).
- **Sub-GHz: Smart ID decoder confirmation** — When a fingerprint match links
  to a real protocol decoder (automotive/registry-linked signatures), Smart ID
  now makes one bounded (400 ms) real edge-capture decode attempt on the hit
  frequency; a successful decode upgrades the entry to a 100%-confidence
  decoder-named hit.  Attempts are limited to one per signature+band and a
  per-pass time budget; failed attempts are silent.
- **Sub-GHz: automotive keyfob signatures in Smart ID** — The Smart ID fingerprint database now carries per-protocol signatures for the 24 ProtoPirate automotive decoder families (Honda, Ford, Kia, Fiat, Renault, Mazda, Subaru, Chrysler, PSA, VAG) with bands, modulation, timing windows, bit ranges, and rolling-code security metadata drawn from the corrected protocol-registry timings. Each signature links to its registry decoder (new `registry_index` field) for future decode hand-off. Smart ID now names these protocols specifically instead of misclassifying them: Subaru and Kia V1 were labeled garage/weather, Honda V1 as weather, Renault V0 missed the fob floor, and Ford V1 was identified as a TPMS tyre sensor. Specific signatures outrank the generic "Car Key Fob" catch-alls, which still match unknown fobs. Host tests verify window/band/mod consistency with the registry and the specific-before-generic ordering. (Smart ID evolved from the RF Rosetta project.)

### Changed

- **Documentation: Smart ID naming alignment** — The signal-identification feature is now referred to as Smart ID consistently across the README, module headers, scene banners, and the Sub-GHz skill notes, including the on-screen title of the identifier sweep. The RF Rosetta lineage is preserved everywhere as provenance ("evolved from RF Rosetta (github.com/joelewis012/RF_Rosetta)"), and CHANGELOG history is untouched.

### Fixed

- **Sub-GHz: fix stale Proto Pirate timing references** — The Timing Tuner's protocol reference table now derives its values from the protocol registry (the decoder authority) instead of a hand-copied table that had drifted: Subaru was listed as 620/1620 µs (real: 800/1600), Chrysler V0 as 270/540 µs (real: 300/3400), Honda V1 and Kia V1 at half their true timings (1000/2000 and 800/1600), PSA AM doubled (real: 250/500), and CAME Atomo doubled (real: 200/400). Legacy percentage-based tolerance entries resolve to their registry-derived absolute delta. Also syncs two stale (informational-only) catalog timings: Renault V0 250/500 → 125/250 µs and Fiat V0 250/500 → 200/400 µs. New host tests pin the resolved values against the registry and assert catalog↔registry timing agreement so drift fails CI. Note: Star Line's decoder (400/800 µs) and ProtoPirate encoder (250/500 µs) disagree — left as-is pending a real capture, and documented in the test.

## [0.9.4.17] - 2026-10-22

### Added

- **Sub-GHz: ProtoPirate Fiat and Renault V0 RX decoders** — Replaced the Fiat V0, Fiat V1, and Renault V0 name-only placeholders with real frame parsers and waveform decoders. Fiat V0 decodes the differential-Manchester hop/fix frame (with an M1 correction for bit-63-set frames that upstream mis-decodes, and trailer/buffer-end commits suited to M1's capture splitting); Fiat V1 handles both timing variants (250/500 and 100/200 µs), commits structurally, and validates against the 9 public known BCM/Hitag2 keys, packing the matched key, TE variant, tail bits, and frame XOR into an 8-byte `Key_2` that reloads into the TX encoder; Renault V0 decodes the 82-bit 125/250 µs frame behind its C1/C2 checksum gate and persists the 18-bit tail word under the upstream-spelled `Key2:` field, with capture replay transmitting the saved frame verbatim (the upstream rebuild model does not fold the serial into the parity bits and fails its own checksum gate for most serials — documented limitation). Renault V0 registry corrected to 125/250/69 µs, 82-bit, 315/433/868 MHz AM; Fiat entries corrected (V0: 200/400 µs; V1: 102-bit minimum) and generic OOK-PWM replay flags removed. Host-tested with positive/negative waveform suites including encoder round trips; on-device RF validation not yet performed.
- **Sub-GHz: ProtoPirate Ford RX decoders** — Replaced the Ford V0, V1, and V2 name-only placeholders with real frame parsers and waveform decoders, including serial/counter/button extraction, CRC/structure validation, and full-preamble coverage. Preserved Ford V1's complete 64-bit `Key_2` with derived `Key_3` CRC and Ford V2's `Tail31`/`TailRaw` in `.sub` and `.sgh` captures so the existing TX encoders can replay saved files. Corrected dynamic AM/FM and dual-band registry metadata and removed inappropriate generic OOK-PWM replay flags.
- **Sub-GHz: ProtoPirate Honda RX decoders** — Replaced the Honda Static, V1, and V2 name-only placeholders with real frame parsers and waveform decoders, including serial/counter/button extraction and validation. Corrected their dynamic AM/FM and 315/433 MHz registry metadata, removed inappropriate generic OOK-PWM replay flags, and expanded the capture window for full Honda V2 preambles. Added positive and negative host waveform tests.
- **Sub-GHz: ProtoPirate Kia RX decoders** — Replaced the Kia V0, V1, V2, V3/V4, V5, and V7 name-only placeholders with real frame parsers and waveform decoders. Kia V0 covers the Kia/Suzuki/Honda V0/Mitsubishi sub-types with the sub-type persisted via the upstream-compatible `Type:` field; V3/V4 share one core with polarity-filtered wrappers and KeeLoq manufacturer-key (keystore Type 10) validation, committing structurally with zeroed fields when no key is provisioned; V5 recovers the counter through the Type 13 mixer key when available; V7 keeps the complemented-word CRC-8 gate. The build-time keystore generator now accepts any subset of Kia key types 10–13. Corrected the Kia registry entries (315/433 MHz, upstream AM/FM, V3/V4 68-bit minimum) and removed inappropriate generic OOK-PWM replay flags. Aligned the Kia TX encoders with the upstream wire formats: V0 symmetric PWM pairs with CRC-8 poly 0x7F and proper frame terminators, V3/V4 direct manufacturer-key encryption (no simple learning), V5 built-in-key fallback, V7 Manchester pair emission with the saved-candidate field layout and 15-pair tail pass, and V1/V2 key-only counter fallbacks matching the committed key layout. The capture pipeline now keeps undecoded buffers open across 1.5–5 ms gaps so long-symbol frames (Kia V1, Honda V1, Ford V0 mid-frame gap) accumulate instead of splitting at every long pulse, the capture buffer grew to 1280 pulses for gapless Kia V2 uploads, and Kia V1/V2 frames reconstructed through hidden-pair recovery require a valid CRC-4 to commit, dropping tail-truncated phantom decodes. Host-tested with synthetic positive/negative waveform suites; on-device RF validation not yet performed.
- **Sub-GHz: ProtoPirate models database** — The Proto Pirate menu gains a "Models DB" scene: a bounded, host-tested parser for the upstream v2 car-models database reads `SubGHz/models_db/models.txt` from the SD card and lists receiver presets (name + frequency + modulation). Selecting an entry applies the frequency and modulation and opens the Read scene with the ProtoPirate filter. Flipper preset names map to M1's SI4463 AM/FM presets; the published Honda `FuriHalSubGhzPresetCustom` CC1101 register blob is acknowledged but never consumed — it maps to M1's FM476 preset instead. Entries with unknown presets or out-of-range frequencies are skipped; a missing or invalid database shows an install hint. The upstream database ships in the repo at `subghz_database/models_db/models.txt` with attribution in `SOURCES.md`. 20 host tests cover parsing, mapping, truncation, and malformed inputs.
- **Sub-GHz: remaining ProtoPirate automotive RX decoders** — Replaced the final three name-only placeholders with real frame parsers and waveform decoders, completing all 19 ProtoPirate automotive decoder ports. Mazda V0 decodes the Manchester frame behind its 0xD7/0x5A sync-tail bytes and bytewise-sum checksum; Subaru decodes the 800/1600 µs PWM frame (structural only — upstream has no working checksum, kept faithful); Chrysler V0 decodes the 80-bit dual-payload frame (300 µs short marks, 3400/3700 µs long marks, seed/XOR-transform blocks) with an M1 adaptation that re-runs the upstream state machine pre-armed for buffers split at the 15.6 ms frame gap. Chrysler's 16-bit second wire word persists as a 2-byte `Key_2` and reloads into a verbatim replay path, host-tested end-to-end (plaintext rebuild → decode → verbatim replay → identical decode). Subaru (800/1600/200 µs) and Chrysler (300/3400/3700 µs, 80-bit) registry timings corrected to upstream, proto-pirate catalog entries aligned, and generic OOK-PWM replay flags removed. Host-tested with positive/negative waveform suites; on-device RF validation not yet performed.
- **Sub-GHz: Remote Analyzer scene** — The Proto Pirate menu gains a Remote Analyzer: an asynchronous SI4463 scene that two-stage sweeps for a signal's frequency (6 region-aware hopper frequencies coarse, then ±300 kHz @ 20 kHz fine), reports frequency/RSSI/modulation (AM classified by a steep >6 dB neighbor drop at the fine peak), smooths the reading with an adaptive filter, and holds the last reading briefly when the signal drops. OK pauses/resumes the sweep; LEFT/RIGHT adjust the trigger level (−110…−60 dBm). The detection logic is a pure host-tested module (23 tests) derived from ProtoPirate's detection concepts without the CC1101 register worker; the scene shares the Timing Tuner's radio lifecycle with instant BACK cancellation. On-device detection validation is still outstanding.
- **Sub-GHz: ProtoPirate saved-capture match/update** — Receiver Info now finds matching `.sub` and `.sgh` captures by protocol and serial (or key), applies the 50-count compatibility margin, preserves the existing file format/preset, and offers Update instead of creating a duplicate. Decoded Serial/Btn/Cnt fields are persisted for subsequent matching. Includes the documented phased plan for the remaining portable ProtoPirate decoders, models database, and SI4463 Remote Analyzer.

### Changed

- **Documentation: ProtoPirate parity closeout** — Synced the inventories with the completed ProtoPirate parity programme: the README Proto Pirate feature description now covers the 19 real automotive decoders, the models database, and the Remote Analyzer scene; the Flipper-import inventory's Sub-GHz decoder counts and Grand Total were restated to the true current values (132 decoder files — the table had drifted behind the tree) with ProtoPirate provenance recorded for the 23 derived decoders; and `documentation/subghz_emulation_status.md` records the outstanding on-device RF validation items.

## [0.9.4.15] - 2026-10-18

### Added

- **Sub-GHz: TPMS sensor activation** — Activate nearby TPMS sensors with a
  125 kHz RFID field for three seconds while continuing Sub-GHz reception.

## [0.9.4.14] - 2026-10-17

### Added

- **Sub-GHz: ProtoPirate TX encoders — PSA, Kia V6, VAG** — captured keyfobs of
  the three fully-decrypted ProtoPirate protocols can now be transmitted, not
  just decoded: PSA frames re-encrypt via the recovered TEA key material
  (Emulate on the Brute Force result screen, counter auto-advances); Kia V6
  (AES-128, keystore-gated) and VAG (AUT64/TEA, all four frame types, counter
  auto-increment) replay through the standard KEY pipeline with Btn/Fx and
  Key2/Serial/Cnt/Type persisted on capture save.  Includes the AUT64 encrypt
  port alongside the existing decrypt.  Ported from RocketGod-git/ProtoPirate.

### Changed

- Documentation: Updated the README, architecture and firmware guidance with current
  protocol/database counts, build and release behavior, ESP32 recommendations, and
  corrected Markdown links. Refreshed the public-forks tracker after checking upstream.
  Clarified that fixed-code code-space transmission and Proto Pirate rolling-code key
  recovery are distinct Sub-GHz tools.

## [0.9.4.13] - 2026-10-17

### Added

- Integrate opt-in Bluetooth Direct/NUS with the native ESP32 brain relay, including qMonstatek request/reply routing, persisted advertising preference, and screen mirroring through the brain's 5 fps BLE path.
  - Fragment large native ESP32 RPC requests across fixed-size M1 Link transactions.
- **RPC: GPIO and I2C hardware scans** — Add USB RPC commands for a read-only external GPIO level snapshot and bounded I2C address-range scans.
- **WiFi Hotspot** — persist editable SoftAP credentials, use the native ESP32
  SoftAP RPC, and report connected clients and upstream NAT status.
- **WiFi: primary network auto-connect** — Select a saved network as the primary network and opt in to a single boot-time connection attempt; no other saved network is tried as fallback.

### Changed

- RPC request responses and screen streams now use their originating transport,
  while USB RPC mode remains isolated from mobile-session state.
- Documentation: Release builds, PR firmware builds and changelog stamping now run only for changes to firmware inputs (C/H/INC/S/LD sources, CMake files, build-time generator scripts), so docs, CI and test-only changes no longer produce a new version.
- Documentation: Changelog fragments are now assembled and the next release version is stamped into `CHANGELOG.md` inside the PR branch before merge (new Prepare Changelog workflow), replacing the separate post-release changelog stamp PR.
- Documentation: Recommend the native CD3 brain ESP32 firmware as the primary
  choice for most M1 users, while documenting current capability gaps and
  supported alternatives.

### Fixed

- **ESP32: retry transient compatibility-probe failures** — Do not cache a failed coprocessor probe for the entire STM32 boot; retry after a short cooldown so qMonstatek can recognize a brain ESP32 that was not ready during the initial probe.

## [0.9.4.11] - 2026-10-14

### Added

- **Sub-GHz: PSA + Renault V1 brute-force key recovery (Proto Pirate)** — Proto
  Pirate → Brute Force attacks saved PSA TEA-mode (type 0x36) and Renault V1
  captures carrying `Key_2`: the PSA two-phase TEA search (2 × 2^24 candidates)
  and the Renault V1 Hitag2 IV search (2^18 candidates) run on a background task
  with a live progress bar and cancellation.  M1's decoders now identify
  PSA TEA-mode frames on capture and save both protocols in the
  ProtoPirate-compatible `Key`/`Key_2` layout.  A hit saves a
  `<name>_recovered.sub` patched with the recovered fields (PSA: Serial/Btn/Cnt/
  Type/Seed; Renault V1: Seed + Recovered), and for Renault V1 the recovered
  seed unlocks Emulate: a fresh frame with an incremented counter is
  synthesized and transmitted.  Ported from RocketGod-git/ProtoPirate.
## [0.9.4.10] - 2026-10-13

## [0.9.4.9] - 2026-10-13

### Added

- **Sub-GHz: Restaurant Pager app** — Receive and edit Princeton/SMC5326 restaurant pages, replay one pager or explicitly confirmed batches, save named stations by category, and configure the pager limit and transmit repeat count.
## [0.9.4.8] - 2026-10-13

### Added

- **Bluetooth: BLE monitor and detector tools** — Added continuous AirTag-like
  Apple advertisement monitoring and heuristic candidates for BLE serial modules,
  Flock name patterns, and Ray-Ban Meta signatures. Name matches are not proof
  of malicious activity; raw advertisement matching requires binary-SPI transport.
- **Bluetooth: BLE Signal Finder** — select a nearby device and track its signal strength across repeated scans.
- **NFC: NDEF Maker** — write URL, text, phone, and Wi-Fi records to Type 2 tags.
- **LF-RFID: T5577 password clearing** — clear a protected tag using its supplied current password.

### Changed

- Documentation: Trimmed README references to third-party M1 forks and companion software while preserving general compatibility and setup guidance.
## [0.9.4.7] - 2026-10-10

### Added

- **Sub-GHz: Weather Station and TPMS apps** — Add event-driven sensor receivers with frequency configuration, bounded reception history, and packet details; Weather Station automatically alternates OOK and FSK.

### Changed

- **TPMS: Schrader GG4 telemetry** — decode validated sensor frames and show tire pressure in bar and temperature in °C on receiver list and detail screens.
## [0.9.4.6] - 2026-10-10

### Added

- **Sub-GHz: POCSAG Pager app** — Add a live receiver with 512/1200/2400 baud decoding, decoded message history and details, and a DAPNET default frequency.
## [0.9.4.5] - 2026-10-10

### Changed

- Sub-GHz: accept decrypted headerless Kia Type 11/12 entries and VAG offset hexdumps
  as ProtoPirate build secrets, while keeping key material out of tracked files.
## [0.9.4.4] - 2026-10-09

### Added

- **Sub-GHz: ProtoPirate key injection** — optionally embed plaintext Kia V6 and VAG keystore data into firmware builds using the `KIA_V6_KEYSTORE_RAW` and `VAG_AUT64_KEYSTORE_RAW` Actions secrets; encrypted entries are ignored.
- Sub-GHz: added a real decoder for the Fiat V2 (FCA) automotive keyfob protocol (Manchester, 112-bit), so M1 can now identify and parse these signals — UID, button, rolling counter and hop — from a capture instead of only replaying them. Ported from the ProtoPirate reference; host-tested.
- **Sub-GHz: Kia V6 and VAG field decoding** — Decode Kia V6 serial, button, and counter with optional Kia keystore keys; decrypt VAG type-1 AUT64 and type-2 TEA frames. Receive-side decoding only.
- Sub-GHz: real RX-identify decoders for ProtoPirate automotive keyfobs — Renault V1, PSA, and Ford V3 are now fully decoded (cipher-free), and VAG is identified (prefix/type/button). Previously these were TX-replay-only placeholders.

### Changed

- Sub-GHz tests: add a synthetic lifecycle contract for future ProtoPirate
  brute-force cores, covering progress, cancellation, and match/no-match status
  without real protocol frames, keys, or cryptographic search logic.

### Fixed

- Sub-GHz: Increase live and offline pulse capacity for long Kia V6 frames, and
  restore Renault V1's supported 315, 433, and 868 MHz frequency bands.
## [0.9.4.3] - 2026-10-09

### Added

- LF-RFID read sweep now also energises a 128 kHz ASK carrier (125, 128 and 134.2 kHz ASK, then PSK), and the read timeout was extended to cover all four carrier dwells. This changes excitation only; no new tag decoders were added.
## [0.9.4.2] - 2026-10-07

### Added

- Live RSSI bar now also shown on the Read Raw screen while listening (before recording starts).
## [0.9.4.1] - 2026-10-06

### Added

- **ESP32: support Monstatek MtkCore firmware over its Legacy-SPI compatibility
  adapter.** MtkCore speaks our m1_link binary-RPC wire protocol but reports a
  zero capability bitmap by design, so the host previously misdetected it as an
  AT device and disabled every feature. The host now fingerprints MtkCore
  (`cap_bitmap == 0` plus a dotted-semver `fw_name` such as `0.8.1.0`),
  synthesises the new `M1_ESP32_CAP_PROFILE_MTKCORE` capability profile, and
  routes it to `ESP32_TRANSPORT_RPC`. This lights up WiFi
  scan/join/deauth/beacon/handshake/SoftAP/packet-monitor/captive-portal and BLE
  scan/adv/GATT. ESP-NOW, 802.15.4, PMKID, karma, probe-flood and BLE HID/spam
  remain unsupported over the compat adapter. The host-side Native M1 SPI v1
  codec/client exists, but live SPI activation is not yet implemented. Detection
  and transport routing are host-tested (`tests/test_esp32_caps.c`,
  `tests/test_esp32_feature_map.c`).
- **ESP32: add the host-side codec and client for MtkCore's canonical "Native M1
  SPI v1" transport.** This is the full-feature-parity transport MtkCore exposes
  alongside its Legacy-SPI compatibility adapter (magic `"M1S1"`, 1024-byte
  cells, a 40-byte little-endian header, CRC32C framing, 16-bit service + 16-bit
  opcode addressing, request-id fragment reassembly, and a paginated per-opcode
  `GET_CAPABILITIES` negotiation in place of a capability bitmap). The new
  `m1_esp32_native.h` codec and `m1_esp32_native.c` client implement the
  HELLO handshake, single- and multi-cell request/response exchange, and
  decoders for PING, GET_API_IDENTITY and GET_CAPABILITIES, driven through an
  injectable 1024-byte exchange primitive. Every host-verifiable part is covered
  by `tests/test_esp32_native.c` (31 tests: CRC32C check-value anchor, exact
  header byte offsets, cell build/verify, fragment reassembly, payload decoders,
  and the client over a fake transport). The physical 512→1024 SPI handshake and
  live transport activation are deferred to an on-hardware follow-up: MtkCore's
  own source documents the HELLO negotiation payload and the cell-size handshake
  as undefined, so they cannot be validated without the device.
- **ESP32: add host-side codec, client driver and PCAPNG encoder for
  MonstaShark-equivalent WiFi capture.** MtkCore's Native M1 SPI v1 transport
  exposes a monitor-mode packet-capture service (`0x0004`) that returns raw
  802.11 frames with per-frame RSSI/channel metadata; our fork previously had no
  transport for it. The new `m1_esp32_capture.h/.c` implements the CAPTURE
  service codec (START/POLL_READ/STOP request builders, the START-token and
  POLL_READ frame-record parsers, and a `GET_CAPABILITIES` capability gate) plus
  a thin client driver layered on `mtk_native_call`, and `wifi_pcapng.h/.c` is a
  pure-logic PCAPNG + radiotap encoder that turns those raw frames into a
  Wireshark-openable capture stream (SHB/IDB/EPB, `LINKTYPE_IEEE802_11_RADIOTAP`).
  Both modules are buffer-only (no new static RAM) and fully host-tested
  (`tests/test_esp32_capture.c`, `tests/test_wifi_pcapng.c`). Consistent with the
  native transport, the physical 1024-byte SPI exchange primitive and live
  session-to-SD capture wiring are deferred to an on-hardware follow-up; the
  codec, driver and encoder are complete and host-verified today.
- **WiFi sniffers now save MonstaShark-equivalent PCAPNG captures to SD.** When the
  ESP32 is on the RPC "M1 Link" transport, the packet sniffers (All / Beacon /
  Probe / Deauth / SAE / Pwnagotchi, via `wifi_sniffer_run`) open a capture
  session and write every raw 802.11 frame — with per-frame radiotap
  RSSI/channel metadata — to `capture/sniffNNN.pcapng` (auto-indexed 0..999,
  Wireshark-openable, `LINKTYPE_IEEE802_11_RADIOTAP`). The new
  `m1_pcap_capture.h/.c` session wraps the existing host-tested `wifi_pcapng`
  encoder over FatFS; frames are captured up to a 512-byte snaplen while the EPB
  `original_len` preserves the true frame length. The SD-write glue is fully
  host-tested through the stdio-backed FatFS stub (`tests/test_pcap_capture.c`),
  and the session is heap/buffer-only (no new static RAM; link RAM unchanged).
  The decoded-record sniffers (EAPOL and the binary-SPI `CMD_PKTMON_NEXT` path)
  do not deliver raw frames and are left unchanged.

### Changed

- **Version: next release line is now v0.9.4.x.** `FW_VERSION_BUILD` bumped from `3` to `4` in `m1_fw_update_bl.h`; `FW_VERSION_RC`/`M1_HAPAX_REVISION` stay `0` so the release workflow auto-increments to `v0.9.4.1` for the first release on the new line.
- **Docs: refreshed README for official Monstatek v0.8.1.0 / MtkCore.** Updated the stock-comparison version, documented MtkCore as the official ESP32 firmware (including PCAPNG capture), merged duplicate DFU instructions, corrected the test-file count and trimmed the obsolete pre-v0.9.0.124 upgrade notes.

### Fixed

- **NFC/RFID: keep the backlight on for the read result** — a successful read that
  followed a long scan with no button press could show its result/info screen
  with the backlight already dimmed by the inactivity timer. The read-complete
  screen now wakes the backlight and restarts the inactivity timer so the result
  is actually visible (ported from upstream Monstatek). Scanning still times out
  normally. The backlight screen-saver decision is now host-tested
  (`tests/test_lcd_saver.c`).
## [0.9.3.16] - 2026-09-04

### Added

- **Sub-GHz: Guard the frequency-mask ceiling against silent overflow.**
  The Sub-GHz frequency preset table is already at the 64-bit ceiling a `uint64_t` freq mask can address (63 real presets + Custom == indices 0..63). Added a compile-time `#error` guard in `subghz_freq_presets.h` plus a host-side regression test (`test_freq_preset_custom_fits_in_uint64_mask`) so that adding one more preset in the future fails loudly instead of silently truncating/overflowing `subghz_protocol_freq_mask_for_registry()` and the Config scene's allowed-frequency mask.

### Changed

- **Sub-GHz: Limit Config scene frequency/modulation choices to registry-supported combinations.**
  The shared Config scene now filters the frequency and modulation pickers based on the active protocol scope. Proto Pirate Receiver exposes only OOK/AM at 433.92 MHz (plus Custom); the regular Read scene uses the full Sub-GHz registry; Read Raw remains completely unfiltered so arbitrary signals can still be captured. Hopping is hidden when the filtered frequency list cannot cover the hopper table.

### Fixed

- **Sub-GHz: Fix Config scene registry-filter regressions found in review.**
  The frequency allowed-mask is now `uint64_t` (63 real presets + Custom needed 64 bits, so the previous `uint32_t` truncated/undefined-shifted valid choices away). Read Raw's unrestricted Frequency/Modulation controls can cycle again — the cycling helper no longer short-circuits for the unfiltered filter mode. Full-registry frequency filtering now keeps every registry-supported preset within an active band (e.g. Magellan at 319.5 MHz, Somfy Telis at 433.42 MHz) instead of collapsing each band to its nearest center preset.
## [0.9.3.15] - 2026-09-04

### Added

- **Sub-GHz: ProtoPirate Tier-A automotive TX encoders** — Implemented pure-logic transmit encoders for Chrysler V0, Honda Static, Ford V0, Fiat V0, Renault V0, Mazda V0, Subaru, Kia V0/V1/V2, Kia V7, and Star Line, wired into the existing KEY→RAW transmitter pipeline via the ProtoPirate dispatcher.
- **Sub-GHz: ProtoPirate Tier-B automotive TX encoders** — Implemented pure-logic transmit encoders for Honda V1/V2, Ford V1/V2, Kia V3/V4/V5, and Fiat V1, completing the Tier-B catalog in the ProtoPirate dispatcher.
## [0.9.3.14] - 2026-09-04

### Fixed

- **RFID: Pet Scanner watchdog reset** — Feed the IWDG inside the RFID read delegate and LF-RFID RX thread so long scans no longer trigger a watchdog reboot after 5–10 seconds.
## [0.9.3.13] - 2026-09-04

### Added

- **Infrared: Custom Remotes** — On-device IR learning with decoded + RAW fallback capture, remote and button rename/delete, filename sanitization/deduplication, and host-side regression tests. Adapted from dagnazty/M1_T-1000 Phase 3 to Hapax's scene architecture.
## [0.9.3.12] - 2026-09-03

### Changed

- Documentation: added agent instructions requiring evidence from this repository
  (a cited file and line) before removing or disabling any existing capability —
  research-agent and web summaries are hypotheses, not evidence — and requiring
  that design problems be solved with automatically-correct behaviour instead of
  a user-facing setting. The Sub-GHz skill now records that `Bresser 5in1`/`6in1`
  are FSK weather protocols, so the Weather Station scene must keep cycling AM and
  FSK automatically.

### Fixed

- **Weather Station: sensors are now actually captured, with a Flipper-style
  sensor list and detail view.** Reception fixes: the scene clears the raw
  record-mode flag on entry (a stale flag left by the Read scene diverted TIM1
  capture edges into the raw ring buffer and starved the decoder); decoding is
  scoped to weather-typed protocols while the scene is active, so a generic
  gate/remote protocol can no longer consume a weather burst first; weather
  packets are segmented with a 5 ms boundary instead of the generic 1.5 ms one,
  since weather PPM protocols encode bits as gaps of up to ~4 ms and every frame
  used to be split into undecodable fragments; a failed decode is retried with
  sliding start offsets, recovering frames that begin mid-buffer after a
  sync/preamble burst; and the per-modulation dwell is now 60 s instead of 4 s,
  because sensors re-transmit only every 30-60 s so the old window almost always
  fell between two bursts. Scanning still alternates AM/OOK and 2FSK
  automatically — FSK weather sensors (Bresser 5-in-1 / 6-in-1 and Fine Offset
  derivatives) are registered protocols — and no modulation selection is
  required from the user. Sensor fields (id, channel, button, battery,
  temperature, humidity) are now extracted with Flipper-compatible bit layouts
  and checksum validation for 19 protocols, instead of only the four that
  previously filled the shared weather struct. Captured sensors are listed one
  row per sensor (protocol, temperature, humidity, age) with UP/DOWN to scroll;
  OK opens a detail view showing protocol and bit count, serial, channel,
  button, battery state, the raw data word and a boxed temperature/humidity/age
  readout; BACK returns to the list.
## [0.9.3.11] - 2026-09-03

### Added

- **BadUSB: `STRINGDELAY`, `SYSRQ`, `ALTCHAR` and `ALTSTRING`/`ALTCODE`
  DuckyScript commands** — the BadUSB engine now covers the remaining common
  Flipper/Momentum DuckyScript commands. `STRINGDELAY <ms>` (alias
  `STRING_DELAY`) inserts a delay between each typed character for slow targets;
  `SYSRQ <key>` issues the Linux Magic SysRq combo (Alt+PrintScreen+key);
  `ALTCHAR <code>` types a single character via the Windows Alt+Numpad method;
  and `ALTSTRING`/`ALTCODE <text>` types an entire string using Alt+Numpad
  codes. The digit→keypad mapping and command classification are pure-logic and
  covered by host-side unit tests. Combined with the new `WAIT_FOR_BUTTON_PRESS`
  support, this completes 14/14 parity with Flipper/Momentum command families.
- **BadUSB: `HOLD` and `RELEASE` DuckyScript commands** — the BadUSB engine now
  supports pressing and holding keys/modifiers across subsequent commands.
  `HOLD <combo>` presses and holds one or more keys (e.g. `HOLD SHIFT`,
  `HOLD CTRL c`), and they stay down — even across `DELAY`s — until a matching
  `RELEASE <combo>` (or a bare `RELEASE`, which releases everything). The held
  keys are merged into every HID report (up to the 6-key boot-keyboard limit)
  and are always released when the script ends. Held-key bookkeeping lives in a
  new pure-logic module (`badusb_hold`) covered by host-side unit tests.
- **BadUSB: `STRINGLN` and `REM_BLOCK`/`END_REM` DuckyScript commands** — the
  BadUSB engine now supports two standard Flipper/Momentum DuckyScript commands
  that many payloads rely on. `STRINGLN <text>` types the text and then presses
  ENTER (a bare `STRINGLN` just presses ENTER), and `REM_BLOCK` … `END_REM`
  delimits a multi-line comment block so long payloads can be documented without
  a `REM` on every line. Both are parsed by the pure-logic DuckyScript parser and
  covered by host-side unit tests.
- **BadUSB: `WAIT_FOR_BUTTON_PRESS` DuckyScript command (experimental)** — the
  BadUSB engine now recognizes and acts on `WAIT_FOR_BUTTON_PRESS`, completing
  parity (14/14) with the Flipper/Momentum DuckyScript command families. Because
  the M1 has no dedicated "continue" key during a run, the command is mapped to
  "pause until any M1 keypad button is pressed" (OK/UP/DOWN/LEFT/RIGHT resume,
  BACK aborts). As this behavior is **experimental**, a paused script is signaled
  non-intrusively three ways: an on-screen "BadUSB Paused / WAIT_FOR_BUTTON
  (experimental)" prompt, a slow (~1 Hz) red LED flash for the duration of the
  wait, and a debug-log warning. The command classification is pure-logic and
  covered by host-side unit tests.
## [0.9.3.10] - 2026-09-03

### Added

- Sub-GHz Weather Station monitor now performs a Momentum-style dual-modulation RX scan, alternating between OOK/AM650 and 2FSK on 433.92 MHz so it can receive both OOK stations (Oregon, Acurite, Nexus-TH, Auriol, ...) and FSK stations (LaCrosse TX141TH-Bv2, Bresser, Fine-Offset clones). The monitor also now correctly starts the RX input-capture and feeds the protocol decoder — previously it armed neither, so it could not decode any weather signal. The active modulation (AM/FSK) is shown in the header.

### Fixed

- Sub-GHz Weather Station monitor now recognizes **all** weather-station protocols. It previously used a hard-coded protocol-index range that matched only 3 of the ~35 weather protocols, so decoded readings from Nexus-TH, Acurite-606/609, Auriol, GT-WT02, Bresser, TFA and many others were silently discarded and never shown. Classification is now driven by the protocol registry's weather type.
## [0.9.3.9] - 2026-09-02

### Added

- **RFID: Pet Tag Scanner** — New "Pet Scanner" entry in the 125 kHz RFID menu
  that reads ISO 11784/11785 FDX-B animal microchips and displays them in a
  pet-chip view: 15-digit ID (country + national code), country code and the
  animal-application flag, with the standard Retry / More bottom bar.
## [0.9.3.8] - 2026-09-02

### Changed

- **Main menu: battery indicator moved further left** — The battery glyph added
  in #741/#745 was positioned right up against the menu item icon column and
  the selection highlight frame, with almost no gap. It is now shifted left to
  use the free space above the M1 logo, leaving a comfortable margin before
  the menu items.
## [0.9.3.7] - 2026-09-02

### Fixed

- **RAM: ESP32 flasher stubs moved from RAM to flash** — the ~91 KB
  `esp_stub[]` table (`Esp32_serial_flasher`) was being placed in RAM (`.data`)
  because its payloads were non-`const` compound literals. Making them `const`
  moves them to flash (`.rodata`), cutting RAM usage from 99.98% (144 bytes
  free) to 85.80% (~93 KB free) with no change to flash usage. Resolves the
  critical RAM-budget condition (#747).
## [0.9.3.6] - 2026-09-02

### Changed

- **Main menu: battery indicator now matches the splash/home screen** — The main
  menu's battery glyph (added in v0.9.3.4, cherry-picked from NipTek-M1) used a
  different icon and layout than the rest of the firmware. It now reuses the
  same `m1_draw_battery_indicator()` widget as the home screen (identical
  frame, proportional fill, and charging-bolt style), positioned in the free
  top-left area above the M1 logo. The old triangle-based charging bolt and
  below-icon percentage layout were removed as unused.
## [0.9.3.5] - 2026-09-02

### Fixed

- **WiFi: post-deauth follow-up menu overlap** — `m1_message_box_choice()` now
  stacks button labels vertically when there are more than two of them, fixing the
  garbled/overlapping "Handshake / Evil Portal / Done" prompt shown after a per-target deauth.
  "Handshake / Evil Portal / Done" prompt shown after a per-target deauth.
## [0.9.3.4] - 2026-09-02

### Added

- **Main menu: battery indicator** — Battery glyph (outline + proportional fill),
  percentage, and a charging bolt now show in the free top-left area of the main
  menu, above the M1 logo. Reads the cached power status, so it's cheap on every
  redraw. Cherry-picked from the [NipTek-M1](https://github.com/Nipahc/NipTek-M1) fork.
## [0.9.3.3] - 2026-09-02

### Removed

- **Settings: About scene** — Removed the Settings > About screen (firmware/company
  info + M1 device image pages). Device info is now shown on the Dashboard.
## [0.9.3.2] - 2026-09-02

### Added

- **Peer link (ESP-NOW): app-layer protocol modules** — Foundation for M1↔M1
  peer link over the ESP-NOW compatibility layer: application-layer
  fragmentation (`espnow_chunk`) that carries up to 104-byte payloads across the
  42-byte SPI ceiling, saved-capture sharing helpers (`espnow_shareable`), short
  peer text messaging (`espnow_message`), a danger-gated remote-trigger state
  machine (`espnow_trigger`), and an Encrypt-then-MAC authenticated-encryption
  envelope (`espnow_crypto`, AES-256-CBC + HMAC-SHA256).  Peer Link also now
  exposes Messages, Send Capture, and Remote Trigger scenes: paired devices can
  compose text messages up to the 30-byte protocol limit using direct
  C3-friendly frames for short text; send
  saved Sub-GHz/NFC/RFID/IR captures through the existing storage browser; use
  Send to Peer shortcuts from saved capture action menus over the CRC-checked
  transfer path; request a paired peer to replay a named Sub-GHz/IR capture only
  after explicit receiver consent; and opportunistically encrypt paired app
  payloads with plaintext fallback when the optional HELLO/ACK crypto negotiation
  is unavailable.  The pure modules
  have host unit tests; live use is gated behind `M1_ESP32_CAP_ESPNOW`, which the
  STM32 now infers for confirmed native CD3 until brain firmware self-reports bit
  24 directly.
## [0.9.3.1] - 2026-09-01

## [0.9.3.1] - 2026-09-01

### Added

- **ESP32: last feature RPC call diagnostics (issue #719 Phase 2)** — A field
  read-back confirmed the brain-CD3 M1_RPC probe fix (Phase 1): the dashboard now
  reports a real firmware name and a non-zero, WIFI_SCAN-capable capability
  bitmap. WiFi Scan still fails, but the probe's tiny single-frame PING/
  GET_STATUS exchange never exercised the separate bulk-list M1 Link FRAG
  reassembly path that WIFI_SCAN (and Station Scan / BLE Scan) actually use.
  `m1_esp32_rpc_call()` — the single client every ESP32 feature dispatches
  through — now records a snapshot of its last invocation (opcode, whether the
  transport returned a matching frame, raw frame byte count, final status, and
  decoded payload byte count), readable via `m1_esp32_rpc_get_call_diag()` /
  `m1_esp32_rpc_call_diag_format()` and shown on a new Settings > Dashboard page
  5/5 (e.g. `"op0103 no-reply st253 r0 p0"`), so the next WiFi Scan failure
  report can name the exact failure mode instead of "still fails".
- **Settings Dashboard: ESP32 probe diagnostics** — A new Dashboard page (4/5)
  shows the result of the last ESP32 firmware detection probe (which stage
  resolved, the M1_RPC PING transport return code and byte count, the resolved
  capability bitmap, and whether the host AT task was running at probe time). This
  makes the "ESP32 Unknown (fallback)" failure (issue #719) observable on-device
  without a debugger.
- **ESP32: wall-clock timing on the "no-reply" feature RPC diagnostic (issue #719 Phase 6)** —
  A repeat field report showed WiFi Scan still failing with the exact same
  `Settings > Dashboard > page 5/5` line (`"op0103 no-reply st253 r0 p0"`) even
  after the Phase 5 timeout widening, which is ambiguous: it cannot tell apart
  "the scan genuinely needs longer than the 10 s budget" from "the transport
  gave up early despite the fix." The `"no-reply"` line now appends how long
  the M1 Link transport actually waited, e.g.
  `"op0103 no-reply st253 r0 p0 t10s"` (waited the full budget — needs more
  time) vs `"op0103 no-reply st253 r0 p0 t1s"` (gave up early — a poll-budget
  bug, not a too-small number), pinpointing which root cause to chase next.
- # Brain ESP32 NTP clock sync on WiFi connect
- `wifi_sync_rtc()` now handles the brain CD3 (M1_RPC) transport path.
  When connected via `ESP32_TRANSPORT_RPC`, it issues a `SYS_SNTP_SYNC` RPC call
  to the brain firmware (which queries `pool.ntp.org` internally) and applies
  the returned UTC time to the M1 RTC — matching the NTP sync that the AT
  firmware path has always performed on connect.

### Fixed

- **Dashboard: RPC diagnostic wall-clock suffix no longer runs off-screen** — the
  System Dashboard's ESP32 RPC diagnostics page (5/5) drew the last feature
  call's trailing " tNs" wall-clock suffix (issue #719 Phase 6) in-line with
  the rest of the diagnostic line, which overflowed the 128px display and
  made it unreadable. The suffix is now split onto its own line.
- **ESP32: brain-CD3 M1_RPC probe raced the host AT task on SPI3 (issue #719 Phase 1)** —
  On-device diagnostics (added previously) showed the host AT task
  (`spi_trans_control_task`) already running whenever the brain-CD3 M1_RPC PING
  was attempted, and the full-duplex M1 Link transfer never took the shared
  SPI3 mutex, so the two could corrupt each other's framing and the brain was
  permanently misdetected as `ESP32 Unknown (fallback)` with an all-zero
  capability bitmap. The M1_RPC brain probe now runs *before* the host AT task
  is started, so a brain-only device is probed without ever touching the AT
  task, and `m1link_hal_xfer()` now takes the same SPI3 mutex the AT task uses
  whenever that task exists, so the two transports can no longer overlap even
  if the AT task was already started by an earlier feature.
- **ESP32: M1 Link poll budget now paced on real wall-clock time (issue #719
  Phase 7)** — A field read-back showed `"op0103 no-reply st253 r0 p0 t0s"`: the
  transport gave up in well under a second despite the 10 s WIFI_SCAN timeout.
  `spi_m1link_send_recv_bin()` converted the caller's timeout into a fixed poll
  COUNT assuming ~50 ms per poll, but a poll completes in well under a
  millisecond whenever the brain's HANDSHAKE line is already asserted, so the
  count-based budget could exhaust in a fraction of the intended window. The M1
  Link transport now paces its poll loop on `HAL_GetTick()` directly via a new
  `m1_esp32_m1link_send_recv_timed()` helper, so it always waits the caller's
  full requested timeout regardless of how fast individual transactions
  complete.
- **ESP32: fix "Last feature RPC: no call yet" on the first WiFi Scan (issue #719)**
  — `m1_esp32_active_transport()` only read the *cached* capability bitmap and
  never re-probed, so before `m1_esp32_caps_init()` had run at least once in a
  session it read back an all-zero bitmap and misclassified a brain-CD3 device
  as `ESP32_TRANSPORT_NONE`. The un-gated WiFi Scan / "Scan & Connect" entry is
  typically the very first ESP32 feature a user tries, so its scan silently
  fell through to the legacy binary-SPI scan path instead of
  `m1_esp32_rpc_wifi_scan()` — `m1_esp32_rpc_call()` was never invoked, and
  Settings > Dashboard page 5/5 kept reading "Last feature RPC: no call yet"
  even after a scan was attempted. `m1_esp32_active_transport()` now
  self-primes exactly like `m1_esp32_has_cap()`: it runs `m1_esp32_caps_init()`
  first (only once the ESP32 HAL transport is up) whenever the bitmap has not
  yet been queried.
- **ESP32: WiFi Scan RPC timeout too short for a real scan (issue #719 Phase 5)** —
  Field read-back on Settings > Dashboard > page 5/5 confirmed WiFi Scan was
  failing with `"op0103 no-reply st253 r0 p0"`: the brain's WIFI_SCAN
  request/response replies only once the *entire* channel sweep completes
  (unlike STA_SCAN/BLE_SCAN's quick start-then-poll pattern), so the shared
  2 s timeout used for prompt control commands was too short and the M1 Link
  transport gave up before a real scan finished. `m1_esp32_rpc_wifi_scan()`
  now uses a dedicated, longer `M1_ESP32_RPC_WIFI_SCAN_TIMEOUT_S` (10 s).

## [0.9.2.41] - 2026-08-10

### Fixed

- **ESP32 brain-CD3 detected as "Unknown (fallback)" — SPI FIFO byte-shift** —
  the full-duplex "M1 Link" probe that detects the native brain CD3
  (`bedge117/m1-esp32-brain`) runs *after* the half-duplex AT / SiN360 probes.
  A half-duplex transfer that timed out against a non-responding slave could
  leave a byte of residue in SPI3's RX/TX FIFO, byte-shifting every subsequent
  full-duplex frame so the `M1_RPC` PING/GET_STATUS reply never passed CRC —
  detection then fell through to `Unknown (fallback)` and every ESP32 feature
  was gated off ("AP scan failed", "Not supported by Unknown (fallback)",
  "No Targets found"). Two complementary fixes: (1) `spi_m1link_send_recv_bin`
  now calls `HAL_SPI_Abort()` to flush the FIFOs before each M1 Link
  transaction; (2) `m1link_parse_frame` scans for the RPC magic across the full
  receive buffer rather than trusting offset 0, validating version/length/CRC at
  each candidate so stray `0x4D 0x31` byte pairs cannot cause false matches.
## [0.9.2.40] - 2026-08-10

### Added

- **ESP32 caps: `m1_esp32_caps_is_queried()` predicate** — New probe-free
  predicate that returns whether the capability cache has been populated from a
  prior successful probe. Safe to call from any display-draw path.
- **Settings Dashboard: ESP32 firmware identification** — The system page of the
  Settings Dashboard now shows the detected ESP32 firmware name (e.g.
  `ESP32 SiN360-0.9.6`) when capability data has been cached from prior ESP32
  feature use. If no cached data exists, the line prompts the user to scan WiFi
  to detect the firmware. The name is read from the caps cache without
  triggering a probe, so the dashboard repaints instantly in all cases.
## [0.9.2.39] - 2026-08-10

### Fixed

- **ESP32: native CD3 RPC dispatch fixes** — Brain CD3 firmware now routes WiFi
  station scan, probe/monitor flows, set-MAC, disconnect/shutdown, and BLE
  advertise through the M1_RPC wrappers, and exposes the host-side WiFi
  disconnect capability so the related menu actions are available.
## [0.9.2.38] - 2026-08-10

### Fixed

- **ESP32: report a parseable brain-CD3 firmware version to qMonstatek** — the
  native brain CD3 (`m1-esp32-brain`) advertises a bare `fw_name` (`"m1-native"`)
  in its GET_STATUS response that carries no dotted version, so qMonstatek's
  `parseVerNums()` found no `X.Y.Z` in the device-info `esp32_version` and
  declared the ESP "incompatible firmware" even though the M1 Link transport was
  fully working.  The CD3 detection probe now also issues
  `M1_RPC SYS_GET_FW_VERSION` (0x0003) and folds the returned semver into the
  cached firmware-name string (`"m1-native X.Y.Z[ <hash>]"`) via a new pure,
  host-tested helper (`m1_esp32_rpc_format_fw_version()`), mirroring how the C3
  reference firmware reports `"m1_link X.Y.Z <hash>"`.
- **ESP32: fix M1 Link poll budget and pacing for slow brain operations** — the
  full-duplex M1 Link transport gave up after a fixed 8 follow-up polls with no
  inter-poll pacing, and its per-transaction HANDSHAKE wait busy-spun without
  yielding.  Bulk-list operations (WiFi AP scan, station scan, BLE scan) keep the
  brain busy for ~1 s or more before it queues its pipelined RESP, so every such
  feature reliably timed out ("AP scan failed, please try again") even after
  detection succeeded.  The on-target transport now scales its poll budget from
  the caller's timeout, paces each poll on the slave's HANDSHAKE with a scheduler
  yield (avoiding an idle-task/IWDG starvation), and runs `HAL_SPI_Abort`
  self-heal after a failed transaction so a single desynced frame no longer
  wedges every later exchange — mirroring the proven C3 `m1_link` master.
## [0.9.2.37] - 2026-08-09

### Fixed

- **USB/RPC: remaining C3.154 wedge fixes** — `vUsb2SerTask`'s three OUT-endpoint
  rearm sites now use a new `CDC_RearmRx()` that forces the CDC instance on the
  composite device before re-arming, clearing the paused flag only on
  `USBD_OK` (a stale MSC `classId` left over from a prior MSC transfer could
  otherwise arm the wrong endpoint and leave the serial port deaf); RPC USB
  transmit now also skips outright when the IN endpoint is still busy
  (`CDC_Transmit_Busy()`), not just when CDC isn't ready; a host-side USB bus
  reset/disconnect (qMonstatek reconnect without an MCU reboot) now bumps an
  RPC session epoch from the PCD ISR (`m1_rpc_usb_session_reset_from_isr()`) —
  the receive parser and `rpc_task` drop stale old-session parser state, a
  stale deferred command (NACKed so the host fails fast instead of hanging),
  and any open partial file write, while never dropping work that legitimately
  arrives in the new session; `HAL_PCD_ResetCallback` also restores
  `m1_USB_CDC_ready`/`m1_USB_MSC_ready` from `-1` so a reset without an
  intervening RESUME doesn't permanently wedge RPC TX.
## [0.9.2.36] - 2026-08-09

## [0.9.2.35] - 2026-08-09

### Added

- **Games: Flappy Bird, Coin Flip, Rock Paper Scissors** — three new
  built-in games added to the Games menu, ported from bedge117/M1 ("C3"):
  Flappy Bird (OK/UP to flap, pipe collision + best-score tracking), Coin
  Flip (animated spin with running heads/tails stats), Rock Paper Scissors
  (LEFT/RIGHT to choose, OK to play against the CPU, score tracking).
- **NFC: Amiibo master-key re-signing** — when loading a raw NTAG215 (.bin) amiibo
  dump, if a user-supplied `key_retail.bin` is present on the SD card, the data
  and tag HMACs are regenerated for the dump's own UID so it validates on a
  real console even if the source dump's HMACs didn't match its UID. Falls
  back to serving the dump as-is when no key file is found. Ported from
  bedge117/M1 ("C3") after license/provenance review.
## [0.9.2.34] - 2026-08-09

## [0.9.2.33] - 2026-08-08

### Fixed

- **ESP32 brain: WiFi/BLE/STA scan and Zigbee sniff "AP scan failed" fixed** — the
  M1_RPC response buffer was hardcoded to 256 bytes, but the brain firmware
  returns bulk scan/sniff lists (up to ~1.8 KB) as a single response. Any real
  scan with more than a handful of results overflowed the buffer and failed
  with "AP scan failed. Please try again." Response buffers for
  `m1_esp32_rpc_wifi_scan()`, `m1_esp32_rpc_sta_scan_results()`,
  `m1_esp32_rpc_ble_scan_results()`, `m1_esp32_rpc_zb_sniff_get()`, and the
  BLE scan path in `m1_bt.c` are now heap-allocated large enough to hold the
  firmware's largest documented bulk response.
- **ESP-NOW brain: peer list and message reception undersized response buffer fixed** —
  auditing all other brain-based ESP32 RPC calls after the WiFi/BLE scan
  buffer overflow fix turned up the same defect in the ESP-NOW HAL
  (`m1_espnow_hal.c`): every `M1_RPC_NOW_*` call hardcoded the response
  reception capacity to `SPI_BUF_SIZE` (64 bytes) inside `espnow_rpc_cmd()`,
  ignoring the caller's actual buffer size, and truncated the returned
  length to a `uint8_t`. `M1_RPC_NOW_PEERS_GET` can report up to 16 peers
  (up to 497 bytes) and `M1_RPC_NOW_RECV_GET` up to a 240-byte message (249
  bytes total) — both silently truncated well before parsing, dropping
  peers from the discovery list and corrupting/losing received messages.
  `espnow_rpc_cmd()` now takes an explicit response-capacity/length pair,
  `m1_espnow_poll_peers()` / `m1_espnow_recv_msg()` size their buffers to
  the protocol's documented worst case, and the peer/message decoders were
  extracted into a pure, host-testable `espnow_rpc_parse.c` module.
## [0.9.2.32] - 2026-08-08

### Fixed

- **RPC: fixed corrupted CRC-16 table in the qMonstatek USB/WiFi protocol** — the
  M1 RPC frame CRC-16 table (`m1_csrc/m1_rpc.c`) had 46 wrong entries versus
  the standard CRC-16/CCITT-FALSE table. This caused qMonstatek to detect the
  device as "Legacy FW — Compatibility Mode" and made larger multi-byte RPC
  payloads (WiFi scan/AP records, connect parameters) fail CRC validation far
  more often than short commands, explaining persistent WiFi feature failures.
## [0.9.2.31] - 2026-08-08

### Fixed

- **ESP32 brain CD3: fix WiFi AP scan decode desync** — `m1_esp32_rpc_wifi_scan()`
  read the M1_RPC `WIFI_SCAN` response's AP count as a single byte and started
  parsing entries at offset 1, but the brain firmware (`m1-esp32-brain`)
  encodes the count as 2 little-endian bytes (matching `STA_SCAN_RESULTS`).
  This shifted every scan entry by one byte, corrupting BSSID/RSSI/channel/
  SSID for every result and causing "AP Scan failed please try again", "No
  APs found" (2.4G Survey), and (by extension, since they build on the AP
  list) "No Stations Found" / "No Targets Found" against the native brain CD3
  firmware. Fixed to read the 2-byte count and parse entries from offset 2.
## [0.9.2.30] - 2026-08-08

## [0.9.2.29] - 2026-08-08

### Added

- **ESP32 CD3 M1_RPC compatibility layer** — added a reusable host-side M1_RPC
  client (`m1_esp32_rpc.c/.h`) so WiFi / BLE / 802.15.4 features can drive the
  native "brain" CD3 firmware (bedge117/m1-esp32-brain), which speaks the
  binary M1_RPC protocol instead of AT text commands. Provides the canonical
  opcode map, payload structs, a NAK/status-aware `m1_esp32_rpc_call()`, and an
  `esp32_firmware_transport()` selector that routes each detected firmware to
  the right encoder. ESP-NOW is refactored onto the shared client as its first
  consumer. The legacy CD3-AT firmware continues to use the AT path unchanged.
- **ESP32 brain-CD3 per-feature M1_RPC layer** — WiFi / BLE / 802.15.4 features can
  now drive the native "brain" CD3 firmware (bedge117/m1-esp32-brain), not just
  ESP-NOW. Adds `m1_esp32_rpc_features.c/.h` on top of the M1_RPC client: the
  authoritative feature → opcode map (`esp32_feature_rpc_opcode()`) plus a typed
  action wrapper per feature action (`m1_esp32_rpc_wifi_scan()`,
  `m1_esp32_rpc_deauth_start()`, `m1_esp32_rpc_ble_hid_key()`,
  `m1_esp32_rpc_zb_sniff_get()`, and the `*_start` / `*_stop` triggers) that
  builds the canonical payload, dispatches over SPI-HD, and decodes the reply.
  The 802.15.4 Zigbee/Thread sniffer and flood (`m1_802154.c`) now branch on
  `m1_esp32_active_transport()` and use these calls on brain CD3 while keeping
  the AT `+ZIGSNIFF` / `+ZIGFLOOD` text path for every other build (incl. legacy
  CD3-AT). The layer is transport-injectable and fully host-tested
  (`tests/test_esp32_rpc_features.c`).
## [0.9.2.28] - 2026-08-03

### Changed

- **WiFi: menu cleanup Phase 1** — Renamed the top-level `Networks` item to
  `Scan & Connect` (C3-style primary entry) and promoted **Wardrive** to its own
  top-level WiFi sub-menu, relocating AP Wardrive / Station Wardrive out of
  Recon. First phase of the WiFi UX restructuring plan
  (`documentation/wifi_cleanup_plan.md`).
- **WiFi: menu cleanup Phase 2** — Merged the `Sniffers` menu into **Recon**
  (passive captures now sit alongside the other recon tools with C3-style
  names), moved the AP/SSID list-management actions into the **Wardrive**
  sub-menu, surfaced `Status`/`Disconnect` in a slimmed **General**, and added a
  capability-gated **802.15.4 Flood** entry. Second phase of the WiFi UX
  restructuring plan (`documentation/wifi_cleanup_plan.md`).
- **WiFi: menu cleanup Phase 3** — Added the selected-network **Target** context:
  pressing OK on a network in **Scan & Connect** now opens a per-network menu
  that separates the **Connect** action (joins the network → Connected menu)
  from the SSID-scoped **Target** actions (per-AP Deauth, Handshake/EAPOL
  capture, Beacon clone, PMKID) plus **Cycle AP** to iterate the known BSSIDs of
  a single SSID. The Target actions are only reachable once a network is
  selected, so each action's precondition is satisfied by construction. Third
  phase of the WiFi UX restructuring plan (`documentation/wifi_cleanup_plan.md`).
- # WiFi cleanup — Phase 4: attack consolidation & multi-target flow
- Collapsed Karma/Karma+Portal into a single **Karma** menu entry with an
  inline "Serve portal? [Yes] [No]" prompt (`wifi_attack_karma_with_portal()`).
  Attacks menu now has 8 items (was 9).
  - Added pure-logic `wifi_multi_target_build()` helper to build a flat AP target
  list from the selected entries of any `wifi_ap_t[]` array (no HAL/RTOS deps;
  seeds from both live scan results and loaded saved lists).
  - Added post-deauth chaining prompt to single-target deauth: after the attack
  completes the user is offered `[Handshake] [Evil Portal] [Done]` to chain
  immediately into EAPOL capture or Evil Portal (plan §3.8).
  - Tests: `test_wifi_multi_target.c` (11 pure-logic cases) and
  `test_wifi_ux_restructure.c` extended to 31 source assertions.
- # WiFi cleanup — Phase 5: WiFi Hotspot (deferred / optional)
- Added a capability-gated **WiFi Hotspot** entry to the **General** menu
  (`WifiSceneGeneralHotspot`), backed by a new `M1_ESP32_CAP_WIFI_HOTSPOT` bit
  and `ESP32_FEATURE_WIFI_HOTSPOT` classifier entry. No shipped AT, SiN360 or
  CD3 firmware self-reports this capability yet, so the entry shows the
  standard "Feature not supported" screen until a firmware advertises it
  (plan §3.9).
  - Implemented `wifi_general_hotspot()`: raw ESP-AT SoftAP path
  (`AT+CWMODE=2` + `AT+CWSAP`) that prompts for SSID/password and offers a
  Stop/Keep choice that restores STA mode (`AT+CWMODE=1`) on exit.
  - Tests: `test_esp32_feature_map.c` extended with the new mapping (24
  features) and `test_wifi_ux_restructure.c` extended with the General-menu
  entry, capability-gate and declaration assertions (34 source assertions).
## [0.9.2.27] - 2026-08-03

### Fixed

- **Firmware Update: default ESP32 source pointed at retired repo** — the
  device's built-in "esp32" download source list defaulted to
  `bedge117/esp32-at-monstatek-m1`, which bedge117 has retired in favor of the
  native SPI "Brain" firmware (`bedge117/m1-esp32-brain`). Hapax already
  speaks that firmware's M1_RPC binary SPI protocol (see `m1_esp32_caps.h`),
  so the retired-repo default meant selecting it from the device menu would
  fetch an ESP32 image that is no longer compatible with current C3/Brain or
  genuine stock builds. The default and the auto-appended `esp32` category
  block (`m1_csrc/m1_fw_source.c`) now point to `bedge117/m1-esp32-brain`'s
  `factory_m1-esp32-brain.bin` asset (matches the existing 0x0 factory-flash
  default), keeping Hapax devices aligned with bedge117's actively maintained
  ESP32 coprocessor firmware.
## [0.9.2.26] - 2026-08-02

### Added

- **Sub-GHz: Protocol Filter (ignore protocol groups on capture)** — a
  Momentum-style category ignore filter.  A new **Ignore** entry in the Sub-GHz
  **Config** screen opens a short list of protocol *groups* — **Weather**,
  **TPMS**, **Vehicles**, **Gates**, **Sensors**, **Pagers** — each with an
  On / Ignored toggle (OK or LEFT/RIGHT flips the selection).  Every protocol
  belonging to an ignored group is skipped by all Sub-GHz reading features —
  Read (live capture), Read Raw, Decode Raw, Playlist decode, and the Hapax RF
  Rosetta **Signal ID** / **Smart ID** decode stage — via the shared
  `subghz_ignore_is_ignored()` gate.  Group membership is data-driven from the
  registry (Weather/TPMS from protocol `type`, the rest from a name-keyed
  table).  The ignored-group set is persisted to the settings file as a compact
  hex bitmask (`subghz_ignore=`) and is host-tested
  (`tests/test_subghz_protocol_ignore.c`, plus new skip cases in
  `tests/test_subghz_decode_try_fn.c`).
## [0.9.2.25] - 2026-07-25

### Changed

- **CI: Release notes now come from changelog fragments** — the "What's Changed"
  section of the GitHub release page is now rendered from the assembled
  `.changelog/*.md` fragments instead of GitHub's PR-label-based
  auto-generated notes, which previously collapsed everything into a single
  "Other Changes" bullet. A "Full Changelog" compare link is still included.

### Fixed

- **ESP32: detect CD3 native firmware over the correct SPI-HD transport** — the
  CD3 brain firmware (`bedge117/m1-esp32-brain`) was misdetected as
  `Unknown (fallback)`, disabling every ESP32 feature.  CD3 speaks M1_RPC over
  the same half-duplex `spi_slave_hd` transport as the AT firmware, but the
  capability probe used the full-duplex `m1_esp32_send_cmd_raw()` (which a
  `spi_slave_hd` slave cannot answer) and the legacy receive path truncated
  binary M1_RPC frames at the first `0x00` byte (`strcpy`).  The probe now
  routes M1_RPC PING/GET_STATUS through a new binary-safe `spi_AT_send_recv_bin()`
  over the SPI-HD transport, after the `AT+CMD?` text probe (so a working AT
  firmware is never sent a binary frame).  The receive copy is now length-based
  (`esp32_spi_bin_copy()` in `esp32_spi_bin.h`, host-tested by
  `tests/test_esp32_spi_bin.c`).
- **ESP32 "feature not supported" screen wording** — the capability-gate screen
  shown when a feature is unavailable read the broken-English "Flash compatible
  ESP32 firmware".  It now reads "Flash a compatible ESP32 firmware".  The body
  lines are exposed as macros (`M1_ESP32_UNSUPPORTED_LINE_*`) so the wording is
  covered by host-side unit tests.
- **WiFi: fix broken-English scan-failure screen** — the WiFi access-point scan
  screen shown when no APs are found previously read "Scan AP" / "Failed. Let
  retry!".  It now reads "AP scan failed." / "Please try again.".  The wording
  is exposed as macros (`M1_WIFI_SCAN_FAIL_LINE_*` in `wifi_scan_fail_msg.h`) and
  covered by host-side unit tests.
## [0.9.2.24] - 2026-07-24

### Added

- **WiFi: ESP-NOW peer link** — New CD3-only (`M1_ESP32_CAP_ESPNOW`) peer-to-peer
  link between two M1 devices over ESP-NOW, exposed as "Peer Link" in the WiFi
  menu. Pure-logic protocol modules (host-tested, zero HAL deps):
  `m1_csrc/espnow_peer_session.c/h` (discovery & pairing state machine),
  `m1_csrc/espnow_file_transfer.c/h` (streaming-to-SD with stop-and-wait ARQ + CRC32),
  and `m1_csrc/espnow_tictactoe.c/h` (board validation, win detection, move
  application). UI scenes cover peer scan/pairing, file-transfer progress, and
  a full tic-tac-toe board. HAL integration (`m1_csrc/m1_espnow_hal.c/h`) uses the CD3
  `M1_RPC` transport (`M1_RPC_NOW_START`/`M1_RPC_NOW_STOP`/`M1_RPC_NOW_ANNOUNCE`/
  `M1_RPC_NOW_PEERS_GET`/`M1_RPC_NOW_SEND`/`M1_RPC_NOW_RECV_GET`).

## [0.9.2.23] - 2026-07-24

### Changed

- **Bad-USB: faster typing** — Removed redundant fixed per-key/per-character
  delays in DuckyScript typing; timing is now gated solely by the existing
  HID report poll-complete wait, delivering ~4x faster typing while still
  guaranteeing every key-down/key-up edge is sent in order. Cherry-picked
  from bedge117/M1 (C3).
## [0.9.2.22] - 2026-07-24

### Changed

- **Documentation: disambiguate CD3 vs CD3-AT ESP32 firmware, correct CD3 OTA/PMKID status** —
  bedge117 has authored two separate, non-interoperable ESP32-C6 coprocessor
  firmwares that were previously conflated in our docs under "C3"/"bedge117".
  These are now clearly named: **CD3-AT** (`bedge117/esp32-at-monstatek-m1`,
  AT-command based; also covers the neddy299/dagnazty/hapaxx11 forks of it)
  and **CD3** (`bedge117/m1-esp32-brain`, native ESP-IDF binary `M1_RPC`
  protocol). Also corrected the documented status of CD3's PMKID capture and
  ESP32 OTA self-update capabilities: verified against public source that both
  are reserved-but-unimplemented `M1_RPC` message IDs (no dispatch case,
  NAK `ERR_UNSUPPORTED`) in shipped CD3 releases — not working features as
  previously implied. WPA handshake capture is dispatched and functional but
  not yet included in CD3's self-reported capability bitmap. Updated
  `README.md`, `documentation/esp32_firmware.md`,
  `m1_csrc/m1_esp32_caps.h`/`.c` comments, and the `esp32-coprocessor` /
  `forks-tracker` skills accordingly. No functional/code changes.
## [0.9.2.21] - 2026-07-24

### Fixed

- **UI/UX: Button bar consistency audit** — Fixed numerous button bar hints
  across scene and legacy modules that pointed at the wrong physical button
  (e.g. "Back"/"Stop" labels shown in the LEFT slot when only the hardware
  BACK button dismissed the screen, or "OK"-triggered actions like
  Send/Save/Write/Clone shown in the RIGHT slot instead of the CENTER slot).
  Extracted the generic 3-column button bar renderer into a shared
  `m1_button_bar.c`/`.h` module so non-Sub-GHz modules no longer depend on
  the Sub-GHz-specific wrapper.
## [0.9.2.20] - 2026-07-23

### Added

- **Sub-GHz: scrolling "sending" wave animation on the Transmitter screen** — The
  generic key-file Transmitter scene now shows a continuously scrolling
  sine-wave animation while a signal is transmitting, replacing the static
  "..." dot cycle. Ported from Momentum's Read RAW scrolling-sine idea
  (`Sub_Ghz/subghz_tx_wave_anim.c`), driven off the existing display tick with
  no extra thread or blocking loop.
## [0.9.2.19] - 2026-07-23

### Fixed

- **Sub-GHz: static-code "Send" no longer hangs on the Sending overlay** — Sending
  a captured static-code signal (e.g. a Princeton remote) from the Receiver-Info
  detail view sat frozen on the "Sending…" screen for ~20 s and only ever emitted
  a single frame.  The completion wait polled `subghz_decenc_ctl.ntx_raw_repeat`,
  a counter that is only decremented by the file-based replay engine and never by
  this direct-buffer path, so it always ran its full safety timeout.  The send now
  emits the intended repeats (1 + `SUBGHZ_TX_RAW_REPLAY_REPEAT_DEFAULT`) and waits
  on the real per-burst DMA transfer-complete (bounded by a per-burst safety cap),
  finishing as soon as the frames are on the air.  The burst-count and per-burst
  wait policy is extracted into host-tested pure logic (`Sub_Ghz/subghz_static_tx.c`).
## [0.9.2.18] - 2026-07-22

### Fixed

- **ESP32 capability detection: "Unknown" firmware / missing T-800 caps on first navigation** — `m1_esp32_caps_init()` used to permanently skip the `AT+CMD?` probe whenever the ESP32 AT task was not already running, instead of starting it (as `wifi_do_scan()` already does).  Capability-gated scenes (`DELEGATE_FEATURE` in `m1_wifi_scene_menu.c` and similar) only start the SPI transport before checking a capability, not the AT task, so navigating directly to a gated feature (e.g. WiFi -> 802.15.4 -> Zigbee Scan) as the first ESP32 interaction left detection stuck at "Unknown" with no capability bits set.  `wifi_pmkid_at()` had the same issue in a different form: it checked the `M1_ESP32_CAP_BEACON` T-800 gate before bringing up the ESP32 at all, so a fresh navigation to Attacks -> PMKID Grab reported "Requires T-800" even with genuine dag T-800 firmware flashed.  Fixed by starting the AT task inside `m1_esp32_caps_init()` when needed, and by reordering `wifi_pmkid_at()` to initialize the ESP32/AT task before its capability gate.
## [0.9.2.17] - 2026-07-22

### Added

- **ESP32: CD3 firmware support (bedge117/m1-esp32-brain)** — Map capability
  bits 18–20 for the new CD3 native binary-RPC firmware: `M1_ESP32_CAP_PMKID`
  (dedicated PMKID capture), `M1_ESP32_CAP_HANDSHAKE` (WPA handshake/EAPOL
  capture with pcap), and `M1_ESP32_CAP_OTA` (ESP32 OTA self-update).  Add
  `M1_ESP32_CAP_PROFILE_CD3` conservative fallback profile.  Detect CD3
  automatically via M1_RPC PING (magic `0x4D31`) as probe 3 in
  `m1_esp32_caps_init()`, before the AT+CMD? fallback.  Add `esp32_firmware_is_cd3()`
  classifier and `ESP32_FEATURE_PMKID/HANDSHAKE/OTA` feature-map entries.
  Pure-logic M1_RPC frame helpers (CRC16, build/parse) are in
  `m1_esp32_caps.h`; host-tested (94 tests pass).
## [0.9.2.16] - 2026-07-22

### Changed

- **Sub-GHz Analyzer: Smart ID is now prioritized as the lead analyzer tool** — Reordered the Analyzer sub-menu so **Smart ID** (Hapax pre-scan + RF Rosetta flow) appears first, with **Signal ID removed** and raw analysis tools retained. This keeps Freq Scanner available for quick RF reconnaissance while clearly prioritizing Smart ID as the Hapax differentiator.
## [0.9.2.15] - 2026-07-21

### Added

- **ESP32-C6 idle auto power-off** — The ESP32-C6 coprocessor is now automatically
  powered off after 60 s of inactivity to save battery. Previously the enable line
  was left asserted after any WiFi/BT/802.15.4 feature exited (`m1_esp32_deinit()`
  tears down the SPI transport but does not drop `ESP32_EN`), so the coprocessor
  kept drawing current indefinitely. A new host-tested pure-logic idle-timeout
  state machine (`m1_csrc/esp32_idle.c/h`) drives `m1_esp32_idle_poll()`, called
  from `system_periodic_task()` (skipped during firmware update). Re-entry into any
  ESP32 feature transparently re-enables and re-boots the C6 through the normal
  init path. Ported from the idle-power-off behaviour in dagnazty/M1_T-1000 v0.1.5.

### Changed

- **Docs: clarify the Sub-GHz Momentum-parity "deferred work" section** — the
  `subghz-protocols` skill section (renamed "Remaining Sub-GHz Momentum-Parity
  Work") now lists only the two items still genuinely open (Phoenix V2 counter
  editing and the per-protocol Info-screen renderers) and drops the historical
  "promoted to SUPPORTED" / excluded-widget-candidate prose that had become
  confusing.
- **Docs: correct outdated ESP32 AT-firmware capability list** — the
  `esp32-coprocessor` skill no longer claims deauth and evil portal are
  unsupported "AT implementations pending"; the neddy299 / dag AT forks provide
  deauth (and dag adds beacon spam, karma, evil portal, probe flood, and
  PMKID/handshake capture), all already wired via M1's AT dispatch.
## [0.9.2.14] - 2026-07-20

### Added

- **RF Rosetta: ESP32-C6 2.4 GHz fingerprint backend (CAPS-gated)** — Extended the
  sensor-agnostic RF Rosetta identification pipeline (Signal ID) to the ESP32-C6
  2.4 GHz domains. New pure-logic backend `Sub_Ghz/rf_fingerprint_24.c/h` turns a
  coprocessor scan observation (radio channel + RSSI) into an `rf_fingerprint_t`
  for BLE advertising, 2.4 GHz WiFi, and IEEE 802.15.4 (Zigbee/Thread), with
  channel→frequency helpers for each. Because the three families share band and
  modulation family, `rf_match_24()` names a detection deterministically from its
  sensor domain (via the new `rf_protocol_db_find_2400()` resolver) instead of
  relying on band+modulation scoring. The runtime CAPS gate lives in
  `m1_csrc/m1_rf_fingerprint_24.c` (`m1_rf24_require_sensor()` /
  `m1_rf24_sensor_available()`), mapping each sensor onto its
  `M1_ESP32_CAP_BLE_SCAN` / `M1_ESP32_CAP_WIFI_SCAN` / `M1_ESP32_CAP_802154` bit so
  the feature fails closed on firmware that lacks the capability. Covered by
  `tests/test_rf_fingerprint_24.c` (13 host tests).
- **Sub-GHz: passive signal identification (RF Rosetta)** — A new sensor-agnostic
  identification core fingerprints a captured signal by its physical
  characteristics (frequency band, modulation family, timing element,
  repetition count) and scores it against a protocol-signature database with
  security metadata (fixed / rolling / encrypted + plain-English notes). When a
  Read Raw capture matches no known protocol, the Decode Results screen now
  shows a best-guess category, confidence, and security posture instead of a
  bare "No protocols decoded", falling back to the modulation hint when no
  identity is confident. The database also covers the 2.4 GHz domains
  (BLE / WiFi / 802.15.4) for future cross-sensor use. Inspired by RF Rosetta.
- **Sub-GHz: Signal Identifier scene (RF Rosetta)** — Added a new "Signal ID"
  entry to the Sub-GHz menu that sweeps a curated list of common ISM
  frequencies with the SI4463 radio and, whenever it catches activity above an
  adjustable RSSI threshold, samples a short RSSI burst to classify the
  modulation family (OOK vs FSK), builds a sensor-agnostic fingerprint, and —
  only when that fingerprint is discriminating enough to name a protocol —
  scores it against the protocol database. Matches accumulate into a live,
  confidence-ranked report the user reads on-screen (name + confidence, with
  scroll, clear, and threshold controls); frequencies with activity that
  cannot be identified are still surfaced as "active, unidentified" rather than
  a misleading guess. All decision logic lives in pure, host-tested modules
  (`rf_scan_plan`, `rf_ook_fsk`, plus the existing fingerprint/match/sweep
  core); the SI4463 delegate is a thin wrapper reusing the proven Freq Scanner
  receive path, so the scoring engine and protocol database are untouched. The
  OOK-vs-FSK-from-RSSI step is a heuristic and reports modest confidence.
  Inspired by RF Rosetta.
- **Sub-GHz: sweep-report aggregator for the Signal Identifier (RF Rosetta)** —
  Added the pure-logic core that turns a stream of per-detection
  identification results into a live, deduplicated, confidence-ranked report:
  identical protocols seen on the same band merge (raising confidence, keeping
  the strongest RSSI and its frequency), the list stays sorted best-first, and
  a bounded set of slots evicts only the weakest entry when a more confident
  signal arrives. This is the host-tested foundation the forthcoming Signal
  Identifier sweep scene will feed and render; it plugs into the existing
  fingerprint/match engine without touching the scoring or protocol database.
  Inspired by RF Rosetta.
- **Sub-GHz: modulation suggestion from waveform** — When a captured Read Raw
  signal cannot be matched to a known protocol, the Decode Results screen now
  hints whether the waveform looks like OOK/AM or FSK/FM (with a confidence
  level) so you know which modulation to retry the capture with. Inspired by
  RF Rosetta (#616).

### Changed

- **Sub-GHz: analyzer tools consolidated into an "Analyzer" sub-menu** — The five
-  passive RF-analysis tools (Frequency Analyzer, Spectrum Analyzer, RSSI Meter,
-  Freq Scanner, and Signal ID) are now grouped under a single **Analyzer** entry in
-  the top-level Sub-GHz menu instead of occupying five separate top-level slots.
-  This shortens the Sub-GHz menu from 15 to 11 items and groups the observe-only
+ **Sub-GHz: analyzer tools consolidated into an "Analyzer" sub-menu** — RF-analysis
+  tools (Frequency Analyzer, Spectrum Analyzer, RSSI Meter, Freq Scanner, and
+  Signal ID) are now grouped under a single **Analyzer** entry in the top-level
+  Sub-GHz menu.
+  This shortens the Sub-GHz menu from 14 to 10 items and groups the observe-only
  (`m1_csrc/m1_subghz_scene_analyzer_menu.c`); the individual analyzer scenes are
  unchanged and simply reachable one level deeper. The `subghz-protocols` skill
  menu invariant was updated in the same change.
- **Documentation: Agent instruction restructure** — split the monolithic
  `CLAUDE.md` (~2,500 lines) into a slim always-loaded core plus modular,
  on-demand skills under `.github/skills/` (subghz-protocols, flipper-import,
  esp32-coprocessor, ui-scene-architecture, firmware-testing, hardware-state-mgmt,
  memory-heap, vendored-deps, docs-changelog, forks-tracker). Added a Skill Index
  routing table to `CLAUDE.md`, `AGENTS.md` and `.github/copilot-instructions.md`
  entrypoints, and `documentation/agent/versioning.md`. No functional firmware change.
- **Sub-GHz: Proto Pirate moved under Analyzer** — the Proto Pirate rolling-code
  toolkit is now the 6th item of the **Analyzer** sub-menu instead of a
  top-level entry, trimming the top-level Sub-GHz menu from 14 to 10 items.
## [0.9.2.13] - 2026-07-03

### Fixed

- **WiFi/Bluetooth: comprehensive ESP32 capability-gating audit for dag T-800 firmware** — Following
  the Station Scan "start failed" fix, audited every remaining ESP32-dependent scene delegate for
  proper capability gating. Added `DELEGATE_FEATURE` gating (matching the existing Bad-BT/BLE-HID
  pattern) to: WiFi Sniffers (All/Beacon/Probe/Deauth/EAPOL/Pwnagotchi/SAE), MAC Track, Signal
  Monitor (`ESP32_FEATURE_PKTMON`); 802.15.4 Zigbee/Thread scan (`ESP32_FEATURE_802154`); Net Scan
  Ping/ARP/SSH/Telnet/Port (`ESP32_FEATURE_NETSCAN`); Bluetooth BLE Scan, BLE Advertise
  (`ESP32_FEATURE_BLE_SCAN`/`ESP32_FEATURE_BLE_ADV`); and BLE Sniffers Analyzer/Generic/Flipper/
  AirTag (`ESP32_FEATURE_BLE_SCAN`). Features that already implement a dual AT/binary-SPI dispatch
  path (deauth, beacon, karma, evil portal, probe flood, AP clone, rickroll, PMKID grab, Networks/
  Survey/Wardrive AP scan, all BLE Spam variants) and pure local placeholder stubs (AirTag Monitor,
  BLE Wardrive, BLE Detectors, AirTag Spoof, BT Config) were confirmed correct and left unchanged.
- **WiFi: Station Scan / Station Wardrive "Start failed" on dag T-800 firmware** — Station Scan
  and Station Wardrive called the binary-SPI-only `CMD_STA_SCAN_START` command with no ESP32
  capability check. dag T-800 AT firmware never sets `M1_ESP32_CAP_STA_SCAN` (it implements
  neither the SiN360 binary command nor neddy299's `AT+STASCAN`), so the scan silently failed to
  start. Both delegates now use the capability-gated `DELEGATE_FEATURE` wrapper and show the
  standard "not supported" screen instead of failing silently.
## [0.9.2.12] - 2026-07-03

### Changed

- **Bluetooth: BLE Spam AT command support** — BLE Spam now works with dag
  T-800 ESP32 firmware via `AT+M1BLESPAM=<mode>` commands. Added unified
  "BLE Spam" mode picker (All/Apple/Google/Microsoft) as the primary entry
  in the BLE Spam menu. Individual spam types (Sour Apple, SwiftPair, etc.)
  auto-detect AT vs binary SPI firmware and dispatch accordingly. SiN360
  binary SPI compatibility fully retained.
## [0.9.2.11] - 2026-07-03

### Fixed

- **WiFi: Connected menus and attack fixes** — Fix deauth target selection
  showing "Connect" instead of "Deauth"; add AT command fallback paths for
  deauth, probe flood, beacon spam, evil portal, karma, AP clone, and rickroll
  (dag T-800 firmware); remove redundant "Connected" item from General menu;
  add "Scan" button on connected AP detail view for quick net scan access;
  fix m1_message_box_choice to use rounded-corner buttons (DrawRBox) matching
  Hapax UI standards; fix text overflow in disconnect prompt and message box
  title lines; fix misleading "Join WiFi first" error in net scan when using
  non-SiN360 firmware
## [0.9.2.10] - 2026-07-01

### Added

- **Infrared: optional external IR transmitter (HX-53)** — a new
  **Settings → LCD and Notifications → External IR** toggle routes IR transmit to
  an external HX-53 module on the expansion header (DAT on PA9 = TIM1_CH2 38 kHz
  carrier, VCC on the +5_EXT 5 V rail) instead of the onboard emitter. Receive and
  Learn still use the onboard receiver. Off by default. Because PA9/PA10 are the
  USART1 debug-console pins, the `M1_EXT_IR_FREE_UART1` build option frees PA9 for
  IR (UART debug console disabled; USB-CDC/qMonstatek RPC unaffected). Pressing OK
  on the toggle runs a TX self-test (solid carrier + TIM1 register readout).

### Fixed

- **Infrared: Learn New Remote now saves again** — fixed a decoder bug where
  `irmp_get_data()` never reported a completed frame for stop-bit protocols
  (NEC and most TV remotes), so "Learn New Remote" stayed on *Reading...* and
  pressing OK exited without saving. The end-of-frame completion was gated on a
  stop-bit flag that the edge-based sampler set but never cleared (the original
  interrupt-driven IRMP re-entered to clear it; the M1 port does not). Captured
  signals now decode and save.
## [0.9.2.9] - 2026-06-29

### Changed

- **WiFi: Navigate to Connected menu after successful connect** — When connecting
  to a WiFi network (from Networks scan, Saved Networks, or General → Join WiFi),
  the device now automatically navigates to the Connected menu (Status / Net Scan /
  Disconnect) instead of showing a dismissible "Connected!" message and returning
  to the previous screen.
- **WiFi: Connection-dependent features moved to Connected menu** — Net Scan,
  Status, and Disconnect are now grouped in a dedicated "Connected" sub-menu
  (General → Connected) that requires an active WiFi connection to enter.
  Net Scan removed from the top-level WiFi menu.
- **WiFi: UX restructuring** — Renamed "Scan & Connect" to "Networks" for
  clarity. Sniffers, Attacks, and Recon sub-menus now prompt to disconnect
  if WiFi is connected (these features require monitor mode). Net Scan
  sub-menu now requires an active WiFi connection before showing tools.
## [0.9.2.8] - 2026-06-29

### Changed

- **WiFi: menu reorganization** — root menu reduced from 16 to 7 items.
  Recon tools (Station Scan, 2.4G Survey, MAC Track, Wardrive, Station
  Wardrive, Signal Monitor) grouped under new "Recon" sub-menu; Zigbee/Thread
  grouped under new "802.15.4" sub-menu; Saved Networks/Status/Disconnect
  moved into General sub-menu.

### Fixed

- **Wi-Fi: ESP32 compatibility strengthening** — Fixed AP list always showing
  last item instead of first after scan; AP list now sorted by signal strength
  (RSSI descending); Connect button dynamically shows "Disconnect" when already
  connected; saved Wi-Fi credentials auto-fill on reconnect; NTP time sync
  implemented for AT-command ESP32 firmware (dag/bedge117).
- Build: add `wifi_ntp_parse.c` to the firmware CMake target so WiFi NTP sync links successfully in CI and release builds.
## [0.9.2.7] - 2026-06-28

### Fixed

- Host tests: build `test_mfkey32` with optimization under ASan/UBSan so the
  MFKey32 recovery test stays within the existing GitHub Actions timeout on
  slower runners.
- **Sub-GHz Read Raw: waveform now progresses at Momentum-equivalent rate** — The
  RSSI spectrogram cursor was advancing on every ISR edge event (thousands/sec
  during active recording), filling the 100-slot history buffer in milliseconds
  and making the waveform appear frozen despite samples being captured. The cursor
  now advances at ~100 ms/step matching Momentum's tick rate, so the waveform
  fills over ~10 s exactly as on Flipper Zero.
## [0.9.2.6] - 2026-06-28

### Fixed

- **WiFi: fix "Scan AP Failed" with dag T-800 firmware** — `AT+CWMODE=1` (Station mode)
  is now sent before `AT+CWLAP` in both the AP scan and PMKID Grab paths.  dag T-800
  may boot with WiFi disabled or in AP mode, causing `AT+CWLAP` to return `ERROR`.
  Also calls `esp32_queue_reset_locked()` to clear stale AT exchange data before scanning
  under the SPI-AT request semaphore.
  Mirrors the pattern established by `wifi_ap_scan_list()` in `esp_app_main.c`.
## [0.9.2.5] - 2026-06-27

### Fixed

- **Sub-GHz Read Raw: re-apply #526 FreeRTOS-heap behaviour to the record path** —
  the SD write buffer (`m1_sdm_memory_init`) and the Read Raw capture reserve probe
  now allocate directly from the FreeRTOS heap-4 pool via `pvPortMalloc`/`vPortFree`
  instead of routing through `malloc_critical`, which wrapped a scheduler-suspending
  allocator inside a critical section — an anti-pattern the FreeRTOS V11 upgrade
  (#589) made riskier.  The "Record failed" screen now distinguishes an SD/FatFs
  fault ("SD card error") from a write-buffer heap shortage ("SD mem error") so the
  cause is visible on-device.  Added a mandatory post-RTOS-update Heap-Redirect
  Component Checklist to CLAUDE.md so future updates cannot silently override the
  #526 heap redirect (closes #610).
## [0.9.2.4] - 2026-06-27

### Fixed

- **CI: Hapax releases now visible in qMonstatek** — removed the automatic pre-release flag
  for versions with MAJOR < 1. The GitHub `/releases/latest` API silently skips pre-releases,
  which caused qMonstatek to show "No release candidates found" for `hapaxx11/M1`. Releases
  are now published as full releases; the manual `prerelease` workflow input can still be used
  to mark a release as pre-release when explicitly needed.
- **WiFi: Saved Networks compatibility layer** — Saved Networks, Status, and
  Disconnect now work on all ESP32 firmware variants (SiN360 binary SPI and
  AT-based: dag T-800, bedge117).  Previously these screens were gated on
  `ESP32_FEATURE_WIFI_JOIN` (AT-firmware only), so SiN360 users saw "Not
  Supported" even though their credentials were already stored on the SD card.
  `wifi_connect_from_saved()` now dispatches to `AT+CWJAP` on AT firmware and
  `CMD_WIFI_JOIN` on SiN360, mirroring the Scan & Connect path.
  `wifi_disconnect()` likewise dispatches to `AT+CWQAP` or `CMD_WIFI_DISCONNECT`.
  Credentials remain stored in `0:/System/wifi_creds.bin` (AES-256-CBC
  encrypted) and are portable across all firmware variants.
## [0.9.2.3] - 2026-06-27

### Fixed

- **WiFi: Scan & Connect now works with dag T-800 AT firmware** — `wifi_scan_ap()` now starts
  the SPI-AT task before probing firmware capabilities, allowing dag firmware to be correctly
  identified. Scan uses `AT+CWLAP` and connect uses `AT+CWJAP` on AT firmware; SiN360 binary-SPI
  path (`CMD_WIFI_SCAN_START/NEXT`, `CMD_WIFI_JOIN`) is unchanged.
## [0.9.2.2] - 2026-06-27

### Added

- **Games: 2048 puzzle game** — classic sliding-tile puzzle imported from dag firmware;
  D-pad to slide tiles, OK to restart, BACK to exit; session best score tracked.
- **NFC: on-device MFKey32 key recovery** — after capturing two reader authentication nonces via Detect Reader, the M1 now recovers the MIFARE Classic sector key entirely on-device using a memory-bounded Crapto-1 solver (~110 KB transient heap arena, freed after recovery). Shows a "Cracking N/16" progress screen with BACK to cancel. On success, saves the recovered key to `/NFC/keys_<UID>.txt` (labelled) and `/NFC/keys_<UID>.dic` (Proxmark-compatible dictionary). Ported from noproto/FlipperMfkey (GPLv3).
- **RFID: reset-cause diagnostics with .noinit breadcrumbs** — `m1_diag.c/h` stores the T5577 write phase (START/WRITE_BIT/DONE) and MCU reset cause (BOR/IWDG/SFT/POR/PIN) in a `.noinit` RAM region that survives brownout/watchdog resets. A new "RFID Diagnostics" screen in RFID → Utilities shows the last reset cause and the write phase that was active when the reset occurred, enabling silent-reset debugging without a serial adapter. Ported from da-pingwing (GPLv3).

### Changed

- **Flash savings (~59 KB)** — switched the FatFs OEM code page from 932
  (Japanese Shift-JIS) to 437 (US), dropping two large Unicode conversion
  tables. ASCII/Latin long filenames are unaffected.

### Fixed

- **LF RFID → Read stuck on "Reading" / no detection** — `lfrfid_read_hw_deinit()`
  could touch TIM3/TIM5 registers while their RCC clocks were gated, raising a
  bus fault → HardFault (which the fault handler spins on, freezing the read
  screen). Now enables those timer clocks defensively before access. Fix
  courtesy of **da-pingwing** (github.com/da-pingwing/M1_T-1000_RFID, GPL-3.0).
- **NFC MFKey32: move working arena from BSS to heap** — the ~110 KB static arrays used during
  MIFARE Classic key recovery are now heap-allocated on entry to `mfkey32v2_recover()` and freed
  on return, eliminating the permanent `.bss` footprint that overflowed the 640 KB RAM limit.
- NFC: fix undefined signed left shifts in `mfkey32.c` by casting bit values to `uint32_t` before shifting, preventing UBSan runtime errors and the Host-side unit test timeout in CI.
- **LF RFID → T5577 write produced a wrong (but valid) clone** — The T5577 bit
  timing was out of spec: a "1" bit's gap-to-gap was 74 field clocks vs the
  64 Tc datasheet maximum, so the chip latched it wrong and the cloned EM4100
  read back as a consistent incorrect value. Retuned to in-spec timing
  (DATA_0=14, DATA_1=46, WRITE_GAP=10 Tc → 24/56 Tc gap-to-gap). Also reworked
  the field gap to actively drive the coil pin low (no DC short / brownout) and
  the write stop to park PB0 LOW. Fix courtesy of **da-pingwing**
  (github.com/da-pingwing/M1_T-1000_RFID, GPL-3.0).
## [0.9.2.1] - 2026-06-21

## [0.9.2.0] - 2026-06-21

### Added

- **WiFi: PMKID Grab via dag T-800 AT path** — new "PMKID Grab" entry in the WiFi Attacks menu
  (WifiSceneAttackPmkidAt). Uses AT+CWLAP to scan visible APs, presents a scrollable one-at-a-time
  selection list, then sends AT+M1PMKID to solicit the PMKID from the chosen AP (dag T-800 firmware
  only). On success, saves to `pmkid/captures.22000` in Hashcat WPA*01 format via the existing
  `pmkid_save_to_sd()` helper. Gated on M1_ESP32_CAP_BEACON (T-800 fingerprint bit).
  Pure-logic AT parsing extracted into `wifi_at_scan.c/h` with 23 Unity tests.
- **WiFi: 2.4G Channel Survey** — new tool in the WiFi top-level menu (between Station Scan and MAC Track). Scans visible APs and displays a per-channel bar chart (channels 1–13), total AP count, busiest channel, recommended (least-congested) channel, and strongest-signal RSSI. Ported from dagnazty/M1_T-1000 and adapted to Hapax's SiN360 binary SPI scan infrastructure.
  **Documentation: dagnazty (dag) ESP32 AT firmware** — added full custom AT command table (AT+M1DEAUTH, AT+M1DEAUTHALL, AT+M1BEACON, AT+M1KARMA, AT+M1PMKID, AT+M1HSCAP, AT+M1EVILTWIN, AT+M1PROBE, AT+M1WIFISTATS, AT+M1MONITOR, AT+HIDKBINIT, AT+HIDKBSEND, AT+ZIGSNIFF) to documentation/esp32_firmware.md. Added dagnazty/M1_T-1000 (STM32 fork) to CLAUDE.md Public Forks Tracker.

### Changed

- **Documentation: Remove completed phase logs and stale backlog artifacts** — CLAUDE.md and ARCHITECTURE.md cleaned up: all completed Phases A–J implementation logs condensed to concise rule summaries; stale "In progress" labels corrected; Phase 9e-2/3/4 (Nice FloR-S, CAME Atomo, Alutech AT-4N counter-edit) updated from DEFERRED to SUPPORTED; Phase 11-2+ unblocked accordingly. ARCHITECTURE.md modularization table simplified.

### Fixed

- **ESP32 firmware detection: CMD_PING probe for SiN360** — Fixed a critical bug
  where SiN360 binary-SPI firmware would be misdetected as "Unknown" firmware.
  The original CMD_GET_STATUS probe expected a 41-byte capability report, but
  the actual SiN360 implementation returns only 5 bytes.  Added Probe 0 that
  tries CMD_PING first: if "PONG" is received, SiN360 is detected and the full
  M1_ESP32_CAP_PROFILE_SIN360 capability profile is applied.  This ensures
  correct identification without requiring changes to the SiN360 firmware itself.
## [0.9.1.60] - 2026-06-13

### Added

- **Sub-GHz: Nord ICE** — added decoder for Nord ICE 33-bit OOK PWM gate/garage remote
  (433.92 MHz; serial + 6-bit button code; replay-capable). Ported from Momentum Firmware
  (2026-03, @xMasterX). Flipper .sub files with `Protocol: Nord ICE` are now recognised.
- Refreshed IR and Sub-GHz signal databases: 12 new IR remote files from Flipper-IRDB (d126fb1b) covering DuraBrand TV, Vizio VX32L, ContinentalEdison CELD55SQLDV24B6, Philips HTL2060, Ultimea Poseidon M20 soundbar, Klarstein Sommwerwind fan, Generic fans, NEC RU-M124 and Sony RM-PJ30 projectors, and BoomTone DJ LED par; Sub-GHz database pinned to UberGuidoZ commit 29117c73 (no new .sub files).

### Changed

- Updated FatFs filesystem library from R0.15 w/patch2 to R0.16, gaining exFAT directory-reading fixes and file-creation timestamp support (FF_FS_CRTIME); all M1-specific files (diskio.c, ffconf.h, ffsystem_baremetal.c) preserved unchanged.
- Updated FreeRTOS kernel from V10.5.1 to V11.3.0; SMP and MPU remain disabled (configNUMBER_OF_CORES=1, configENABLE_MPU=0) so no API call sites are affected; ARM CM33-NTZ port, heap_4, and all headers refreshed; CMSIS_RTOS_V2 abstraction layer preserved unchanged. Requires hardware soak test before production release.
- Updated u8g2 display library to v2.36.19, adding support for 5 new display controllers (SSD1315, SSD1362Z, ST7305, ST7586S-PE24064, UC1698); no API changes affect M1's ST7567 display.

### Fixed

- **u8g2: Restore `U8G2_REF_MAN_PIC` define** — lost during u8g2 v2.36.19 wholesale
  file replacement. Without this M1-specific define, `m1_message_box()` (via
  `u8g2_UserInterfaceMessage()`) enters u8g2's internal GPIO polling loop instead
  of returning to M1's FreeRTOS event handler, causing message boxes to block.
  Added vendored dependency update audit rules to CLAUDE.md to prevent recurrence.
## [0.9.1.59] - 2026-06-09

## [0.9.1.58] - 2026-06-09

### Added

- Added 7 new IR protocol constants from Monstatek v0.8.0.2: `IRMP_NEC8_PROTOCOL` (61), `IRMP_RCA_PROTOCOL` (62), `IRMP_PIONEER_PROTOCOL` (63), `IRMP_SIRCS15_PROTOCOL` (64), `IRMP_SIRCS20_PROTOCOL` (65), `IRMP_RC5X_PROTOCOL` (66), `IRMP_RAW_PROTOCOL` (67). `IRMP_N_PROTOCOLS` updated to 67.
- `irsnd_toggle(uint8_t pulse_toggle)` added to `Infrared/irsnd.c/h`. Toggles the complementary PWM output (CCxNE bit in TIMx_CCER) directly instead of calling HAL start/stop, reducing ISR overhead on each mark/space transition.
- macOS build support: `cmake/gcc-arm-none-eabi.cmake` now auto-detects the ARM toolchain from `/Applications/ArmGNUToolchain/` when `TOOLCHAIN_PATH` is not set. Added `setup_macos.sh` helper to install dependencies via Homebrew.

### Fixed

- SD card "About" screen now displays correct capacity in GB (was dividing KB by 1024 instead of 1024×1024, causing a 32 GB card to display as ~33554432 GB).
- Restored the wait-for-OK-release loop at the start of `system_periodic_task`. After power-on, the task now waits for the OK button to be released before entering the main button-scan loop, preventing the power-on press from triggering a spurious menu action.
## [0.9.1.57] - 2026-06-09

## [0.9.1.56] - 2026-06-09

### Added

- Proto Pirate rolling-code analysis toolkit integrated into Sub-GHz.
  Adds "Proto Pirate" to the Sub-GHz main menu with three tools:
  - **Receiver** — automotive-protocol live capture (reuses existing async Read scene)
  - **Sub Decode** — offline `.sub` file analysis (reuses Saved → Decode Raw flow)
  - **Timing Tuner** — async timing comparator: captures raw OOK pulses from the radio,
  classifies them into short/long classes, and compares avg/min/max against a built-in
  table of 25 automotive/garage protocol timing definitions (KeeLoq, Star Line,
  Princeton, CAME, Nice FLO, Chrysler, Subaru, Honda, Kia, PSA, VAG, and more).
  All updates are driven by 200 ms tick events — no blocking loops.
  Pure-logic timing analysis extracted to `subghz_proto_pirate_timing.c/h`; 23 host tests.
## [0.9.1.55] - 2026-06-09

### Changed

- IR quick-remote no longer forces portrait (Remote Mode) orientation; long-press OK popup menu replaces broken long-press LEFT/RIGHT for Power Scan and Change Device; dashboard "Remote Mode" toggle removed; brute-force error screen uses async key dismiss
## [0.9.1.54] - 2026-06-09

### Changed

- Sub-GHz: ported CAME Atomo LFSR cipher and Alutech AT-4N TEA cipher from upstream Flipper source; both protocols promoted from DEFERRED to SUPPORTED for counter editing; Alutech rainbow table injected at build time via ALUTECH_AT_4N_RAINBOW_TABLE secret
- **Sub-GHz: KeeLoq learning types 4/5 (#551)** — added Magic XOR Type 1
  (Beninca, type 4) and FAAC SLH (type 5) device-key derivation to the KeeLoq
  cipher engine; widened the manufacturer-key parser to accept types 1–5 in
  both compact and RocketGod formats; type 4 is fully replay-capable, type 5
  is parsed but encoder-deferred (seed dependency).  Documented the
  Flipper-extracted file investigation and MC-expansion plan.
- Port the Nice FloR-S cipher from Flipper source and promote Nice FloR-S from DEFERRED to SUPPORTED for counter editing; the 32-byte rainbow table is injected at build time via the NICE_FLOR_S_RAINBOW_TABLE secret (same pattern as KeeLoq key vault), with a NULL stub for public builds.
## [0.9.1.53] - 2026-06-05

### Fixed

- **STM32 firmware update: progress bar now reaches 100%** — Progress is
  initialised with the full image size before flashing begins and is updated
  only after each chunk is successfully written, so the final iteration
  correctly displays 100% instead of stopping at the pre-final state.
## [0.9.1.52] - 2026-06-04

### Changed

- STM32 (Hapax) self firmware-update now shows its progress on a dedicated full-screen view — title, "Do not power off" warning, a centered "Erasing flash..." status during the erase phase, and a clean framed percentage bar — instead of drawing the old "Update progress: NN %" slider strip over the menu. This matches the ESP32 update screen. Progress math extracted to `fw_update_progress_percent()` in `m1_fw_progress.h` with regression tests in `test_fw_progress.c`.
## [0.9.1.51] - 2026-06-04

### Fixed

- **Tests: WiFi draw-message nonblocking check** — Use brace-depth matching to locate the end of `wifi_draw_message()` in the source-level regression test, preventing false passes when the function later contains nested blocks or `#if` sections with a closing brace at column 0.
## [0.9.1.50] - 2026-06-04

### Fixed

- WiFi → General → Join WiFi no longer hangs forever on "Scanning APs..." The transient "Scanning APs..." / "Connecting..." status screens were drawn with the blocking `wifi_show_message()` (which waits for an OK/Back key press) right before the scan/connect ran, so the device sat on the status screen waiting for a key the user did not know to give and the scan never started. These pre-action statuses now use a non-blocking `wifi_draw_message()` so the action runs immediately; the same misuse is fixed in Wardrive, Save APs, Scan & Connect, saved-network connect, and Evil-Portal HTML upload. Terminal/result screens ("No APs found", "Connected", errors) still wait for acknowledgement. Source-level regression tests added in `test_wifi_scan_status_nonblocking.c`.
## [0.9.1.49] - 2026-06-04

### Fixed

- Sub-GHz Read Raw waveform no longer shows a blank spectrogram when signal bursts are followed by a noise-floor drop (RSSI < −90 dBm): the RSSI push logic no longer erases committed bars on below-minimum readings (`trace=false`, `u_rssi=0` is now a no-op on the history buffer). Regression tests added in `test_subghz_rssi_history.c`.
- Menu selection position reset to top when returning from a child scene (e.g. pressing Back after entering a BT/WiFi/NFC/Settings sub-item). The submenu widget rollout (PR #547) unconditionally called `subghz_submenu_model_init()` on every scene re-entry, erasing the user's scroll offset and selected index. The init is now guarded so the model is only initialised on first entry.
## [0.9.1.48] - 2026-06-04

### Changed

- BadUSB DuckyScript executor migrated to `badusb_parser.h`: 46 `KEY_*` defines, `ascii_hid_map_t` typedef, 95-entry `ascii_to_hid[]` table, and 3 static helpers removed from `m1_badusb.c`; `badusb_parse_line()` refactored to `busb_classify_line()` + switch dispatch; `badusb_type_char()` updated to `busb_ascii_to_hid()` + `BUSB_KEY_*`/`BUSB_MOD_*`; 22 source-level regression tests in `test_badusb_migration.c`
- BT and Settings scene-file granularity split: `m1_bt_scene.c` (349-line monolith) split into `m1_bt_scene_{menu,sniff,spam,badbt}.c` + registry-only `.c`; `m1_settings_scene.c` (606-line monolith) split into `m1_settings_scene_{menu,storage,power,fw,esp32}.c` + registry-only `.c`; all 9 new files added to firmware CMakeLists; lifecycle test updated for new file layout
- ESP32 unified capability-probe module: new `esp32_feature_map.c/h` (18-feature enum → required `M1_ESP32_CAP_*` bits + UI label + `esp32_firmware_is_sin360()` classifier); `DELEGATE_CAPPED` replaced by `DELEGATE_FEATURE` in `m1_wifi_scene.c` (3 sites), `m1_bt_scene.c` (5 sites), and `m1_badbt.c`; `m1_esp32_caps_get_bitmap()` added; `nfc_card_info.c` added to firmware CMakeLists (missing since Phase B); 36 host tests
- Phase H: Extract `ir_button_map.c/h` from `m1_ir_quick_remote.c` — pure-logic `ir_map_buttons()` with bidirectional case-insensitive substring matching and NULL-terminated alt fallback lists. Migrate `load_device()` to `ir_cmd_parse()` vtable (mirrors Phase G). Remove `ci_substr`, `try_map_name` duplicates. Fix NEC16 protocol gap in `ir_map_flipper_protocol()`. 23 new host tests; 82/82 pass.
- Phase G: Extract `ir_cmd_parse` + `ir_block_reader_t` vtable from `m1_ir_universal.c` into `ir_signal_record.c/h`, decoupling `parse_ir_signal_block` from FatFS. Add `ir_parse_hex_bytes` and move `ir_universal_cmd_t` to the pure-logic header. 32 new host tests; 81/81 pass.
- Phase I: Extract `flipper_ir_parse_block` from `flipper_ir_read_signal` into a pure-logic vtable-based parser using `ir_block_reader_t`; add `ir_parse_int32_array` to `ir_signal_record.c/h`; reduce `flipper_ir_read_signal` to a thin 5-wrapper FatFS adapter. 30 new host tests (22 `flipper_ir_parse_block` + 8 `ir_parse_int32_array`); 82/82 pass.
- IR signal-record pure-logic extraction: new `ir_signal_record.c/h` module (`ir_map_flipper_protocol`, `ir_is_ir_file`, `ir_path_append`, `ir_path_go_up`, `ir_str_contains_icase`); 5 statics + 13 call sites migrated from `m1_ir_universal.c`; dead `ir_search_impl.c` stub deleted; `test_ir_search.c` migrated to real module; 41 host tests in `test_ir_signal_record.c`
- Phase B: extracted `nfc_card_info.c/h` from `m1_nfc.c` — manufacturer lookup, SAK/ATQA type classifier, UID formatter, UID step; 45 host tests, zero HAL/RTOS deps.
- NFC NDEF parser extracted into `nfc_ndef_parse.c/h` — pure-logic NDEF TLV record parser (URI + Text) with zero HAL/RTOS/FatFS dependencies; `nfc_tool_write_url()` deduped to use `ndef_encode_uri()`; 22 host tests.
- nfc_ntag.c/h extracted (ntag_page_count_from_size, ntag_generate_amiibo_pwd); mfc_parse_key_line added to mfc_layout.c/h; make_uid_text deduped to nfc_uid_fmt in nfc_ctx.c; 21 new tests; 94/94 host tests pass
- NFC Phase B blocker removal: extracted `nfc_file_parse.c/h` (vtable-based body parser), `mfc_layout.c/h` (MFC sector/block layout), `nfc_classify.c/h` (NFC-A family classifier) as pure-logic modules with 68 host tests; unblocked deeper NFC extraction from `nfc_storage.c`, `nfc_poller.c`, and `nfc_ctx.c`.
- Shared submenu-widget rollout: `m1_submenu_event()` added to `m1_submenu.c/h` (auto-syncs `visible_count` internally); all simple-label-list menus in BT, Settings, NFC, and WiFi scene files migrated from raw `sel`/`scroll` byte pairs to `subghz_submenu_model_t` + widget API (10 files, 14 menus); 13 source-level regression tests in `test_submenu_widget_rollout.c`
- WiFi AP record pure-logic extraction: new `wifi_ap_record.c/h` module (binary payload parser, BSSID fmt/parse, MAC check, field sanitize, CSV quote) with 36 host tests; `CLAUDE.md` migration table updated to distinguish scene-wrapped from scene-native/async; firmware-wide Momentum-parity deferred-work section (Phases A–F) added to `CLAUDE.md`; `ARCHITECTURE.md` modularization list updated
- WiFi HAL_Delay elimination (Phase A-6): replaced all 23 `HAL_Delay` calls in
  `m1_wifi.c` with button-responsive alternatives — status screens now use
  `wifi_wait_dismiss()` (Back/OK dismissible), ESP32 reset waits use
  `vTaskDelay(pdMS_TO_TICKS(N))`, and the station-scan countdown is abortable with
  Back. Other RTOS tasks (WDT, battery, LED) are no longer frozen during WiFi
  status displays.
- WiFi Phase A: extract `wifi_mac_utils.c/h` (MAC address helpers), `wifi_file_utils.c/h` (file extension validators), and `wifi_status_msg.c/h` (async-ready timed status message model) from `m1_wifi.c`; 54 new host tests (86 total); 6 static functions removed from monolith.
- Split `m1_wifi_scene.c` (51 scene IDs) into per-group files following the BT/Settings scene split pattern: `m1_wifi_scene_menu.c`, `m1_wifi_scene_sniff.c`, `m1_wifi_scene_attack.c`, `m1_wifi_scene_net.c`, `m1_wifi_scene_general.c`, `m1_wifi_scene_connect.c`; `m1_wifi_scene.c` reduced to registry table + entry point only. Phase D complete ✅.
- Extract `wifi_sta_record.h`, `wifi_selection.c/h`, and `wifi_deauth_cmd.c/h` from `m1_wifi.c` (Phase A A4/A5): `wifi_sta_t` promoted to shared header; AP/STA selection counters and deauth multi-target command builder are now pure-logic modules with zero HAL/RTOS deps; 37 new host tests (88/88 pass).
## [0.9.1.47] - 2026-06-03

## [0.9.1.46] - 2026-06-03

### Changed

- **ESP32 update: progress now shown on a dedicated screen** — the flash progress bar and percentage previously drew on top of the ESP32-update menu, overlaying it. They now render on a cleared, dedicated screen with a title and a "do not power off" hint. The completion dialog (OK to return to the menu) is unchanged.
## [0.9.1.45] - 2026-06-03

## [0.9.1.44] - 2026-06-03

### Fixed

- **ESP32 update: fix HardFault when selecting the firmware image from the SD card** — `setting_esp32_image_file()` used the `pfullpath` / `pfilename_md5` scratch buffers after `storage_browse()` had already entered the file-browser scene, which pops the ESP32-update scene and runs `setting_esp32_exit()` — freeing those buffers. The subsequent `strcpy(pfilename_md5, ...)` then wrote to a NULL pointer and hard-faulted, freezing the device for a few seconds before a watchdog reboot. The buffers are now re-allocated (and validated) after the file browser returns, so the SD-card ESP32 update path no longer crashes.
## [0.9.1.43] - 2026-06-03

### Fixed

- **RGB backlight: fix boot hang / watchdog reboot loop on devices without a debugger attached** — `rgb_bl_send_reset()` produced the SK6805 reset pulse by busy-waiting on the DWT cycle counter (`DWT->CYCCNT`), which only advances while a debug probe is connected. On a standalone device `CYCCNT` stays frozen at 0, so the wait never terminated, hanging the button task on its first iteration. That starved every lower-priority task (UI, logger, and the IWDG-feeder), freezing the display, killing button input, and producing a ~20 s watchdog reboot loop. The reset wait is now bounded with a guard so it always terminates, and `rgb_backlight_update()` returns immediately when no SK6805 backlight is detected so boards without the RGB mod never enter the bit-bang path.
## [0.9.1.42] - 2026-05-31

### Changed

- Sub-GHz Read Raw scenes now use the smaller NokiaSmallPlain font for the status bar and RSSI label, matching Momentum style and eliminating text overlap during recording. Waveform graph fills more densely. Decode results filter out single-hit false-positive protocols, keeping only confirmed (repeated) matches. Send from decode detail now transmits inline without pushing a separate Transmitter scene. Save from decode navigates directly to the file browser. Decode detail view shows serial number and button ID when available.
## [0.9.1.41] - 2026-05-29

## [0.9.1.40] - 2026-05-29

### Fixed

- Fixed firmware/ESP32 update completion screen being unresponsive: the OK button had no effect because `op_mode` was still `FIRMWARE_UPDATE` when `m1_message_box` was called, causing the button task to suppress all queue events. `op_mode` is now restored and the queue flushed before showing the result message box.
## [0.9.1.39] - 2026-05-29

### Fixed

- ESP32 firmware flashing: guard status reset in `setting_esp32_init()` so a validated image survives scene re-entry; add "Image loaded!" confirmation and per-error messages in `setting_esp32_image_file()`; show success/failure/low-battery/not-ready message boxes in `setting_esp32_firmware_update()` instead of silently returning.
- **Firmware Update: fix flashing from SD card** — `firmware_update_init()` no
  longer resets `fw_update_status` when a validated image is already loaded,
  so "Firmware update" now proceeds with the selected file instead of silently
  doing nothing. Added confirmation message after successful image validation
  and "No firmware loaded" feedback when starting without a file.
## [0.9.1.38] - 2026-05-29

### Fixed

- Sub-GHz Decode Results: pressing Send now transmits immediately without an intermediate Transmit confirmation screen; the Send button now shows the OK icon.
## [0.9.1.37] - 2026-05-28

### Fixed

- Fix "No protocols decoded" regression when decoding a RAW file from the waveform viewer (More → Decode). The `resume_from_child` flag set by ReadRaw leaked through MoreRAW into DecodeRaw, causing the decode engine to be skipped on first entry.
## [0.9.1.36] - 2026-05-28

### Changed

- **Sub-GHz: decode scene styling and actions parity with Momentum** —
  Decode results list views (Read Raw → More → Decode and Saved → file →
  Decode) now use the standard menu styling: `m1_menu_font()` /
  `m1_menu_item_h()` / `M1_MENU_TEXT_W` highlight, scrollbar, and
  user-configurable text size.  Detail view adds Send (OK) and Save (DOWN)
  actions so decoded signals from RAW captures can be transmitted or saved
  as .sub/.sgh key files.  TE display prefers the protocol-specified value
  over the observed average for consistency with Momentum.
## [0.9.1.35] - 2026-05-27

## [0.9.1.34] - 2026-05-27

### Added

- ELF loader now enforces a 96 KB cumulative allocation budget per app load,
  preventing oversized or malformed `.m1app` files from exhausting the shared
  FreeRTOS heap. The budget leaves sufficient headroom for ESP32/STM32 firmware
  flashing and other system operations. Loads that exceed the budget return
  `ELF_ERR_BUDGET` and display "App too large" to the user.

### Changed

- **Heap: Momentum-style global malloc→FreeRTOS redirect** — All libc heap
  calls (`malloc`/`free`/`calloc`/`realloc` and newlib reentrant `_r` variants)
  are now transparently routed to the FreeRTOS heap-4 allocator via linker
  `--wrap` flags (`Core/Src/memmgr.c`). Added `pvPortRealloc` to heap_4.
  The newlib `_sbrk` heap (`Core/Src/sysmem.c`) is removed from the build.
  Explicit `pvPortMalloc`/`vPortFree` call-site conversions are no longer
  required — plain `malloc()`/`free()` now uses the FreeRTOS heap everywhere.
## [0.9.1.33] - 2026-05-26

### Changed

- **Sub-GHz: move remaining malloc sites to FreeRTOS heap** — Converted all
  newlib `malloc`/`free` allocations in `m1_sub_ghz.c`, `subghz_keeloq_encoder.c`,
  and `subghz_keeloq_mfkeys.c` to `pvPortMalloc`/`vPortFree` (FreeRTOS heap),
  matching the pattern established in PR #521 for the ring/raw-samples buffers.
  Prevents newlib heap exhaustion on the live-decode replay, Flipper-to-tmp
  converter, raw-save formatter, and KeeLoq encoder/keystore paths.
## [0.9.1.32] - 2026-05-26

### Fixed

- **Sub-GHz Saved: fixed "Send failed / Memory error" when emulating any .sub file** —
  After the SiN360 binary-SPI integration enlarged firmware BSS, the newlib heap
  became too small to reliably satisfy the Emulate path's back-buffer (up to
  128 KB) and SD scratch-buffer (4 KB) allocations, even immediately after a
  reboot. `sub_ghz_replay_start_async()` returned 5 → Transmitter rendered
  "Memory error", TIM1+DMA was never armed, the M1 LED never blinked and
  Flipper detected nothing on air. Mirrors the v0.9.1.14 fix applied to
  `sub_ghz_ring_buffers_init()` for Read Raw — `sub_ghz_raw_samples_init()` /
  `sub_ghz_raw_samples_deinit()` now allocate from the FreeRTOS heap
  (`pvPortMalloc` / `vPortFree`, ≥180 KB free) instead of the newlib heap.
  Affects both the legacy blocking replay (`sub_ghz_replay_datafile`) and the
  async Read Raw send path that share the same back buffer.
## [0.9.1.31] - 2026-05-26

### Added

- **Sub-GHz: button-cycling capability lookup** — new pure-logic
  `subghz_button_caps` module maps a protocol name to its
  `(supports_cycling, button_count)` tuple. Covers KeeLoq (incl.
  Jarolift and Star Line), Nice FloR-S (16 codes), CAME Atomo/TWEE,
  Alutech AT-4N, KingGates Stylo4k, DITEC_GOL4, Scher-Khan, and Toyota.
  Phase 4a scaffold — wired into the firmware build but not yet
  consumed by the Transmitter scene.
- **Sub-GHz: Transmitter button cycling actually mutates the transmitted
  key (Phase 4c)** — pressing LEFT/RIGHT on the Transmitter scene's
  READY screen for a rolling-code remote now re-encodes the OOK PWM
  waveform with the selected button index, instead of only updating
  the on-screen "Btn X/Y" indicator.  Supported on KeeLoq, Jarolift,
  and Star Line (the protocols whose button is a plain-bit field that
  the M1 encoder path honours).  For other protocols listed in the
  button-cycling capability table (Nice FloR-S, CAME Atomo/TWEE,
  Alutech AT-4N, KingGates Stylo4k, DITEC GOL4, Scher-Khan, Toyota)
  the cycling UI is suppressed at scene entry until per-protocol
  re-encoders land in a follow-up phase — preventing a misleading
  indicator that has no effect on the transmitted signal.  New
  pure-logic `subghz_button_override` module + 16-test host suite
  under ASan+UBSan; wiring is gated by a per-prepare override slot
  that the Flipper-format converter latches and clears for each
  TX_START.
- **Sub-GHz Create-from-scratch — static-OOK catalog (Phase 8b-1, pure logic)** —
  extended `Sub_Ghz/subghz_create_proto.c/h` with the 12 static-OOK families
  served today by the legacy "Add Manually" delegate: Princeton 433/315, Nice
  FLO 12/24-bit, CAME 12/24-bit + CAME 868, Linear 300, GateTX 433, DoorHan
  315/433, and Holtek HT12X.  Catalog count grew from 5 to 17 entries.  Each
  new entry advertises `SUBGHZ_CREATE_FIELD_KEY` only (matching the Add
  Manually UX of "pick a protocol, enter a hex key").  The `proto_name`
  field carries the canonical registry name — fixing two latent bugs in the
  legacy strchr-based name stripping (`Nice FLO 12b` → "Nice" and
  `Gate TX 433` → "Gate") that today rely on the encoder's strstr() fallback.
  Phase 8b-2 will scaffold the SetType scene that consumes this catalog;
  Phase 8b-4 will retire the blocking `sub_ghz_add_manually()` delegate.
- Host-only change — no firmware behavioural change yet.  35 host tests under
  ASan+UBSan (up from 18) cover the extended catalog shape, per-protocol
  metadata regression for all 12 new entries, key-range truncation for the
  narrowest catalog entry (Linear 10-bit), unique-label invariant, and the
  "freq sits in a supported ISM band" invariant.  All 69 host tests pass.
- **Sub-GHz Create-from-scratch — SetType picker scene (Phase 8b-2)** —
  New `SubGhzSceneSetType` scaffolds the Momentum-style protocol picker for
  the "Create from scratch" flow.  Backed by the Phase 8a/8b-1
  `subghz_create_proto_*` catalog (17 entries: 5 rolling-code remotes + 12
  static-OOK families), it uses the standard `subghz_submenu_model` +
  `m1_submenu_draw` widget so the list automatically follows the user's
  Text-Size preference and shows the scrollbar pattern.  Selection persists
  across pushes/pops via the Phase 2 per-scene state slot.  On OK the
  picked id is stored in a new `SubGhzApp::create_proto_id` field and the
  scene pops back to its parent; Phase 8b-3 will swap the pop for a push
  of the SetKey hex-entry scene, and Phase 8b-4 will retire the legacy
  `sub_ghz_add_manually()` blocking delegate.  Host-only — no callers yet
  push the scene, so this is firmware behaviourally inert until Phase 8b-4.
- **Sub-GHz: Create-from-scratch KeeLoq field editors** — Adds four new
  scenes (`SubGhzSceneSetSerial` / `SubGhzSceneSetButton` /
  `SubGhzSceneSetCounter` / `SubGhzSceneSetMfKey`) backing the upcoming
  KeeLoq-family entry flow.  The three numeric editors reuse the
  host-tested hex-digit editor and are sized via the Phase 8c-1 catalog's
  `serial_bits` / `button_bits` / `counter_bits`.  The manufacturer picker
  lists every entry in the currently-loaded `keeloq_mfcodes` table (or
  the built-in flash vault) so users can select the master key whose
  cipher will be used to encrypt the assembled hop word.  A new
  `keeloq_mfkeys_get_at()` accessor allows ordered iteration of the
  in-memory table.  No user-visible behaviour change yet — the scenes
  are registered but not yet linked into a flow; the next phase will
  chain SetType → SetSerial → SetButton → SetCounter → SetMfKey →
  Transmitter for the three KeeLoq-family protocols.
- **Sub-GHz Phase 9e-1 — Counter-edit capability probe** — new pure-logic
  accessor `subghz_signal_fields_counter_edit_status(protocol, *out_reason)`
  classifies a protocol's counter-edit support as SUPPORTED (KeeLoq family),
  DEFERRED with a documented blocker (Nice FloR-S, CAME Atomo, Alutech AT-4N,
  Phoenix V2), or UNSUPPORTED.  The Saved → Signal Settings entry is now
  offered for the four deferred protocols and displays the specific blocker
  (e.g. "Nice FloR-S: HCS perm. table req.") so users can distinguish a
  roadmap protocol from a wholly unsupported one.  KeeLoq-family editing
  (Button / Counter / CounterMode) is unchanged.  7 new host tests; 72 host
  tests passing under ASan+UBSan.
- **Sub-GHz: KeeLoq family in the Create-from-scratch catalog (Phase 8c-1)** —
  Extended the pure-logic protocol catalog in `Sub_Ghz/subghz_create_proto.c/h`
  from 17 to 20 entries by adding KeeLoq 433, Star Line 433, and Jarolift 433.
  Unlike the existing entries which expose a single opaque hex key, these
  KeeLoq-cipher counter-mode protocols advertise discrete `FIELD_SERIAL`,
  `FIELD_BUTTON`, `FIELD_COUNTER`, and `FIELD_MFKEY` flags — the foundation
  for the per-field editor scenes coming in Phase 8c-2/3.  Adds new
  `serial_bits` / `button_bits` / `counter_bits` metadata so the upcoming
  editor cursors and the encoder assembler can size and mask user-entered
  values correctly.  Host-tested only — no firmware behavioural change yet.
- **Sub-GHz: create-from-scratch protocol catalog (Phase 8a)** — new
  `Sub_Ghz/subghz_create_proto.c/h` pure-logic module exposes the protocol
  catalog and per-protocol editable-field bitmask (FIELD_KEY / FIELD_SERIAL /
  FIELD_BUTTON / FIELD_COUNTER / FIELD_MFKEY) that the upcoming Type Picker
  and per-field editor scenes will consume.  No user-visible change yet.
- Sub-GHz: `subghz_endless_tx` TX repeat / endless-hold policy state machine —
  models SINGLE-mode N-burst transmissions and ENDLESS-mode hold-OK
  continuous TX with graceful N-repeat finalisation on release.  Pure-logic
  foundation for the upcoming Transmitter scene (Phase 3b).  Phase 3a of the
  Momentum parity migration; 19 host tests under ASan+UBSan covering every
  legal transition, abort paths, debounce edge cases, and realistic
  KeeLoq / remote burst sequences.
- **Sub-GHz: Receiver history Remove Duplicates / Delete Old Signals toggles** —
  two new rows in Sub-GHz → Config control how the receiver's signal history
  ring behaves.  `Remove Dups` (default ON) keeps the existing Flipper-parity
  merge-on-duplicate behaviour; turning it OFF makes every decode produce a
  new history row.  `Delete Old` (default ON) keeps the existing
  oldest-eviction policy when the 50-entry ring fills up; turning it OFF
  preserves the oldest captures and drops new arrivals instead.  Both
  settings persist across reboot via `settings.cfg`
  (`subghz_remove_duplicates`, `subghz_delete_old_signals`).
- **Sub-GHz: KeeLoq counter decode / encode pure-logic helpers** — new
  `subghz_signal_fields_keeloq_counter_decode()` /
  `subghz_signal_fields_keeloq_counter_encode()` in
  `Sub_Ghz/subghz_signal_fields.{c,h}` provide a named, host-testable API
  for reading and substituting the 16-bit rolling counter inside a KeeLoq
  encrypted HOP word.  Foundation for the upcoming SignalSettings
  per-file counter editor (Phase 9c-2 / 9c-3).  6 new host tests cover
  round-trip, low-16-plaintext-bit preservation under substitution, and
  equivalence with `keeloq_increment_hop()` for the counter+1 case
  (82 host tests total, all passing under ASan+UBSan).
- **Sub-GHz: `CounterMode:` `.sub` field parser + writer (Phase 9d-2)** — Flipper
  Key files may now carry an optional `CounterMode:` line (`Increment` or
  `Static`) that selects the KeeLoq-family replay policy.  Files that omit the
  field, carry `Increment`, or carry an unknown value all load as INCREMENT, so
  every existing `.sub` file replays unchanged.  A new
  `flipper_subghz_save_key_full()` helper writes both `Manufacture:` and
  `CounterMode:` and elides the line when the value is the default Increment to
  keep Phase 9b/9c saved files byte-identical.  The Phase 9b
  `flipper_subghz_save_key_with_manufacture()` API is preserved and now
  delegates to the new helper.  Wiring the toggle to the SignalSettings UI and
  the replay path lands in Phase 9d-3.
- **Sub-GHz: KeeLoq CounterMode toggle in SignalSettings + replay-path wiring (Phase 9d-3)** —
  The `CounterMode:` field added in Phase 9d-2 is now editable and honoured at
  transmit time.  The SignalSettings scene gains a third selectable row,
  `CntMode: Increment / Static`, which is always reachable on supported
  KeeLoq-family files (toggling does not require the manufacturer key to be
  resolvable, unlike the Counter editor).  OK on this row flips the value in
  place and persists the change via `flipper_subghz_save_key_full()`,
  preserving `Manufacture:` and the other fields.  The Phase 9b Button writer
  and Phase 9c-3 Counter writer were switched to the same `save_key_full()`
  helper so that editing Button or Counter on a Static file no longer silently
  resets the mode back to Increment.  The KeeLoq replay path in `m1_sub_ghz.c`
  now parses the `CounterMode:` field directly from the `.sub` stream and
  forwards it to `KeeLoqEncParams::static_counter`, so Static-mode `.sub`
  files re-emit the captured encrypted hop word verbatim instead of running
  the decrypt → counter+1 → re-encrypt path.  Two new host tests cover the
  load → save round-trip preservation for both modes (69 total in
  `test_flipper_subghz`).
- **Sub-GHz: KeeLoq Create-from-scratch from Add Manually** — Picking KeeLoq, Star Line, or Jarolift in Sub-GHz → Add Manually now opens the Serial → Button → Counter → Manufacturer editor flow.  The final picker assembles a 64-bit Flipper-format key (Normal/Simple learning derivation + KeeLoq cipher hop encrypt), writes a temp `.sub` with the `Manufacture:` field set, and pushes the Transmitter scene with auto-start so the signal fires immediately.  Subsequent presses route through the existing KeeLoq counter-mode replay path so each transmission carries an incremented rolling counter.
- **Sub-GHz: KeeLoq Static counter mode (Phase 9d-1)** — `keeloq_encode_replay()`
  now accepts a `static_counter` parameter that, when set, re-emits the captured
  encrypted hop word verbatim instead of incrementing the 16-bit rolling counter.
  Pure-logic foundation only; the existing replay path continues to default to
  Increment mode.  A user-facing toggle to select Increment vs Static per `.sub`
  file lands in Phase 9d-3.
- Sub-GHz: per-scene 32-bit state slots — scenes can now stash UI state
  (cursor index, sub-mode, last-selected target) in a typed per-scene slot
  via `subghz_scene_set_state()` / `subghz_scene_get_state()` instead of
  file-scope statics.  Phase 2 of the Momentum parity migration; the menu
  scene is migrated as the first user.  Pure-logic module with 12 host
  tests under ASan+UBSan.
- **Sub-GHz: polymorphic Info-screen renderer (Phase 11-1 foundation)** —
  added a `SubGhzGetStringFn get_string` function-pointer slot to
  `SubGhzProtocolDef`, allowing each protocol to render its own
  human-readable "Signal Info" text instead of every consumer
  hard-coding a generic "Proto / Key / Bits / TE" layout.  Installed
  the first concrete renderer (`subghz_signal_format_keeloq_info`) on
  the KeeLoq, Star Line, and Jarolift entries — these files now show
  decomposed Serial / Button / EncHop fields on the Saved Info screen.
  All other parsed protocols fall through to the existing generic
  layout unchanged.  No firmware-functional behaviour change for any
  non-KeeLoq-family file.
- **Sub-GHz: Scene-manager API wire-up (Phase 3b-2a)** — exposes the Phase 10
  polish primitives to scene code.  Adds `subghz_scene_search_and_pop_to`
  (deep navigation back to a known parent), `subghz_scene_send_custom_event` /
  `subghz_scene_custom_payload` (32-bit payload routing), and
  `subghz_scene_set_tick_period` (per-scene wall-clock tick cadence) to the
  `m1_subghz_scene.h/c` API.  Two new event ids — `SubGhzEventTick` and
  `SubGhzEventCustom` — let scenes drive animation and route typed inter-scene
  messages.  The scene-manager main loop now polls at the minimum of the
  active RX/hopper cadence and the current scene's tick period, dispatching
  `SubGhzEventTick` on schedule using the wrap-safe pure-logic helper.  All
  scene transitions reset the tick cadence so a child scene cannot inherit
  its parent's rate.  Foundation for the upcoming Transmitter scene
  (Phase 3b-2b) — no behaviour change for existing scenes.
- **Sub-GHz: scene-manager polish primitives (Phase 10)** — host-testable
  pure-logic foundation for the upcoming Transmitter scene.  Adds
  `subghz_scene_stack_find()` and `subghz_scene_stack_pop_to_depth()`
  (the search-and-pop-to primitive), `subghz_scene_tick_due()` (wrap-safe
  periodic-tick scheduler for animation cadence), and the
  `subghz_scene_custom_payload_t` typedef that will back custom events
  carrying a 32-bit payload word.  19 new unit tests under ASan + UBSan.
- **Sub-GHz: SetKey hex-entry scene (Phase 8b-3)** — adds the
  `SubGhzSceneSetKey` hex-digit editor scene pushed by the SetType
  picker after the user picks a protocol. Renders a hex-digit editor
  sized to the picked protocol's bit width, lets the user build a
  64-bit key with UP/DOWN cycling a single digit and LEFT/RIGHT moving
  the cursor, then writes a temp `.sub` and pushes the Transmitter
  scene to fire the signal. Hex-digit editing logic extracted into a
  new host-tested pure-logic module `Sub_Ghz/subghz_hex_editor.c/h`
  (17 host tests under ASan+UBSan) so the same backing model can drive
  the upcoming KeeLoq SetSerial / SetButton / SetCounter editor scenes.
- Sub-GHz: pure-logic `subghz_signal_fields` module that extracts and
  reassembles {serial, button, encrypted-hop} fields from the 64-bit
  Flipper SubGhz Key File representation for KeeLoq, Star Line, and
  Jarolift remotes.  Foundation for the upcoming SignalSettings scene
  (per-file counter / button editing).  20 new host tests cover known
  layouts for both KeeLoq/Jarolift and Star Line, round-trip
  invariants, a cross-check against the Phase 8c-3
  `subghz_keeloq_create_key()` flow, bad-argument paths, and
  over-range field masking; all pass under ASan+UBSan.
- **Sub-GHz: SignalSettings live counter display** — The Saved → Settings
  scene now decrypts and displays the live 16-bit rolling counter for
  KeeLoq-family `.sub` files (KeeLoq / Star Line / Jarolift), replacing
  the prior `(9c)` placeholder.  Counter resolution uses the file's
  `Manufacture:` line + the loaded manufacturer-key table; files using
  Secure learning, missing a `Manufacture:` line, or whose manufacturer
  is absent from the keystore display `Counter: key?` so the gating
  cause is visible at a glance.  Cross-scene accessors
  `subghz_signal_settings_has_counter()` / `_get_counter()` are exposed
  for the upcoming editable-counter editor.
- **Sub-GHz: editable rolling counter for KeeLoq-family `.sub` files** —
  the per-file Signal Settings scene now sports a UP/DOWN selection
  cursor; OK on the Counter row opens a 16-bit hex editor seeded with the
  decoded counter and, on save, re-encrypts the HOP word with the
  resolved manufacturer key (preserving the lower 16 plaintext bits) and
  writes the file back with its `Manufacture:` line intact.  The Counter
  row is only reachable when the manufacturer key is present in the
  keystore and the learning mode is Normal or Simple; otherwise the
  existing `key?` placeholder is shown and the cursor cannot move to it.
- **Sub-GHz: Signal Settings scene (read-only scaffold)** — Saved → Settings
  now opens a read-only per-file display showing the Serial, Button, and
  encrypted HOP word for KeeLoq / Star Line / Jarolift `.sub` files.
  Foundation for upcoming per-file button and counter editing.
- **Sub-GHz: pure-logic `subghz_submenu_model` widget foundation** —
  Adds a 4-byte hardware-independent model for scrollable list scenes
  (item_count / selected / scroll_offset / visible_count) with wrap-around
  navigation, scroll-window anchoring, and empty/zero-visible safety.
  First step toward consolidating the hand-rolled list code in every
  Sub-GHz menu scene onto a shared widget.  25 host tests under ASan+UBSan
  pin every invariant.
- **Sub-GHz: Phase 7b firmware submenu rendering shim** — `m1_submenu_draw(model, title, labels)` adapts the Phase 7a `subghz_submenu_model` pure-logic widget onto the existing Hapax font-aware menu renderer. Thin wrapper around `m1_scene_draw_menu()` with null-pointer guards; lays the groundwork for Phase 7c+ scene migrations (Menu, SavedMenu, MoreRAW, Config, Saved file browser, Add Manually picker, Bind Wizard protocol picker).
- **Sub-GHz Transmitter scene: button-cycling capability plumbing (Phase 4b)** —
  the Transmitter scene now queries `subghz_button_caps_for_protocol()` on entry
  using the protocol name supplied by the caller (`SubGhzApp::tx_protocol_name`)
  and surfaces an on-screen "Btn X/Y" indicator with LEFT/RIGHT cycle hints for
  rolling-code protocols that M1 can re-encode (KeeLoq family, Nice FloR-S, CAME
  Atomo/TWEE, Alutech AT-4N, KingGates Stylo4k, DITEC GOL4, Scher-Khan, Toyota).
  The Saved scene and Bind Wizard populate the protocol name from the loaded
  signal so cycling is enabled there; Playlist and Remote leave it empty since
  their UX is automated playback / one-shot fire.  Key re-encoding for the
  selected button still lands in Phase 4c — for now LEFT/RIGHT only updates the
  visible button index.
- **Sub-GHz: Transmitter scene controller (Phase 3b-1)** — pure-logic state
  machine that drives the upcoming Transmitter scene.  Sits one layer above
  the Phase 3a `subghz_endless_tx` engine; owns the READY / TX / EXITING
  phase and translates scene events (OK press/release, TX burst complete,
  BACK, teardown-done, LEFT/RIGHT) into scene actions (TX start, next burst,
  teardown, exit, button cycle).  Hardware-independent; 21 host tests under
  ASan+UBSan.  Foundation for migrating Saved/Playlist/Remote/BindWizard off
  blocking replay wrappers in Phase 3b-2.
- **Sub-GHz: Transmitter scene scaffold** — new `SubGhzSceneTransmitter`
  implements controller-driven async-TX state machine for key/PACKET/Flipper
  files, with animated dots, burst counter, and clean prepare/start error
  recovery.  Phase 3b-2b-i — no callers migrated yet; Saved/Playlist/Remote/
  BindWizard continue to use the legacy blocking replay wrappers.
- **Sub-GHz: TX/RX lifecycle state machine (Phase 1 of Momentum parity work)** —
  introduce `subghz_txrx_state` as a pure-logic, host-tested state machine that
  models the SI4463 radio lifecycle (OFF / IDLE / RX_PASSIVE / RX_ACTIVE /
  TX_BLOCK / TX_ASYNC) and enforces legal transitions.  Foundation for
  subsequent phases that migrate scenes onto a centralised radio wrapper.

### Changed

- **Sub-GHz: retire legacy `sub_ghz_add_manually()` blocking delegate (Phase 8b-4)** —
  The "Add Manually" entry in the Sub-GHz menu now routes directly to the
  scene-native `SubGhzSceneSetType` protocol picker (Phase 8b-2), which pushes
  `SubGhzSceneSetKey` (Phase 8b-3) for hex-key entry and `SubGhzSceneTransmitter`
  (Phase 3b) for one-press fire.  The legacy event-loop function
  `sub_ghz_add_manually()` and its supporting helpers
  (`sub_ghz_add_manually_transmit`, `sub_ghz_add_manually_draw_list`,
  `sub_ghz_add_manually_draw_key_entry`) plus the hard-coded
  `subghz_add_manually_list[11]` table are removed from `m1_csrc/m1_sub_ghz.c`.
  The thin scene wrapper `m1_csrc/m1_subghz_scene_add_manually.c` and the
  `SubGhzSceneAddManually` enum value are also removed.  The protocol catalog
  now lives in `Sub_Ghz/subghz_create_proto.c` (host-tested) and is the single
  source of truth for "create from scratch" protocols going forward.  No
  user-visible behaviour change beyond the new picker UX; all 70 host tests
  still pass.
- **Sub-GHz Playlist: async transmitter scene push** — Playlist playback no
  longer runs a synchronous TX loop on the main task.  Each file in the
  playlist now pushes the async-driven `SubGhzSceneTransmitter`; pop-back
  is detected via `resume_from_child` to advance to the next file (on
  natural TX completion) or stop (on user abort).  Removes the
  `vTaskDelay`-based inter-signal pacing that violated the
  async/non-blocking RTOS rule; per-entry delays from the .txt playlist
  remain parsed but are no longer applied — re-adding them via the scene
  tick scheduler is a follow-up.
- **Sub-GHz Bind New Remote: async TX via Transmitter scene** — The wizard's
  TX steps now push `SubGhzSceneTransmitter` instead of calling the blocking
  `sub_ghz_replay_flipper_file()` wrapper directly.  This unifies radio
  lifecycle ownership with the Saved (PACKET), Playlist, and Remote scenes:
  the Transmitter owns init/exit and reports completion via
  `tx_completed_naturally`, so the wizard's `scene_on_enter` resume-from-child
  path advances to the next step on success or stays on the current TX step
  (allowing retry) on a user abort.  No behavioural change for users — same
  1-press fire UX via `tx_autostart`.
- **Sub-GHz: Bind New Remote protocol picker migrated to reusable submenu widget** —
  the wizard's protocol-picker list (CAME Atomo / Nice FloR-S / Alutech AT-4N /
  DITEC GOL4 / KingGates Stylo4k) now renders via the Phase 7a/7b
  `subghz_submenu_model` + `m1_submenu_draw` widget instead of its hand-rolled
  scroll/selection math.  The picker is now consistent with the Sub-GHz top-level
  Menu, Read-Raw MoreRAW, and Saved-file action menus, and honours
  **Settings → LCD & Notifications → Text Size** identically — at Large text size
  the five protocols render at the same 13 px row height as every other scene
  menu.  Local `bw_proto_sel` / `bw_proto_scroll` are replaced by
  `s_proto_model.selected` / `scroll_offset`; `set_visible_count(M1_MENU_VIS(5))`
  is called on every `scene_on_event` and `draw` so a text-size change picked up
  while a child scene (Transmitter, etc.) was on top resyncs correctly when
  control returns to the picker.  No behavioural change to the wizard steps or
  binding flow.  All 68 host tests pass.
- **Sub-GHz: Menu scene migrated to reusable submenu widget** — The top-level
  Sub-GHz menu now delegates scroll/selection math to the pure-logic
  `subghz_submenu_model` and rendering to the `m1_submenu_draw` shim,
  replacing ~85 lines of hand-rolled wrap-around math and custom u8g2 draw.
  No visual change.  First scene migration in the Phase 7c rollout.
- **Sub-GHz: MoreRAW scene migrated to the `m1_submenu` widget** —
  Phase 7c-2 of the Momentum-parity refactor.  The Read-Raw "More"
  submenu (Decode / Rename / Delete) now uses the reusable
  `subghz_submenu_model` + `m1_submenu_draw` widget for scroll /
  selection math and rendering.  The scene's ad-hoc `50 / N` row-height
  divider is replaced with the standard font-aware list renderer, so
  the menu now honours **Settings → LCD & Notifications → Text Size**
  consistently with every other scene menu.  No behavioural change
  to the actions themselves.
- **Sub-GHz: Phase 9e-2..5 deferral rationale corrected** — the
  `PHASE_CHECKLIST.md` entries for Nice FloR-S, CAME Atomo, Alutech
  AT-4N, and Phoenix V2 counter editing previously cited a
  "GPL-3.0 licensing implication" against porting Flipper/Unleashed
  reference code into M1.  This was incorrect: the M1 firmware is
  itself distributed under GPL-3.0 (see `LICENSE` / `COPYING.txt`),
  so importing GPL-3.0 reference code from Flipper Zero / Unleashed /
  Momentum is fully licence-compatible.  Each deferred sub-phase has
  been re-cast in terms of its real engineering blocker — missing
  decoder field decomposition, missing cipher implementation,
  key-recovery complexity, or undocumented checksum — with a
  consolidated licensing note documenting the correction.
- Documentation: documented deferred Sub-GHz Momentum-parity phases (7c non-list
  candidates, 9e-2..5 counter-edit blockers, 11-2+ Info-screen renderers) in
  `CLAUDE.md` so future agents do not re-open intentionally deferred work without
  first checking the engineering/research blocker for each sub-phase.
- **Sub-GHz: extracted Read Raw MoreRAW + DecodeRaw into dedicated scenes** —
  the Loaded-state "More" submenu (Decode / Rename / Delete) and the offline
  decode-results overlay are now separate scenes (`SubGhzSceneMoreRaw`,
  `SubGhzSceneDecodeRaw`) pushed on top of Read Raw instead of inline overlays.
  The active file path is shared via the new `SubGhzApp::raw_filepath` field.
  This removes ~340 lines of overlay state from `m1_subghz_scene_read_raw.c`
  and aligns the architecture with Momentum's scene-per-screen model.
- **Sub-GHz Remote: migrate to async Transmitter scene** — pressing a mapped
  button on a `.rem` remote now hands off to the canonical async
  `SubGhzSceneTransmitter` state machine via a new `tx_autostart` hint
  (one-press fire UX preserved), removing the last per-button call to the
  blocking `sub_ghz_replay_flipper_file()` wrapper from the Remote scene.
  The TX progress and final state are shown by the Transmitter scene's
  animated overlay; the Remote scene's own "Sent!" flash has been removed.
- **Sub-GHz: Saved emulate path migrated to async TX** — the Saved scene's
  PACKET/key Emulate action now pushes `SubGhzSceneTransmitter` instead of
  inline-calling the legacy `sub_ghz_replay_flipper_file()` blocking wrapper.
  Users get the same visual feedback as Read Raw TX: live "Press OK to send"
  prompt, animated dots, burst counter, and clean BACK-to-abort.
  Phase 3b-2b-ii — Playlist/Remote/Bind Wizard migrations still pending.
- **Sub-GHz: SavedMenu action menu migrated to reusable submenu widget** —
  the Saved-file action menu (Decode / Emulate / Info / Rename / Delete) now
  uses the Phase 7a/7b `subghz_submenu_model` + `m1_submenu_draw` widget
  instead of its hand-rolled `50 / N` row-height divider.  The menu now
  honours **Settings → LCD & Notifications → Text Size** consistently with
  the Sub-GHz top-level Menu and the Read-Raw MoreRAW menu — at Large text
  size rows render at 13 px and scroll if not all items fit.  No behavioural
  change to the underlying actions.
- **Sub-GHz: Saved scene split into Saved + SavedMenu + Delete (Momentum-parity refactor)** —
  the Saved file-browser scene is now responsible solely for selecting a file from
  `0:/SUBGHZ/`. The action menu (Decode / Emulate / Info / Rename / Delete), the
  "Signal Info" screen, and the offline decode-results screen moved into the new
  `SubGhzSceneSavedMenu`, and the delete-confirmation dialog is now its own
  `SubGhzSceneDelete` scene. The new dialog uses LEFT/RIGHT to focus
  Cancel/Delete buttons and defaults to Cancel for safety; on confirm it pops
  back through SavedMenu to the file browser via `subghz_scene_search_and_pop_to`.
  `SubGhzApp` gains shared `saved_filepath` / `saved_filename` fields so the
  three scenes can hand off the current selection without file-scope globals.
- **Sub-GHz: editable button code in Signal Settings (KeeLoq family)** —
  Pressing OK on a KeeLoq / Star Line / Jarolift `.sub` file in Saved →
  Settings now opens the 4-bit Button editor.  On save, the file's 64-bit
  Flipper key is reassembled with the new button value and rewritten,
  preserving the original `Manufacture:` line so the replay path still
  resolves the correct manufacturer master key.  Files without a
  `Manufacture:` line round-trip unchanged.

### Fixed

- **Sub-GHz: KeeLoq-family button override now produces internally-consistent
  packets** — `keeloq_encode_replay()` now synchronises the HOP plaintext button
  bits (`[15:12]`) with the FIX-portion button nibble before re-encrypting, so a
  key whose FIX button was mutated by `subghz_button_override_apply()` no longer
  transmits a mismatched HOP-button. Real KeeLoq receivers reject packets with
  inconsistent FIX vs HOP button bits, so before this fix, cycling buttons via
  the Transmitter UI could produce a packet the receiver silently ignored. The
  update is a no-op for untouched captures because FIX-button == HOP-button by
  construction on a real remote.
- **Sub-GHz `subghz_keeloq_create_key()`: honour `*key_out = 0` contract on
  `BAD_ARG`** — the header documents "on failure `*key_out` is set to 0", but the
  NULL-`params` path was returning `KEELOQ_CREATE_BAD_ARG` without zeroing the
  caller's output. The zero-out now happens immediately after the `key_out`
  NULL-check, so every failure path that has a usable out pointer leaves it at
  `0ULL` as documented.
- **Sub-GHz KeeLoq: ensure build-time embedded manufacturer keys are visible
  to the new scene architecture** — the Set Manufacturer Key scene
  (Add Manually → KeeLoq family) and the Signal Settings counter-edit path
  now lazy-load the manufacturer-key store on first access, mirroring the
  guard in the legacy replay path. Without this, a cold-boot user opening
  these scenes before any saved KeeLoq file was loaded would see an empty
  manufacturer-key picker / "device key not resolvable" even when the
  firmware was built with a `KEELOQ_KEY_VAULT` (build-time embedded keys
  via `scripts/gen_keeloq_mfkeys_builtin.py`).
- **Sub-GHz Read Raw**: Fixed firmware build failure caused by `app->raw_filepath` appearing inside a function that defines `raw_filepath` as a `(app->raw_filepath)` macro alias.  The bare struct-member access was expanded by the preprocessor into `app->(app->raw_filepath)`, breaking compilation.  Switched the offending reference to the macro alias to match the surrounding code.
- **Sub-GHz Create-from-scratch: temp `.sub` no longer deleted on scene push** —
  `SubGhzSceneSetKey` and `SubGhzSceneSetMfKey`'s `scene_on_exit()` handlers now
  skip the defensive `unlink_tmp()` when `app->resume_from_child` is true. Without
  this, pushing the Transmitter scene (which triggers our `on_exit` via
  `subghz_scene_push()`) was deleting the temp `.sub` file before the Transmitter
  could open it, so the very first one-press fire after entering the scene would
  fail silently. The defensive unlink still runs on real exits (BACK,
  `search_and_pop`).
- Sub-GHz Read scene: fix false-positive "merged" detection for dropped decodes — when `Remove Duplicates` is off, a full ring drop that matches the top entry no longer incorrectly triggers LED feedback, buzzer, or selection reset.
- **Sub-GHz scene manager:** `subghz_scene_search_and_pop_to()` now copies the scene
  stack into a byte buffer before passing it to the pure-logic helper — the previous
  `(uint8_t *)app->scene_stack` cast scanned raw enum bytes and made stack searches
  beyond the first entry fail, which broke Saved → Delete returning to the file list.
  A target that is already on top of the stack is now reported as success instead of
  "not found", so callers that fall back to `subghz_scene_pop()` no longer pop the
  target itself.
- **Sub-GHz scene manager:** `subghz_scene_push()`, `_pop()`, and `_replace()` now
  reset the tick cadence BEFORE invoking the new scene's `on_enter()` handler.  The
  previous order cleared the tick period immediately after the scene opted in via
  `subghz_scene_set_tick_period()`, disabling animation and periodic tick handling
  on the Transmitter and other scenes that schedule ticks during entry.
- **Sub-GHz Read scene:** When the receiver history ring is full and "Delete Old
  Signals" is disabled, dropped decodes no longer re-save an unrelated old entry.
  The Read scene now detects whether `subghz_history_add_ex()` actually inserted
  or merged the new decode and skips selection, autosave, and feedback otherwise.
## [0.9.1.30] - 2026-05-24

### Added

- **DuckyScript parser: extract pure-logic module with 42 unit tests** —
  Extracted key-name lookup, modifier parsing, ASCII-to-HID mapping,
  and line-type classification from `m1_badusb.c` into a standalone
  `badusb_parser.c/h` module. Added host-side test suite
  (`test_badusb_parser.c`) covering named keys, modifier aliases,
  separator styles, ASCII mapping, and core DuckyScript line types
  (REM, DELAY, DEFAULT_DELAY, STRING, REPEAT, modifier+key combos,
  standalone keys). Advanced commands (ALTCHAR, HOLD/RELEASE, MOUSE,
  MEDIA, WAIT_FOR_BUTTON_PRESS, DEFINE) are not yet implemented.
- **Crypto AES-256-CBC tests** — 20 unit tests for `m1_crypto_encrypt_with_key` / `m1_crypto_decrypt_with_key` covering round-trip (1-byte to multi-block), PKCS7 padding validation, determinism with fixed IV, key independence, wrong-key rejection, and NULL/edge-case guards.
- **File utility path tests** — 44 unit tests for `fu_get_file_extension`, `fu_get_filename`, `fu_get_filename_without_ext`, `fu_get_directory_path`, and `fu_path_combine` covering normal paths, edge cases (NULL, empty, dotfiles, mixed separators, buffer overflow), and SD card path patterns.
- **Music parser module extraction** — Extracted `music_semitone_to_freq()`, `music_note_duration_ms()`, and `music_parse_note_token()` from `music_player.c` into a standalone `music_parser.c/h` module with 37 unit tests covering frequency conversion, BPM timing, and FMF note token parsing.
- **NFC: NDEF encoder module** — New pure-logic `nfc_ndef_encode.c/h`
  supporting URI (with auto-prefix detection), Text, WiFi Simple
  Config (WPA2/Open), and Phone number NDEF record types. Produces
  TLV-formatted payloads ready for writing to NTAG213/215/216 Type 2
  Tags. 29 unit tests covering all record types, edge cases, and
  cross-format consistency.
- **RPC protocol: frame parser unit tests** — 17 tests covering state machine
  byte-at-a-time parsing, CRC validation, length bounds, garbage rejection,
  recovery after bad frames, and frame builder round-trip verification.
- **Sub-GHz: Autosave decoded signals** — New "Autosave" toggle in the
  Sub-GHz Config screen. When enabled, every decoded signal in the Read
  scene is automatically saved to `0:/SUBGHZ/autosave/` with a filename
  containing the protocol name, key, and timestamp. Respects the user's
  save format preference (Flipper .sub or M1 native .sgh). Setting is
  persisted to `settings.cfg`.

### Fixed

- **f_write return value checks** — added FRESULT checks to all unchecked
  `f_write()` calls in WiFi (7 sites), Bluetooth (4 sites), Settings (25 sites
  via SETTINGS_WRITE macro), IR Universal Remote (4 sites), and IR Quick Remote
  (2 sites). Loop writes now break on failure; header writes return false;
  settings save tracks write errors with a flag and logs on failure.
- **Memory safety: NULL-check all malloc/calloc/realloc calls** — Audited every
  heap allocation in `m1_csrc/`. Added NULL checks and safe-realloc patterns
  (temp-pointer + fallback) to 10 previously unchecked call sites across
  `m1_file_browser.c`, `m1_badbt.c`, `music_player.c`, and `m1_fw_update.c`.
  Prevents HardFault on out-of-memory conditions.
- **Watchdog: feed IWDG before long blocking delays** — Added `m1_wdt_reset()`
  calls before every `vTaskDelay(≥2500 ms)` in error-message display paths
  across `m1_http_client.c`, `m1_esp32_fw_download.c`, and `m1_fw_download.c`.
  Prevents potential IWDG-triggered reboots when error screens are shown
  during firmware download or SNTP sync operations.
## [0.9.1.29] - 2026-05-24

### Fixed

- **WiFi AP detail screen**: moved "Connect" action to center (OK) column with circle icon; fixed content/button-bar overlap by using compact font and consistent 8px row spacing.
  **File browser**: rows now use `m1_menu_item_h()` / `m1_menu_font()` / `M1_MENU_TEXT_W` — consistent with standard scene menus and responsive to user text-size setting.
- **WiFi scenes**: station scan, AP/STA target-select, and Set Channel screens now use the center OK column with circle icon for their primary action ("Select" / "Set") instead of the left column.
## [0.9.1.28] - 2026-05-24

### Fixed

- **Sub-GHz Read Raw: SPL counter no longer jumps on stop** — the displayed
  sample count now stays at its signal-gated value when recording stops,
  instead of snapping to the full (ungated) file total.
## [0.9.1.27] - 2026-05-24

### Fixed

- **Firmware Update: fix crash when flashing STM32 firmware from SD card** —
  Scene lifecycle freed the file path buffer before use, causing a HardFault
  and watchdog reboot ~16 seconds after selecting the .bin file.
## [0.9.1.26] - 2026-05-22

### Fixed

- **Sub-GHz: Princeton decoder now reports the actual detected TE** — previously
  `ndecodeddelay` was hardcoded to 0, so captured Princeton signals displayed
  `TE: 0 us`, omitted the `TE:` field when saved to `.sub`, and (most importantly)
  replayed using the protocol-table default `te_short` instead of the actual
  captured timing. Remotes whose TE differs from the registry default
  (typical: 250–500 µs depending on the PT2262/SC5262 Rt resistor) now replay
  with the correct timing, fixing receivers that ignored the replayed signal.
- **Sub-GHz: TE display/save fallback for all other decoders** — `subghz_decenc_read()`
  now populates `te` from the protocol-registry `te_short` when a decoder leaves
  it at 0 (true for most non-Princeton OOK PWM decoders). This produces a
  meaningful, non-zero `TE:` field in saved `.sub` files and on the Read/Info
  screens, matching Flipper/Momentum display parity. TX timing is unchanged —
  the replay path already used the same registry value as a fallback.
- Sub-GHz: corrected the TE fallback comment in `subghz_decenc_read()` to reference the current replay fallback path, and strengthened the Princeton fast-TE regression test to assert decoded key and bit length in addition to TE.
## [0.9.1.25] - 2026-05-22

### Fixed

- **Firmware update watchdog timeout** — added missing `m1_wdt_reset()` calls
  to the ESP32 firmware update path (image file MD5 validation, flash erase/write
  loop, and backup read loop) and to the STM32 bank CRC verification loop,
  preventing IWDG-triggered reboots and freezes during firmware operations.
- **STM32 firmware update UX** — added "Erasing flash..." display during the
  multi-second erase phase, success/reboot confirmation dialog before bank swap,
  error dialogs for CRC mismatch / invalid image / file access failures, and
  fixed stale progress bar state that caused a missing progress display on retry
  after a failed update.
## [0.9.1.24] - 2026-05-21

### Fixed

- **UI: menu highlight and scrollbar alignment** — Fixed 1px alignment
  issues across main menu, sub-menus, file browser, and config screens.
  Main menu scrollbar and highlight right edge moved 1px right; sub-menu
  and config scrollbars aligned to x=124; all scene menu highlights now
  start at x=1 with consistent 122px width; file browser scrollbar,
  highlight, and content shifted 1px inward.
## [0.9.1.23] - 2026-05-21

### Added

- **Bluetooth: GATT Discovery** — Imported the SiN360 NimBLE GATT client as a
  new Bluetooth scene (`BtSceneGattDiscovery`).  Scans for nearby BLE peers,
  connects to a chosen device, enumerates services / characteristics /
  descriptors, and exposes per-characteristic tools: read details, write text
  or hex values (with response or without), and subscribe to notifications or
  indications.  Discovery results are exported to `0:/bt/gatt.csv` and
  notification streams to `0:/bt/gatt_notify.csv`.  Runtime-gated by the new
  `M1_ESP32_CAP_BLE_GATT` capability bit, which is reported by SiN360 firmware
  via `CMD_GET_STATUS`; on AT/legacy ESP32 firmware the menu item shows the
  standard "not supported" screen and pops immediately.

### Fixed

- **Bluetooth GATT:** Fixed buffer-overread in CSV logging — `f_write` byte count now clamped to actual buffer size when `snprintf` would truncate a long notification or discovery row. Fixed stale GATT connection on ESP32 when `CMD_BLE_GATT_START` succeeds but zero entries are returned — `CMD_BLE_GATT_STOP` is now sent before returning an empty count.
## [0.9.1.22] - 2026-05-21

### Added

- **Bluetooth: Google Fast Pair BLE spam** — Added Google Fast Pair proximity advertisement spam (Android device pairing notifications) to the BLE Spam submenu, alongside Sour Apple, SwiftPair, Samsung, and Flipper. Also cycles through Google FP payloads in "All" spam mode.
## [0.9.1.21] - 2026-05-21

### Added

- **Bad-BT: SiN360 binary-SPI transport** — `badbt_run()` now auto-detects SiN360 firmware (WIFI_JOIN cap absent) and uses `CMD_BLE_HID_START/STOP/STATUS/REPORT` (opcodes 0x2E/0x2F/0x61/0x60) instead of AT `ble_hid_*` functions. Mouse and media DuckyScript commands are gracefully skipped on the SPI path. AT firmware users are unaffected.

### Changed

- **ESP32 caps: SiN360 profile now includes `BLE_HID`** — `M1_ESP32_CAP_PROFILE_SIN360` updated to reflect SiN360 v0.9.1.0 BLE HID support. New CMD opcodes added to `m1_esp32_cmd.h`: BLE GATT (0x28–0x2D), `CMD_BLE_HID_START/STOP` (0x2E/0x2F), `CMD_BLE_HID_REPORT/STATUS` (0x60/0x61), `CMD_WIFI_RAW_ATTACK_START/STOP` (0x3C/0x3D), `CMD_BLE_ADV_RAW_EX` (0x27), `CMD_PKTMON_RAW_NEXT` (0x44).
- **ESP32 SPI: BUSY retry** — `m1_esp32_cmd.c` wraps `spi_tx_64()` and `spi_rx_64()` with 150 ms retry loops to recover from `HAL_BUSY` errors on rapid back-to-back commands.

### Fixed

- **Bad-BT: robust SPI vs AT HID transport selection** — `s_use_spi_hid` now requires `M1_ESP32_CAP_BLE_HID` to be explicitly set (positive indicator) in addition to `WIFI_JOIN` being absent, so a transient ESP32 capability-probe failure (bitmap=0) safely falls back to the AT `ble_hid_init()` path instead of incorrectly routing AT firmware into the binary-SPI HID path.
## [0.9.1.20] - 2026-05-21

### Changed

- **Sub-GHz Read: Config moved to LEFT button** — Matches the Read Raw scene's UX standard.  The Config screen now opens with the LEFT button (and shows a left-arrow icon in the bottom bar) instead of DOWN.  The previously undocumented frequency-preset cycling on LEFT/RIGHT has been removed — frequency selection is via the Config screen, consistent with every other Sub-GHz scene.

### Fixed

- **Sub-GHz Read: hopper crash at 915 MHz** — The frequency hopper in the Read scene previously called the heavyweight `sub_ghz_set_opmode()` path on every 200 ms hop tick, which reloads the full SI4463 config from SPI and forces an OOK→FSK modem swap when the hopper crosses into the 915 MHz band.  This churned hundreds of SPI writes per second, repeatedly mode-swapped the modem as the hopper cycled, and could lock the unit up and trigger a hard reboot — most visibly when the NA hopper reached 915 MHz.  `subghz_retune_freq_hz_ext()` now uses a lightweight `SI446x_Set_Frequency()` retune (same approach as the Frequency Analyzer / Spectrum Analyzer fast-sweep paths): the modem config loaded at scene entry is preserved across all hops, and only the synthesizer frequency and frontend antenna mux change.
## [0.9.1.19] - 2026-05-21

### Fixed

- **Sub-GHz Read Raw: SPL counter no longer ticks up from ambient noise** — the
  on-screen `N spl.` counter now follows the same signal-present gating as
  the waveform cursor, so it only advances while the cursor is scrolling
  forward.  Previously, ambient RF noise that survived the 80 µs ISR pulse
  filter would keep the displayed sample count climbing even when no real
  signal was present, giving the false impression that a capture was
  filling up.  Matches Momentum's behaviour.
## [0.9.1.18] - 2026-05-21

### Fixed

- **Sub-GHz Read Raw: MoreRAW submenu styling** — fixed the Decode/Rename/Delete action
  menu to match the visual standards used by other Sub-GHz overlays: larger title font
  (`M1_DISP_FUNC_MENU_FONT_N`), highlight width narrowed to 123 px (leaving right-edge margin),
  and item text x-offset aligned with the Saved scene action menu (x=4).
## [0.9.1.17] - 2026-05-21

### Fixed

- **Watchdog:** Added a firmware-version signature guard for the backup-domain boot-loop counter so stale retained RTC data from a reflashed firmware no longer triggers false boot-loop suppression.
- **Watchdog boot-loop counter hardening**: Boot-loop counter (RTC backup DR2)
  is now clamped to `[0, M1_WDT_BOOT_LOOP_MAX]` before incrementing, preventing
  stale or garbage data retained while VBAT is present (e.g., across a firmware
  flash) from tripping the 3-reset threshold on a single subsequent IWDG reset.
  IWDG reload ticks (`IWDG_RELOAD`) are now cleanly separated from the FreeRTOS
  WDT task period by introducing `M1_WDT_TASK_PERIOD_MS` (2000 ms), eliminating
  the unit confusion between hardware counter values and milliseconds.
  CubeMX regeneration warning strengthened in `MX_IWDG_Init()` to explicitly
  document that the deferred `HAL_IWDG_Init()` call must be manually removed
  from any freshly regenerated `main.c`.
## [0.9.1.16] - 2026-05-18

### Changed

- Documentation: Clarified IWDG arming/timing comments to match the real init order (`m1_wdt_init()` runs before `startup_config_handler()`), including the early-boot 16s watchdog window description.

### Fixed

- **Boot loop fix — IWDG deferred + escape hatch**: The IWDG (watchdog timer) is
  now armed inside `m1_wdt_init()` instead of `main()`, so its countdown does not
  start until LCD, SD card, and startup config have all completed. The prescaler is
  widened from 32 to 128 (4 s → 16 s window) as belt-and-suspenders. A backup-register
  boot-loop escape hatch suppresses the IWDG after 3 consecutive watchdog resets,
  allowing the device to always reach the main menu for recovery without a debugger.
## [0.9.1.16] - 2026-05-16

### Fixed

- **Boot loop still occurring after PR #475** — Reload the IWDG counter at the top of the WDT handler task (before its initial 2-second `vTaskDelay`) and once more in `m1_system_init_task()` just before `vTaskDelete(NULL)`.  Previously, even with the SD card / LCD watchdog kicks added in PR #475, the WDT task waited a full 2 s before its first IWDG reload via `m1_wdt_checkout()`, and `startup_config_handler()` (welcome screen draw, optional FW-update info screen, 100 ms key-press wait) runs after the last reset in sys-init.  Combined with kernel-start latency and any slow hardware init, the cumulative window from `MX_IWDG_Init()` to the first IWDG reload could exceed the 4-second IWDG timeout, causing the splash screen to cycle every 1–2 seconds with no recovery.
## [0.9.1.16] - 2026-05-15

### Changed

- **Documentation: Sub-GHz async TX architecture** — Updated CLAUDE.md and DEVELOPMENT.md
  to reflect the completed async TX state machine from PR #470. Replaced the open
  "async-conversion" TODO section with completed architecture docs covering the four
  Momentum-aligned TX states, the new async prepare/start/continue/abort API, scene-local
  temp-file ownership, and TIM1 sharing rules. Updated the replay API table, emulate
  dispatch descriptions, emulation code rules, and SI4463 radio management section to
  remove stale references to the intentionally-blocking Read Raw TX path.

### Fixed

- **Boot loop on first power-on after OTA flash** — Added IWDG kick calls after the LCD and SD card initialization steps in `m1_system_init_task()`. The IWDG 4-second timeout begins in `main()` before FreeRTOS starts; on devices with slower SD cards the combined hardware init time plus the WDT task's initial 2-second delay could exceed 4 seconds, causing the device to reboot in a loop that appears as the splash screen cycling every 1–2 seconds with no way out.
## [0.9.1.22] - 2026-05-14

### Changed

- Documentation: Added an *Async / Non-Blocking RTOS Best Practices* section to
  `CLAUDE.md` documenting the project preference for event-driven, non-blocking
  patterns in scene handlers and ISRs, the canonical `xQueueSendFromISR` →
  `Q_EVENT_*` → scene-loop pattern, forbidden patterns
  (`vTaskDelay`/`HAL_Delay`/spin-wait inside `on_event`), and the canonical
  follow-up plan for the Sub-GHz Read Raw async TX state machine
  (TX / TXRepeat / LoadKeyTX / LoadKeyTXRepeat — Momentum parity).
- **Sub-GHz Read Raw: async TX driver** — Read Raw TX is now non-blocking.
  The main task continues to process events (BACK to cancel, redraw ticks)
  during transmission.  Introduces `sub_ghz_replay_start_async()` /
  `sub_ghz_replay_continue_async()` / `sub_ghz_replay_abort()` primitives,
  splits the Sending state into TX / TXRepeat / LoadKeyTX / LoadKeyTXRepeat
  (Momentum-aligned), and gives the Read Raw scene direct ownership of
  the temp `.sgh` file lifetime via a scene-local path.  TIM1 RX↔TX
  transitions are now gated on an explicit idle state.  Saved-PACKET
  emulate, Playlist, Remote, and Bind Wizard TX paths continue to use
  the existing blocking wrappers, which are reimplemented on top of the
  new async primitives plus a private mini event loop.
- **Sub-GHz Read Raw: async TX phase 2** — sine-wave animation in the
  waveform area during TX/LoadKeyTX (and their hold-to-repeat counterparts),
  and Momentum-style hold-to-repeat: continuing to hold OK at the end of a
  burst transitions `TX → TXRepeat` / `LoadKeyTX → LoadKeyTXRepeat` and the
  async driver auto-rearms; releasing OK returns to Idle / Loaded.  The OK
  button state is peeked via direct GPIO read in the
  `SubGhzEventTxComplete` handler so keypad events queued behind the
  completion are not consumed.  Implements phase 2 of #468.

### Fixed

- Sub-GHz Read Raw async TX teardown and passive RX restore no longer reset the shared main event queue, preserving queued keypad/scene events after TX completion, abort, and start-failure recovery.
- Sub-GHz async replay now enforces temp-file ownership by requiring `out_tmp_path` in `sub_ghz_replay_prepare_flipper()`, and re-surfaces async start allocation failures (codes 4/5) so callers can show a memory error.
- Legacy blocking Sub-GHz replay wrappers now flush the shared main event queue before returning, so keypad or late TX-complete events captured by their private event loop do not leak into the caller scene.
- Sub-GHz replay: `sub_ghz_replay_prepare_flipper()` now rejects NULL `sub_path` as invalid arguments instead of passing it to file-open conversion.
- Sub-GHz replay: blocking wrapper now flushes `main_q_hdl` before returning surfaced allocation errors (`4/5`), preserving the documented legacy queue-flush contract on all return paths.
## [0.9.1.21] - 2026-05-14

### Changed

- Documentation: clarified that all imported menu code must be converted to the
  scene architecture before merge, including a mandatory conversion checklist for
  agents in `CLAUDE.md`, `DEVELOPMENT.md`, and `documentation/flipper_import_agent.md`.
  Removed all remaining legacy draw-path code: `gpio_gui_update` and
  `gpio_xkey_handler` (dead code replaced by scene manager) deleted from `m1_gpio.c`
  and `m1_gpio.h`; `browse_gui_update` in `m1_storage.c` converted to scene-style
  helpers (`m1_menu_item_h`, `m1_menu_font`, `M1_MENU_TEXT_W`, `u8g2_DrawRBox`),
  with the info-box font explicitly reset to `M1_DISP_SUB_MENU_FONT_N` so fixed
  small-font metrics remain correct in all menu-style modes.
## [0.9.1.20] - 2026-05-14

### Fixed

- **Sub-menu selection highlight and scrollbar spacing polish** — The sub-menu selection highlight no longer extends to the very leftmost pixel, the scrollbar track/handle are shifted 1 px left so the handle no longer touches the rightmost display pixel, and the standard scene-list highlight width is reduced by 1 px to preserve a gap between highlight and scrollbar in dark mode.
## [0.9.1.19] - 2026-05-14

### Fixed

- **Main menu: fix asymmetric scrollbar handle** — the handle now paints the same number of pixels on each side of the center track line (changed scrollbar width from 4 to 3 px to match the odd-width submenu scrollbar).
## [0.9.1.18] - 2026-05-14

### Added

- Settings: add initial **RGB Backlight** support scaffold for the upcoming M1 RGB Mod, including a compile-gated driver API (`M1_HAS_RGB_BACKLIGHT`), a user-facing settings app (mode/brightness/color/installed), `settings.cfg` persistence keys, and host-side RGB animation/color-conversion tests.
- **RGB Mod: SK6805-1515 hardware backend finalised** — replaced the placeholder `rgb_backlight_hw_write()` with a real GPIO bit-bang driver targeting PD3 (GPIOD).
  Hardware is auto-detected at boot via a pull-down probe on PD3 (HIGH = chain present).
  Timing constants calibrated for 250 MHz Cortex-M33: T1H 720 ns / T0H 240 ns / reset 60 µs via DWT busy-wait.
  Interrupts are fully disabled during frame transmission to preserve strict NeoPixel waveform timing.
## [0.9.1.17] - 2026-05-14

### Changed

- **UI: Modernize remaining full-width inverted bottom bars in NFC and Storage** —
  Replace 15 hand-rolled `u8g2_DrawBox(0,52,128,12)` button bars in `m1_nfc.c`
  (NFC read-done, write/wipe confirmations, info screens, fuzzer, unlock with
  reader, NDEF view, write URL, cyborg detector) and 3 in `m1_storage.c`
  (Mount / Unmount / Format confirmations) with the Momentum-style rounded
  button bar via `m1_draw_bottom_bar()`.  Aligns these blocking-delegate
  screens with the device-wide UI standard documented in `CLAUDE.md`.
  Action labels have been shortened to fit the compact rounded slots (e.g.
  `OK=Write` → `Write`, `Bk:Stop` → `Stop`); button mappings and flow are
  preserved, and right-arrow actions now also accept the RIGHT button press.
## [0.9.1.16] - 2026-05-14

### Fixed

- **Sub-GHz: Emulate workflow no longer transitions to a legacy non-conformant
  screen** — After pressing Send from the Read Raw scene's Loaded state, the
  blocking replay path (`subghz_run_raw_replay()`) previously overwrote the
  scene's "TX..." indicator with an old antenna-icon + frequency overlay and
  a full-width inverted "Press OK to replay" bottom bar (out of style with the
  current UI conventions).  The legacy `subghz_replay_play_gui_update()`
  function is now removed; the scene's "TX..." indicator stays on screen for
  the full duration of the blocking replay, and BACK returns to the Loaded
  view (New / Send / More) as expected.  Auto-restart on `Q_EVENT_SUBGHZ_TX`
  continues to loop the transmission until BACK is pressed.
## [0.9.1.15] - 2026-05-12

### Added

- **Battery: diagnostic CSV logger (`battery_log.c`)** — cherry-picked from Monstatek v0.8.0.2. Logs BQ27421 gauge state (voltage, SOC, SOH, current, capacity) to auto-numbered CSV files on the SD card (`battery_log_000.csv`, `battery_log_001.csv`, …). Also adds `bq27421_golden_image.h` / `golden_image_0330.h` calibration data headers and the `BQ27421_DataBlock` type to `m1_bq27421.h`.
## [0.9.1.14] - 2026-05-11

### Added

- **ESP32 capability layer: developer-only memory footprint accessors** —
  `m1_esp32_caps_bss_bytes()` and `m1_esp32_caps_free_heap()` return compile-time
  BSS and free-heap estimates (`M1_ESP32_FALLBACK_*` constants) for OOM diagnostics
  and buffer-sizing decisions.  Profile is selected at runtime from the resolved
  capability bitmap (`M1_ESP32_CAP_WIFI_JOIN` present → AT/C3; absent → SiN360).
  These fields are **not** carried over the wire — `CMD_GET_STATUS` payload remains
  41 bytes (`proto_ver` + `cap_bitmap` uint64_t + `fw_name[32]`).

### Changed

- **ESP32 capability layer: memory footprint estimates** — `bss_bytes` and `free_heap_bytes`
  are now maintained as internal developer constants (`M1_ESP32_FALLBACK_*` in
  `m1_csrc/m1_esp32_caps.h`) rather than wire-protocol fields.  They are always populated
  from compile-time estimates based on source analysis of the known Hapax-fork ESP32
  firmware releases (SiN360 ≈ 200 KB BSS / 160 KB heap; AT/C3 ≈ 284 KB BSS / 112 KB
  heap) and are accessible via `m1_esp32_caps_bss_bytes()` / `m1_esp32_caps_free_heap()`
  for OOM diagnostics.  The `CMD_GET_STATUS` wire payload is 41 bytes (down from 45).

### Fixed

- **Sub-GHz Read Raw: fixed "Record failed / Low memory" OOM on SiN360 firmware** — ring
  buffer allocations (front-buffer up to 128 KB, ring-read 1 KB, SD-write 3.75 KB)
  switched from the newlib heap (`malloc`) to the FreeRTOS heap (`pvPortMalloc`).
  The SiN360 binary-SPI integration enlarged the firmware's BSS significantly,
  leaving the newlib heap too small to hold the capture buffers; the FreeRTOS heap
  retains >180 KB free and absorbs the allocation without issue.  The on-screen
  "Heap free" counter now correctly reflects the pool actually used for recording
  buffers.
## [0.9.1.13] - 2026-05-11

### Added

- **ESP32 runtime capability layer** (`m1_esp32_caps.h/c`) — replaces compile-time
  `#ifdef` gating with a transport-agnostic `M1_ESP32_CAP_*` bitmap probed at
  first use.  Two probes are tried in order: binary `CMD_GET_STATUS` (opcode
  `0x02`, answered by SiN360 and future binary-SPI firmware) then stock
  `AT+CMD?` (answered by all tracked AT firmware variants — bedge117, dag,
  neddy299 — without any custom extension).  The resulting `uint64_t` bitmap
  uses one bit per named capability regardless of transport; 17 bits are
  assigned (WiFi scan / station scan / BLE scan & advertise / deauth / beacon /
  probe flood / Karma / packet monitor / portal / WiFi join / MAC spoof /
  channel override / network scanners / BLE HID / BT manage / 802.15.4), 47
  reserved.  If both probes fail the bitmap stays at zero (fail-closed).  The
  cache persists for the lifetime of the STM32 firmware — capabilities are a
  property of the ESP32 firmware variant and cannot change across a routine
  deinit/init cycle.  Call sites use `m1_esp32_require_cap()` / `m1_esp32_has_cap()`;
  WiFi and Bluetooth scenes no longer carry `#ifdef M1_APP_BADBT_ENABLE` /
  `#ifdef M1_APP_BT_MANAGE_ENABLE` guards.  The `esp32_version` RPC field is
  populated from the runtime firmware name reported by the probe.
## [0.9.1.12] - 2026-05-04

### Fixed

- **Sub-GHz Read Raw: improve "Record failed" diagnostics** — the error message now
  distinguishes between low-memory and SD-card failures and shows the current free
  heap size (e.g. "Heap free: 12345 B") so the root cause can be identified.
  Matching `M1_LOG_I` lines are emitted on the serial console for both failure paths.
## [0.9.1.11] - 2026-05-04

### Fixed

- **Sub-GHz Read Raw: fixed "Record failed / Check SD card or free memory" after using ESP32 features** —
  After switching to the SiN360 binary-SPI ESP32 firmware, Sub-GHz Read Raw failed whenever Bad-BT,
  Zigbee scan, or ESP32 firmware update had been used first in the same session.  The AT-over-SPI task
  created by `esp32_main_init()` held ~17 KB of heap (8 KB task stack, 4 KB capture buffer, 4 KB stream
  buffer, semaphores) that was never released when `m1_esp32_deinit()` ran, leaving insufficient free
  heap for the 128 KB capture buffer and 28 KB SD-writer reserve required by Read Raw.
  `esp32_main_deinit()` is now called inside `m1_esp32_deinit()` on every code path, reclaiming the
  full allocation before Sub-GHz starts.
## [0.9.1.10] - 2026-05-02

### Fixed

- **Sub-GHz Read: fix hard crash (HardFault) when frequency hopping is enabled** — `resume_rx()` called
  `subghz_retune_freq_hz_ext()` before `sub_ghz_rx_init_ext()`, causing TIM1 register accesses while
  the TIM1 RCC clock was disabled (left off by the preceding `stop_rx()` → `sub_ghz_rx_deinit()`).
  Guard `sub_ghz_rx_pause()` and `sub_ghz_rx_start()` to check the HAL channel state before
  accessing any TIM1 registers.
## [0.9.1.9] - 2026-05-02

### Fixed

- **Sub-GHz Bind New Remote: protocol picker styling** — title now uses the standard
  centered function-menu font; scrollbar always visible with handle tracking selected
  item; item text indented to match other Sub-GHz selection lists.
- **UI styling sweep** — fixed UX convention violations found across multiple scenes:
  bind wizard step/result screens (wrong font + left-aligned title), saved-file action
  menu (highlight width 128→124, item indent 8→4), remote control scene (wrong title
  font + left-aligned), IR quick-remote grid (wrong title font + left-aligned), and
  playlist header (wrong font + y=8→9).
## [0.9.1.8] - 2026-05-02

### Fixed

- **Sub-GHz:** tear down stale ESP32 SPI/EXTI transport before entering Sub-GHz, before Read Raw allocates capture buffers, and after WiFi/BLE delegates return, preventing SiN360 ESP32 activity from interfering with timing-sensitive Sub-GHz Read and Read Raw capture.
## [0.9.1.7] - 2026-05-02

### Changed

- **WiFi/BT/802.15.4/ESP32 FW UI: replace decorative frame headers with Hapax standard header** — removed `u8g2_DrawXBMP` frame bitmap from all 20 WiFi, 6 Bluetooth, 1 Zigbee/Thread, and 1 ESP32 firmware-download screen headers; replaced with plain title text at y=10 and a 1px `DrawHLine` separator at y=12, matching the Hapax standard header pattern used in Sub-GHz, RFID, NFC, IR, and Settings scenes.
- **Sub-GHz: decode and history selection highlights now use rounded corners** — changed `u8g2_DrawBox` to `u8g2_DrawRBox(r=2)` in the Read Raw offline decode results list, the Saved scene decode results list, and the Read scene RX history list, consistent with all other selection highlights on the device.
## [0.9.1.6] - 2026-05-02

### Changed

- **File browser: wrap-around navigation** — Pressing DOWN on the last item wraps to the first item, and pressing UP on the first item wraps to the last item.
## [0.9.1.5] - 2026-05-02

### Fixed

- **Sub-GHz: fix hard crash when entering any Sub-GHz scene** — `SubGhzApp` (5 KB) was
  allocated on the menu task's 4 KB stack, causing a guaranteed stack overflow on every
  entry. Moved to static storage (BSS) so it no longer touches the stack.
## [0.9.1.4] - 2026-05-01

### Changed

- **Apps: hide from main menu when no apps are installed** — the Apps entry is now omitted from the main menu when the `/apps/` directory contains no `.m1app` files. The entry reappears automatically the next time the menu is opened after apps are added to the SD card.
## [0.9.1.3] - 2026-05-01

### Added

- **WiFi: Restore encrypted credential save/load** — `wifi_saved_networks()` now shows a
  scrollable list of saved networks (up to 8), allows one-tap reconnect using the stored
  password (no prompt), and supports LEFT-button deletion with a confirmation dialog.
  Credentials are AES-256-CBC encrypted and stored in `0:/System/wifi_creds.bin` via the
  existing `m1_wifi_cred` module. Successful connects from both Scan & Connect and
  General → Join WiFi now automatically save credentials. `wifi_show_status()` now
  displays the actual connected SSID instead of a placeholder message.
  `wifi_disconnect()` also clears the in-memory SSID on disconnect.

### Changed

- **WiFi: Restore Scan & Connect screen** — "Scan & Connect" (top-level WiFi menu) now
  scans for APs and, when OK is pressed, prompts for a password and attempts to connect,
  restoring the original scan+connect workflow. With SiN360 ESP32 firmware the connect
  command is not yet supported; the screen shows "Not available / Use AT firmware" rather
  than silently launching a deauth attack. Deauth remains available under WiFi → Attacks → Deauth.

### Fixed

- **WiFi: MAC Track, Wardrive, and Station Wardrive now reachable** — three fully-implemented
  WiFi tools (`wifi_mac_track`, `wifi_wardrive`, `wifi_station_wardrive`) were accidentally
  omitted from the top-level WiFi scene menu during the SiN360 port; they had handlers and
  implementations but were completely unreachable via the UI. All three are now listed in
  the WiFi menu between "Station Scan" and "Sniffers".

### Removed

- **Remove dead AT-layer modules** — `m1_deauth.c/h` (AT+DEAUTH/AT+STASCAN deauther,
  replaced by `wifi_attack_deauth()` via binary SPI) and `m1_ble_spam.c/h` (AT+BLEADVDATA
  BLE spam, replaced by `ble_spam_*()` functions in `m1_bt.c` via binary SPI) were still
  compiled but never called after the SiN360 adoption. Both files and their CMakeLists
  entries removed.
## [0.9.1.2] - 2026-05-01

### Fixed

- **Sub-GHz Read Raw:** prevent capture startup from greedily consuming heap that the SD writer needs, avoiding false "Record failed" errors on valid SD cards.
## [0.9.1.1] - 2026-05-01

### Added

- **ESP32 Update: Backup Flash and Check Info tools** — ported from SiN360; "Backup Flash" reads the full 4 MB ESP32 flash to `/esp32_backup.bin` on SD using the stub loader; "Check Info" resets the ESP32 and displays the last lines of UART boot output to identify the running firmware version. Both appear in Settings → ESP32 Update.
- **WiFi & Bluetooth: SiN360 binary SPI subsystem** — Ported sincere360/M1_SiN360
  v0.9.0.6/0.7 WiFi and BLE features using a new 64-byte binary SPI command protocol
  (`m1_esp32_cmd.c/h`). Requires the `sincere360/M1_SiN360_ESP32` ESP32 companion
  firmware (flash via OTA updater or esptool, no hardware changes).
-   **New WiFi tools** (via WiFi → Sniffers / Attacks / Net Scan / General):
  - Packet sniffers: All, Beacon, Probe, Deauth, EAPOL, SAE/WPA3, Pwnagotchi
  - Signal Monitor, Station Scan, MAC Track, Wardrive, Station Wardrive
  - Attacks: Deauth, Beacon Spam, AP Clone, Rickroll, Evil Portal, Probe Flood, Karma, Karma+Portal
  - Network scanners: Ping, ARP, SSH, Telnet, Port Scan
  - General config: join WiFi, set MACs/channel, EP SSID/HTML, save/load/clear AP lists
-   **New BLE tools** (via Bluetooth → Sniffers / Spam / Wardrive / Detectors):
  - BLE Sniffers: Analyzer, Generic, Flipper, AirTag Sniff/Monitor, Flock
  - BLE Wardrive (regular, continuous, Flock), BLE Spam (Sour Apple, SwiftPair,
    Samsung, Flipper, All, AirTag Spoof), Detectors (Skimmers, Flock, Meta)
  - BLE Advertise and BLE Config retained; Bad-BT (HID) unchanged
-   WiFi connect, NTP sync, and Bad-BT show a "not available with SiN360 FW"
  message — these will be restored once the SiN360 ESP32 firmware adds support.

### Changed

- **Settings: Firmware Update and ESP32 Update scene polish** — removed dead legacy
  `*_gui_update()` / `*_xkey_handler()` functions that were never called by the
  scene manager; removed unused `FLASH_BL_ADDRESS`, `pFunction` typedef, and
  orphaned forward declarations; fixed `Swap Banks` screen to use the standard
  Momentum-style header (`M1_DISP_FUNC_MENU_FONT_N`, centered title, 1px separator
  line) consistent with all other Settings scenes.
- **v0.9.1 milestone: SiN360 binary SPI ESP32 firmware adopted as standard** — The
  sincere360/M1_SiN360_ESP32 binary SPI firmware is now the required ESP32 coprocessor
  firmware for all WiFi, Bluetooth, and BLE features. Flash via Settings → ESP32 Update
  or esptool; no hardware changes required. Version series bumped from 0.9.0.x to 0.9.1.x
  to mark this as a significant architectural milestone. See README for required firmware
  download link and full feature list.
- **WiFi/BT UI: Conform selection menus and bottom bars to Hapax design standards** — `m1_wifi.c` and `m1_bt.c` updated to use font-aware helpers (`m1_menu_item_h()`, `m1_menu_max_visible()`, `m1_menu_font()`) for all selection menus (Beacon Spam, Join WiFi, Set MACs); all plain-text `[BACK]/[OK]` bottom hints replaced with `m1_draw_bottom_bar()` calls or removed per the running-tool-screen rule; includes `m1_scene.h` in both files.
## [0.9.0.188] - 2026-05-01

### Added

- **WiFi: automatic background NTP re-sync every 30 minutes** — while WiFi remains
  connected the RTC is silently re-synchronised once every 30 minutes via a lightweight
  single `AT+CIPSNTPTIME?` query (no UI, no retry loop).  The home-screen clock updates
  on its next 1-minute refresh.  The initial NTP sync at connect time also stamps the
  re-sync timer so the first background sync is deferred a full 30 minutes.

### Fixed

- **RTC clock source switched from LSI to LSE** — the 32.768 kHz crystal (Y2) that is
  physically present on the board was not being used; the RTC was running from the internal
  RC oscillator (LSI, ±1–5% accuracy = up to 72 min/day drift).  Enabling LSE reduces
  drift to ±20–50 ppm (1–4 s/day).  No hardware change required.
## [0.9.0.187] - 2026-05-01

### Fixed

- **Read Raw: RSSI cursor now freezes immediately when signal drops below threshold** — removed the ~400ms debounce tail that kept advancing the waveform cursor after signal end. The draw tick is now the single decision point for cursor advancement (Momentum-aligned pattern): RSSI above threshold advances the cursor, RSSI below threshold freezes it in-place on the same tick. Eliminated `raw_debounce` and `raw_rx_pending` state variables and simplified the `SubGhzEventRxData` handler to only flush ring buffer data to SD.
- **Sub-GHz Read Raw: progress bar freezes immediately when signal drops below RSSI threshold** — cursor
  advancement was previously driven by post-signal activity even after the real transmission had
  ended. Cursor advancement is now gated by RSSI on each tick, so the bar stops moving
  immediately once the signal falls below the configured threshold.
## [0.9.0.186] - 2026-05-01

### Changed

- **Apps browser: adopt standard Hapax UI conventions** — aligned the app list screen with all other scene menus: centered title using the standard scene font, separator at y=10, full 52 px menu area (M1_MENU_AREA_TOP / M1_MENU_AREA_H), font-aware item height and visible-item count, standard 3 px proportional scrollbar at x=125, 124 px highlight width, and removed the non-standard bottom bar. Message screens (Scanning, No apps, Load Error) received the same header fix and now use the user-configured menu font for body text.
## [0.9.0.185] - 2026-05-01

### Changed

- **UI: Unified modern design for main menu, file browser, and scrollbar handle** — Main menu now uses filled rounded-box selection with inverted icon and text (matching all other scenes). File browser gains a directory title bar and the same modern RBox selection highlight. All scrollbar handles have a minimum height of 6 px so the handle remains usable even with long lists.
## [0.9.0.184] - 2026-04-30

### Changed

- **UI: Momentum-style menu polish** — selected item highlight now uses rounded corners (`DrawRBox r=2`) across all scrollable menus; scrollbar track switched to a centerline approach (single vertical line) instead of a bounding-box frame; scrollbar position indicator uses rounded corners (`DrawRBox r=1`). Applied consistently to Sub-GHz, IR, BT, WiFi deauth, App Manager, Settings, Sub-GHz Config, Bind Wizard, Playlist, and all generic scene menus.
## [0.9.0.183] - 2026-04-30

### Fixed

- **Home screen: backlight no longer wakes or stays on due to background refresh** —
  The home screen battery indicator and clock were refreshed by calling
  `startup_info_screen_display()`, which also turned the backlight on and reset the
  inactivity timer. This caused the screen to wake without user interaction (when
  charging state changed) and prevented the backlight from ever timing out while on
  the home screen. Background refreshes now use `startup_home_screen_refresh()`, which
  redraws display RAM without touching the backlight or the timeout counter.
  Additionally, the clock (`HH:MM`) in the home screen status bar now updates every
  minute even when battery data is unchanged.
## [0.9.0.182] - 2026-04-30

### Changed

- **LED color easing: Gaussian drop-off below 90% charge** — replaced linear interpolation with a two-region curve. Above 90% battery the LED holds at the user-selected color (no easing). Below 90% a normalized Gaussian drop-off takes over (`100×(e^(-d²)−e^(-1))/(1−e^(-1))`, d = depletion within the 0–90% window), fading toward the low-battery color. Boundary conditions are preserved: 0% → low-battery color, ≥90% → full user color. Gaussian constants are precomputed as `static const` to avoid a redundant `expf` call on every LED update.
## [0.9.0.181] - 2026-04-30

### Fixed

- **Sub-GHz Read Raw: halved gap debounce and fixed premature cursor movement** — reduced the post-signal gap debounce from ~800 ms to ~400 ms; fixed the dashed cursor bar advancing immediately on entering RECORDING state by ensuring the debounce counter is only started by actual received signal data (RxData events), not by background RSSI noise crossing the threshold.
## [0.9.0.180] - 2026-04-30

### Fixed

- **Sub-GHz Frequency Analyzer: decimal digits no longer always display as `.000`** — The
  fine-scan stage (Stage 2) was gated behind the signal threshold, so it only ran when RSSI
  exceeded the user-settable threshold (-75 dBm default). The coarse scan checks preset
  frequencies and a 2 MHz grid; only the 2 MHz grid guarantees exact-MHz values with a zero
  kHz component. With no real signal above threshold the fine scan never fired, so the
  displayed frequency was always a coarse-grid multiple with ".000" decimal. The threshold
  gate has been removed from Stage 2: the fine scan now always runs when a valid coarse peak
  exists, giving sub-MHz precision regardless of signal strength. The threshold continues to
  control the buzzer notification and "Signal!" indicator.
## [0.9.0.179] - 2026-04-29

### Changed

- **UI: Momentum-style button bar and header polish** — Bottom action bars across all
  scenes now render as individual rounded-corner buttons with 1 px gaps between them
  instead of a single solid dark bar, matching the Flipper Momentum aesthetic.
  Left/center slot icons appear on the left edge of their button; right slot icons
  appear on the right edge (text first). Button labels use the slim NokiaSmallPlain
  font instead of the heavy bold courier font. The Sub-GHz status bar (frequency /
  modulation / sample-count header) is now rendered as black text on white background
  with a separator line, not an inverted dark bar. The IR Quick Remote title bar
  follows the same non-inverted style.
## [0.9.0.178] - 2026-04-29

### Added

- **Sub-GHz Read Raw: MoreRAW submenu (Decode / Rename / Delete)** — mirrors
  Momentum's LoadKeyIDLE + MoreRAW scene pattern.  After recording stops and the
  file is named (Right = Save → VKB), the scene now transitions to Loaded state
  exposing a Right = "More" button.  Opening a saved RAW file from the browser also
  exposes "More".  The submenu provides: **Decode** (offline protocol decode using
  the same engine as the Saved scene, with scrollable list and detail views),
  **Rename** (VKB rename without leaving the scene), and **Delete** (with
  confirmation dialog, returns to Start).

### Fixed

- **Sub-GHz Read Raw: waveform no longer scrolls in the initial Ready state** — in passive-listen mode (before pressing OK to record) the cursor is frozen so the graph only fills during an active recording. This removes the ambiguity where a scrolling waveform and a "REC" button appeared simultaneously, making users think recording had already started. A "Record failed — Check SD card" error is now shown if pressing OK fails to open the capture file.
## [0.9.0.177] - 2026-04-29

### Fixed

- **Sub-GHz: fix reboot when saving .sgh/.sub file after decoding a signal** — the old save
  path allocated a 16 KB `flipper_subghz_signal_t` on the task stack, overflowing the 16 KB
  `subfunc_handler_task` stack.  The scene now calls the lightweight
  `flipper_subghz_save_m1native_key()` / `flipper_subghz_save_key()` helpers (~1 KB on stack)
  and ensures the `/SUBGHZ` directory is created before opening the file, preventing a silent
  failure on a fresh SD card.  RAW recordings now also write the correct Flipper-compatible
  filetype header (`Flipper SubGhz RAW File`) instead of the non-standard `SubGhz RAW File`.
## [0.9.0.176] - 2026-04-28

### Fixed

- **Sub-GHz: Fix "Memory error" when emulating .sgh files saved by C3.12 / SiN360** — M1 native
  NOISE recordings (`.sgh`) produced by other firmware variants (C3.12 fw 0.8.x, SiN360 0.9.0.5)
  now emulate correctly.  Previously these files were routed through the Flipper conversion path
  which failed with error code 5.  Files are now identified as M1 native via the `Filetype:`
  header and streamed directly without any conversion.
## [0.9.0.175] - 2026-04-28

### Fixed

- **Sub-GHz Read Raw: remove Config button during recording** — pressing LEFT while recording no longer stops the capture and opens the Config scene. The button bar during recording now shows only the Stop (OK) action, matching Momentum's Read Raw workflow.
## [0.9.0.174] - 2026-04-28

### Fixed

- **Web Updater: fix firmware download blocked by CORS policy** — GitHub's CDN changed
  from `objects.githubusercontent.com` to `release-assets.githubusercontent.com`; the new
  CDN does not include `Access-Control-Allow-Origin` headers. The web updater now catches
  the resulting CORS block and automatically retries the download through its CORS proxy
  list (`corsproxy.io` → `proxy.corsfix.com`).
## [0.9.0.173] - 2026-04-27

### Fixed

- **IR Quick Remote: fix left/right navigation in portrait mode** — LEFT/RIGHT now moves the selection between columns within the current row. Scan (LEFT long-press) and File browse (RIGHT long-press) retain their functions via long-press; bottom bar hints updated to `H<:Scan` / `H>:File`.
- **IR Quick Remote: Momentum-style UI refresh** — inverted filled title bar (inverted header and text); rounded-rectangle button frames (`DrawRFrame`/`DrawRBox`, 2 px radius) with 1 px gap between cells; unmapped slots use a square frame for visual distinction; label text is now vertically centred in each cell; separator line added above the bottom hint bar.
## [0.9.0.172] - 2026-04-27

### Fixed

- **Sub-GHz: Issue #248 regression tests** — added three host-side unit tests to
  `tests/test_flipper_subghz.c` covering the fw 0.9.0.122 payload-format bug: the
  corrupted `Payload: 0x000000000000000lX` (a `%lX` format artifact) is now confirmed
  to be parsed gracefully (key=0, no crash) for both the 330 MHz Asia/APAC gate-remote
  file and the 433.92 MHz file from the issue. A third test validates the full load
  path for a correctly-saved 330 MHz Princeton file.
- **Sub-GHz Princeton: fix Flipper RAW replay not decoded** — Flipper Zero records Princeton te≈125µs remotes with CC1101 timing jitter that shortens some "1"-bit LOW gaps to ~104µs. Two changes eliminate the failure: (1) `PACKET_PULSE_TIME_MIN` lowered from 120µs to 80µs so the pulse accumulator no longer resets on these short gaps, and (2) Princeton `te_tolerance_pct` raised from 20% to 30% so the per-bit match window (±41µs around te_short=138µs) covers the jittered values. The actual remote continues to work unchanged; Flipper-replayed `.sub` RAW files now decode correctly.
## [0.9.0.171] - 2026-04-27

### Changed

- **Sub-GHz Read Raw: Config access from recording state** — pressing LEFT while recording now stops the current capture and opens the Config scene; captured data is preserved and the scene returns to Idle (Erase/Send/Save) on return. Previously LEFT was a no-op during recording.
## [0.9.0.170] - 2026-04-26

### Fixed

- **Sub-GHz Read Raw: add Loaded state for pre-recorded RAW files** — Emulating a RAW `.sub` or `.sgh` file from the Saved browser now pushes into the Read Raw scene in Loaded state (Momentum's `LoadKeyIDLE`), giving a proper waveform viewer with Send / New buttons and the filename shown in the waveform area. Previously, the replay was a blind inline one-shot from the Saved scene with no way to repeat or start a fresh recording afterwards. The send path correctly selects between direct streaming replay (`.sgh` native files) and Flipper-format replay (`.sub` files) as before.
- **Sub-GHz Read Raw: add missing Sending state** — the Read Raw scene was missing the
  TX/Sending state present in Momentum firmware. When the user pressed Send (OK in Idle),
  the blocking replay call ran while the screen still showed the Idle button bar
  (Erase/Send/Save). The screen now transitions to a dedicated Sending state before the
  blocking call, showing "TX..." in the waveform area and no action buttons — matching
  Momentum's TX state concept adapted for the M1's blocking-TX architecture.
## [0.9.0.169] - 2026-04-26

### Fixed

- **BQ27421: fixed IWDG reset loop after SD-card firmware update** — `bq27421_init()`
  ran two infinite CFGUPMODE polling loops before the watchdog task existed and at
  the highest FreeRTOS task priority, so nothing refreshed the 4-second IWDG.
  Added per-iteration `m1_wdt_reset()` calls and a 3-second hard timeout to both
  loops; the device no longer reboots continuously after flashing a new release.
- **Firmware update: fixed IWDG reset during SD-card flash CRC validation** — the
  pre-flash CRC loop in `firmware_update_get_image_file()` read the entire firmware
  image (~1 MB) in chunks without ever kicking the hardware watchdog, causing the
  device to reboot mid-validation on a 4-second IWDG window.  Added a
  `m1_wdt_reset()` call on each chunk iteration; the device now flashes reliably
  without spurious reboots.
## [0.9.0.168] - 2026-04-26

### Fixed

- **Battery / BQ27421: fix crash on SubGHz Read scene after firmware update** — `bq27421_init()` entered the full CFGUPDATE rewrite path for the first time on devices upgrading from v0.9.0.163 (taper rate change 240→256 mA plus new `DEFAULT_DESIGN_CAP` field in `applyConfigIfMatches`). Two bugs in that path caused the device to crash a few seconds into SubGHz Read:
  1. Checksum comparison casts the wrong operand (`checksumRead != (uint8_t)checksumNew`): `bq27421_i2c_command_read()` reads 2 bytes so the high byte contaminates the uint16_t comparison, making the check always fail even on a successful write. Fixed: `(uint8_t)checksumRead != checksumNew`.
  2. BQ27421 left in CFGUPMODE indefinitely on the false-return paths: added `SOFT_RESET` + `SEALED` before every early return inside the CFGUPDATE session so the chip is always left in a known state.
## [0.9.0.167] - 2026-04-26

### Fixed

- **Web Updater: firmware download no longer relies on third-party CORS proxies** — asset
  downloads now use the GitHub REST API asset endpoint
  (`api.github.com/repos/.../releases/assets/{id}` with `Accept: application/octet-stream`)
  which carries its own `Access-Control-Allow-Origin` header, eliminating the dependency on
  allorigins.win / corsproxy.io / corsfix.com proxies that were blocking or failing.
  The broken `allorigins.win` entry has been removed from the proxy fallback list and the
  `corsproxy.io` URL format has been corrected.
## [0.9.0.166] - 2026-04-26

### Fixed

- **Battery: align BQ27421 taper current with BQ25896 ITERM; seed DEFAULT_DESIGN_CAP** — The
  BQ27421 fuel gauge taper current is now 256 mA to match the BQ25896 charger's ITERM setting
  (was 240 mA). `DEFAULT_DESIGN_CAP` is now explicitly written to the State block alongside
  `DESIGN_CAPACITY`, replacing the TI factory default of 1000 mAh so the gauge seeds Qmax
  from the correct design capacity on first boot.
## [0.9.0.165] - 2026-04-26

### Changed

- **USB device name: renamed from `MTEKM1` to `HapaxM1`** — the product string presented to the host OS and the Web Updater port picker now reads `HapaxM1_MSC_CDC FS/HS` instead of `MTEKM1_MSC_CDC FS/HS`, reflecting the Hapax fork identity.
## [0.9.0.164] - 2026-04-26

### Added

- **Sub-GHz KeeLoq: build-time manufacturer key embedding** — KeeLoq manufacturer
  keys can now be baked into the firmware binary at build time from a private key
  vault (Flipper-compatible approach). When a `KEELOQ_KEY_VAULT` GitHub Actions
  secret is configured, `scripts/gen_keeloq_mfkeys_builtin.py` embeds the keys
  directly into flash before compilation; `keeloq_mfkeys_load()` uses them without
  ever consulting the SD card, so the keys are never visible as a file on removable
  media. Builds without the secret fall back to the existing SD card keystore
  (`keeloq_mfcodes.enc`).
- **KeeLoq keystore: AES-256-CBC encrypted SD fallback** — When manufacturer
  keys are not embedded at build time, the firmware can load them from an
  AES-256-CBC encrypted binary (`0:/SUBGHZ/keeloq_mfcodes.enc`) on the SD
  card so that keys are not exposed as plain text.  The firmware decrypts the
  file on load using a fixed product key.  Legacy plaintext
  `0:/SUBGHZ/keeloq_mfcodes` files are automatically migrated to the
  encrypted format on the next boot (encrypted copy created, plaintext deleted
  — no manual step needed).  Both compact `HEX:TYPE:NAME` lines and RocketGod
  SubGHz Toolkit multi-line format are accepted inside the encrypted payload.

### Removed

- **KeeLoq: removed SD card key delivery/bundling** — manufacturer keys are now
  embedded directly into the firmware binary at build time via the GitHub
  Actions secret `KEELOQ_KEY_VAULT`.  The bundled/distributed
  `SubGHz/keeloq_mfcodes` SD card file, the web updater's "Install KeeLoq
  keys" option, `scripts/convert_keeloq_keys.py`,
  `scripts/encrypt_keeloq_keys.py`, and the bundled `keeloq_mfcodes.example`
  template file have all been removed.  Manual SD card installation
  (`0:/SUBGHZ/keeloq_mfcodes` or `0:/SUBGHZ/keeloq_mfcodes.enc`) is still
  supported as a fallback for users without the vault secret.
  `scripts/gen_keeloq_mfkeys_builtin.py` (the build-time key embedder) is
  retained.
## [0.9.0.163] - 2026-04-25

### Fixed

- **Bluetooth: BLE scan no longer fails after the first attempt** — `AT+BLEINIT=0` is now sent before `AT+BLEINIT=1` in the scan sequence. Espressif's AT firmware returns ERROR (not OK) when BLE is already initialized in any mode, causing every scan after the first to time out for 10 s and show "Scan failed!". The deinit step is idempotent and adds no delay on first use.
## [0.9.0.162] - 2026-04-25

### Fixed

- **Web Updater: CORS proxy fix (invalid_origin)** — replaced the `corsproxy.io` + `proxy.corsfix.com`
  proxy pair (both blocked or rejecting requests) with `api.allorigins.win` (primary, percent-encoded
  URL format) → `corsproxy.io` (secondary, percent-encoded) → `proxy.corsfix.com` (last-resort, raw
  URL); also corrected the `corsproxy.io` URL format to use the required `?url=ENCODED` query
  parameter that was missing from the previous fix.
## [0.9.0.161] - 2026-04-25

### Fixed

- **Web Updater: CORS proxy fallback** — firmware downloads now try `corsproxy.io` first and
  fall back to `proxy.corsfix.com` if the primary proxy returns an error, fixing the 403
  failure seen when downloading release assets.
## [0.9.0.160] - 2026-04-25

## [0.9.0.159] - 2026-04-24

### Changed

- **Infrared: quick-remote button grid now automatically uses portrait (remote-control) orientation** — TV, AC, Audio, Projector, Fan and LED quick-remote grids now switch to portrait mode on entry and restore the previous orientation on exit. The grid layout adapts dynamically to display dimensions: 2-column layout with correctly-sized cells in portrait (64×128), and the category's original layout in landscape. File-browser screens (Right: browse device) temporarily switch to landscape while the list is shown.
## [0.9.0.158] - 2026-04-24

### Fixed

- **Web Updater: switch CORS proxy from corsproxy.io to corsfix.com** — corsproxy.io requires a paid subscription when requests originate from GitHub Pages, causing firmware downloads to fail with a 402 error. Replaced with corsfix.com, a free CORS proxy that works from GitHub Pages with no account or cost required. Closes #253.
## [0.9.0.157] - 2026-04-23

### Added

- **Sub-GHz SD assets: KeeLoq manufacturer key setup bundle** — Added `subghz_database/keeloq/`
  to the SD card assets package. Includes `keeloq_mfcodes.example` (commented format template
  and step-by-step key-extraction guide), `convert_keeloq_keys.py` (RocketGod toolkit output
  converter, bundled directly on the SD card for convenience), and `SubGHz/README.md`
  (top-level guide covering KeeLoq rolling-code replay setup and signal file attribution).
  The actual manufacturer keys remain the user's responsibility to extract from their own
  Flipper Zero via RocketGod's SubGHz Toolkit.
- **Web Updater: KeeLoq manufacturer keys install** — the Install card now has an optional
  "Install KeeLoq manufacturer keys" step. Select a `keeloq_keys.txt` file produced by
  RocketGod's SubGHz Toolkit; the browser converts it in real-time (no server involved)
  and writes the result to `SUBGHZ/keeloq_mfcodes` on the SD card, enabling automatic
  counter-mode replay of KeeLoq, Jarolift, and Star Line rolling-code `.sub` files.
## [0.9.0.156] - 2026-04-23

### Fixed

- **Infrared: fix category Quick Remote dead-ending with "No IR files found."**
  — When a category (TV Remote, AC Remote, Audio, Projector, Fan, LED) had no files
  in its expected IRDB subfolder AND no files at the `0:/IR` root, `browse_for_device()`
  showed a static error and returned — with no way for the user to navigate to files
  stored elsewhere on the SD card.  Replaced the dead-end `return false` with an
  `m1_file_browser` fallback (matching the "Browse IRDB" and "Learned" patterns from
  the previous fix) so the user can always navigate up and find their `.ir` files.
- **Web Updater: fix SD file existence probe and ZIP path safety** — replace FILE_READ-based
  existence check with FILE_LIST (single response frame, no SEQ-collision risk); cache
  per-directory listings to avoid redundant RPC round-trips; validate and normalize ZIP
  entry paths before SD writes (reject drive prefixes, `..` traversal, and leading slashes);
  use `subarray()` instead of `slice()` in write loop to avoid unnecessary buffer copies.
## [0.9.0.155] - 2026-04-23

### Added

- **Release retention policy** — after each successful release, old releases are automatically pruned according to a four-tier policy: up to 10 releases kept within the same major.minor.build group; up to 5 within the same major.minor group; up to 3 within the same major group; and on a new major version, the previous major is trimmed to the single most-recent release per distinct minor.build combination.

### Changed

- **Release retention Rule 4: group by minor.build instead of minor** — When a new major version is released, the pruning of the immediately preceding major now keeps the most recent release per distinct `[minor].[build]` combination rather than per distinct `[minor]` alone. This preserves more granular history when multiple build numbers exist within the same minor series.
## [0.9.0.154] - 2026-04-23

### Changed

- **Home/Splash screen: vertically center logo and text block** — The M1 Hapax logo and the three text lines are now vertically centered in the area below the status bar instead of being flush to the top. The logo is centered in the 52px available area (y=22), and the firmware version line (middle text) is aligned with the logo's vertical center.
## [0.9.0.153] - 2026-04-23

### Changed

- **Sub-GHz Read Raw: Momentum-aligned debounce and sample label** — After each signal
  burst in both the passive-listen (Start) and Recording states, a short debounce window
  (~800 ms, 4 × 200 ms ticks) of low-RSSI gap columns is pushed to the waveform so that
  successive signals are visually separated by empty space, matching Momentum Read Raw.
  The status bar shows an incrementing full-integer "N spl." label during recording
  (e.g. "18851 spl."), matching the exact Momentum format including the trailing period.
  A new `ok_circle_8x8` (⊙) icon is shown on the center-column button hint in all three
  states: "⊙ REC" (Start), "⊙ Stop" (Recording), "⊙ Send" (Idle) — matching Momentum's
  `⊙ Stop` button bar.  The state machine already implements Stop → Idle correctly;
  pressing OK during Recording stops the capture and transitions to Idle where Erase,
  Send, and Save actions become available.
## [0.9.0.152] - 2026-04-23

### Fixed

- **Sub-GHz Read Raw: RSSI spectrogram correctly pauses during silence** — in the Start state (before pressing REC) the RSSI graph cursor now freezes when the signal drops below the noise floor and only advances when a signal is present, matching Flipper/Momentum behaviour. The radio continues polling RSSI every 200 ms throughout so arriving signals are detected instantly. In Recording state the graph was already data-driven (cursor advances only when captured edges flush to the SD card), so the spectrogram and the saved file naturally correlate — no data is recorded or displayed during silent periods.
- **Sub-GHz Read Raw spectrogram UI improvements** — dashed horizontal threshold line (at the configured RSSI threshold) drawn across the waveform area as a permanent visual reference; cursor-advancement detection in Start state now also uses that same configured threshold so the cursor begins scrolling at exactly the moment the signal crosses the visible line. Frequency and modulation are confirmed present in the inverted status bar; the dashed vertical cursor was already correctly aligned to the most-recent-edge position.
- **Sub-GHz Read Raw: honor saved RSSI threshold** — the dashed reference line and cursor-advancement gate in the Read Raw scene now both use the user-configured RSSI threshold (set in Sub-GHz Config) instead of a hardcoded −73 dBm constant, matching Momentum's behaviour.
## [0.9.0.151] - 2026-04-22

### Fixed

- **Infrared: fix "Learned" and Universal Remote showing file-not-found with no browse option**
  — `browse_directory()` dead-ended with no navigation when the target folder was empty or
  the user had not yet copied IR files to the SD card.  Replaced with `ir_browse_with_fb()`,
  a wrapper around the stock Monstatek `m1_file_browser`, which always shows a ".." entry
  so the user can navigate up to `0:/IR/` or the SD card root to find files elsewhere.
  — `Infrared > Universal Remote > Browse IRDB` and `> Learned` both now use the consistent
  `m1_file_browser` approach (matching the Sub-GHz, BadBT, and other module patterns).
  — `Infrared > Replay` continues to open the Learned directory directly but now uses the
  same `m1_file_browser` approach, eliminating the dead-end when no learned files exist yet.
## [0.9.0.150] - 2026-04-22

### Fixed

- **Sub-GHz Read: fix frequency hopper display stuck at 315 MHz** — The hopper frequency display was permanently stuck at the first preset (315 MHz for NA/ASIA/OFF regions) while hopping. The hopper tick was driven solely by the 200 ms queue timeout, but RF noise at 315/433 MHz keeps the event queue continuously non-empty, preventing the timeout from ever firing. Replaced the queue-timeout hopper tick with a `HAL_GetTick()`-based 200 ms timer that advances the hopper regardless of queue activity.
## [0.9.0.149] - 2026-04-22

### Changed

- **Code quality: heap-allocation init functions now call deinit at entry** — `m1_sdm_memory_init()`, `sub_ghz_raw_samples_init()`, and `m1_fb_init()` each call their paired deinit as the very first statement, preventing a memory leak if init is called twice without an intervening deinit.
## [0.9.0.148] - 2026-04-22

### Changed

- **Home screen: clock moved to status bar, UTC offset label removed** — "HH:MM" local time is now drawn centered in the top status bar row (between the status icons and battery indicator), matching the user's configured timezone offset. The UTC offset label that previously appeared below the time has been removed. The logo and version text block shift up to fill the freed space.
- **WiFi: automatic NTP time sync on connect** — RTC is now synchronized via NTP immediately after any successful WiFi connection (from Scan+Connect or Saved Networks). The connection screen shows "Syncing time…" while the sync runs, then "Time synced" or "Time sync failed" before returning to the menu.
## [0.9.0.147] - 2026-04-22

### Added

- **WiFi Deauth: neddy299 ESP32 AT firmware v1.0.1 available** — The required
  ESP32-C6 deauthentication firmware (`AT+DEAUTH`, `AT+STASCAN`) is now
  publicly released at neddy299/esp32-at-monstatek-m1 v1.0.1.  Install via
  Settings → ESP32 Update → Download → Deauth ESP32 AT.  The preflight screen
  now shows actionable install guidance when the firmware is missing, and
  the attack state is only marked active when AT+DEAUTH returns OK.
## [0.9.0.146] - 2026-04-22

### Fixed

- **Sub-GHz: M1 native .sgh NOISE files now replay directly without conversion** — C3.12
  and SiN360 `.sgh` recordings previously failed with "Memory error" (error 5) when
  Emulate was chosen in Saved, because they were routed through the Flipper `.sub`
  converter which wrote a temp file and parsed it via `sub_ghz_raw_samples_init()`.
  M1 native NOISE files are now detected via `is_m1_native` (set during file load)
  and replayed directly with `sub_ghz_replay_datafile()`, bypassing the conversion
  entirely. The same direct-replay dispatch is applied in the Playlist scene via the
  new `flipper_subghz_probe()` header probe. The `sub_ghz_raw_samples_init()` CRLF
  assumption (`strlen(token) + 2`) is also fixed to scan past actual line terminators,
  so LF-only files from Linux-origin firmware builds stream correctly.
- **Sub-GHz: guard `sub_ghz_ring_buffers_init()` against double-allocation** — calling
  the function while buffers are already live no longer leaks the prior allocation;
  a preceding `sub_ghz_ring_buffers_deinit()` call ensures a clean slate and prevents
  heap fragmentation from triggering spurious "Memory error" (error 4) failures.
## [0.9.0.145] - 2026-04-22

### Fixed

- **Sub-GHz: fixed reboot when saving a captured signal as .sgh or .sub** — `flipper_subghz_signal_t`
  contains a 16 KB `raw_data[8192]` array that was being allocated on the FreeRTOS task stack in
  four save-path functions (`subghz_save_history_entry`, `scene_on_enter` in the Save Name scene,
  `sub_ghz_add_manually_transmit`, and the Bind Wizard save helper).  The 16 KB stack frame
  overflowed the task stack and caused an immediate reboot before any file could be written.
  Fixed by adding lightweight `flipper_subghz_save_key()` and `flipper_subghz_save_m1native_key()`
  helpers that write a parsed/key signal directly from its decoded fields (frequency, protocol,
  bit_count, key, te) without requiring a `flipper_subghz_signal_t` at the call site at all.
  This approach (writing directly from decoded values rather than through an intermediate struct)
  matches how Flipper/Momentum firmware serializes decoded signals, and costs zero extra BSS —
  the large `raw_data[]` buffer is only needed when loading RAW files in the Saved scene, where
  it is already correctly managed as a file-scope static (`saved_signal`).
## [0.9.0.144] - 2026-04-21

### Fixed

- **Sub-GHz Frequency Analyzer: two-stage Momentum-style scan** — Adopted the same
  two-stage algorithm used by Momentum/Flipper firmware. Stage 1 (coarse) scans the
  preset frequency table (~25 entries per band, ~50 ms) instead of a linear MHz sweep,
  guaranteeing exact known frequencies like 433.920 MHz and 330.000 MHz are always
  checked. Stage 2 (fine) sweeps ±300 kHz at 20 kHz step around the coarse peak
  (~30 steps, ~60 ms) when a signal exceeds the threshold, providing sub-20-kHz
  accuracy for any signal — including non-preset frequencies. Total scan cycle
  ≈ 110 ms vs the previous 3.9 s linear sweep. Fixes: 330 MHz not detected in the
  300 MHz band, and 433.92 MHz incorrectly shown as 434.00 MHz.
## [0.9.0.143] - 2026-04-21

### Fixed

- **Sub-GHz RSSI Meter: anchored "dBm" labels** — The "dBm" unit label now stays at a
  fixed pixel position for both the current and peak readings. Previously the label
  shifted horizontally as the numeric value changed digit count (e.g. -9 → -100).
  All five display elements (current value, "dBm", "Pk:", peak value, "dBm") are now
  drawn at independent, fixed X coordinates.
## [0.9.0.142] - 2026-04-21

### Changed

- **Sub-GHz Read: frequency display cycles unconditionally when hopping** — The hopper now advances to the next frequency on every 200 ms tick regardless of RSSI level, so the status bar always visually cycles through the hopper frequencies. Previously the hop was RSSI-gated and the display could get stuck on one frequency if the ambient noise floor was above the threshold.
- **Sub-GHz Read Raw: Hopping option hidden from Config** — The Hopping setting is no longer shown in the Config screen when accessed from Read Raw, since frequency hopping is not applicable during raw capture. Hopping continues to work normally in the Read (protocol decode) scene.

### Fixed

- **IR and Sub-GHz databases now included in GitHub releases** — added `SD_Assets.zip`
  to every release artifact.  Extracting this archive to the root of the SD card
  places `IR/` (1,412 IR remote files) and `SubGHz/` (313 signal files + playlists)
  in the correct locations so **Infrared → Saved**, **Infrared → Universal Remote**,
  **Sub-GHz → Saved**, and **Sub-GHz → Playlist** work immediately after flashing
  without any manual file copying.
## [0.9.0.141] - 2026-04-21

### Added

- **Sub-GHz: add 319.50 MHz frequency preset** — Magellan/GE/Interlogix security sensors (common in North American installations) operate at 319.5 MHz. The preset was missing from the frequency list, making it impossible to receive these signals or verify Flipper-emulated Magellan .sub files. 319.50 MHz is now selectable in the Sub-GHz Read/Read Raw/Config scenes. The Magellan protocol flags have also been corrected from 433 MHz-only to include the 315 MHz band, so the protocol appears in Add Manually at both 315 and 433 MHz.
- **Sub-GHz: host-side unit tests for frequency preset table** — extracted the Sub-GHz frequency preset table from `m1_sub_ghz.c` into a hardware-independent module (`m1_csrc/subghz_freq_presets.c/.h`) and added `tests/test_subghz_freq_presets.c` with 13 tests enforcing: array length matches `SUBGHZ_FREQ_PRESET_COUNT`, custom sentinel equals count, default index points to 433.92 MHz, all presets within SI4463 operating range, sorted ascending, no duplicates, non-null labels, and regression guards for 319.5 MHz / 315.0 MHz / 433.92 MHz / 868.35 MHz. Also added a protocol-band-vs-preset coverage test to `test_subghz_registry.c` that verifies known protocol operating frequencies are present in the preset table — future protocol ports that omit a required frequency will fail CI.

### Changed

- **Sub-GHz Read: frequency hopper is now region-aware** — The hopper used by the
  Read scene now selects its 6 dwell frequencies based on the user's ISM Region
  setting (Sub-GHz → Config → Region) rather than using a single global list.
  North America hops 315/345/390/433.92/434.42/915 MHz; Europe hops the SRD 433
  cluster and 868 MHz; Asia/APAC adds 330/345 MHz gate-remote frequencies; Region
  Off uses a wide cross-region fallback covering every major global band.
  No settings UI change is needed — the existing Region selector already controls
  the behaviour.
- **Documentation: Sub-GHz New Protocol Checklist** — added mandatory agent checklist to CLAUDE.md that prevents "missing frequency preset" bugs when porting new protocols from Flipper/Momentum. Covers frequency preset audit, band flag audit, Flipper vs M1 clock/frequency distinction, and required test commands. Motivated by the Magellan/GE 319.5 MHz bug.
## [0.9.0.140] - 2026-04-21

### Fixed

- **Sub-GHz Read Raw: replace Start-state sine wave with static empty waveform frame** — Start state now shows a completely static waveform frame (matching Flipper/Momentum Read Raw). No animation of any kind is shown until REC is pressed; the RSSI spectrogram and cursor only appear once recording has begun and actual RF edges are captured.
## [0.9.0.139] - 2026-04-21

## [0.9.0.138] - 2026-04-21

### Changed

- **Documentation: README and ARCHITECTURE cleanup** — Clarified that qMonstatek is a
  community-maintained companion app (not a Hapax project); removed redundant standalone
  flashing method in favour of the Web Updater and DFU sections; removed stale bedge117/M1
  cross-reference from the highlights table; synced Sub-GHz protocol count in ARCHITECTURE.md.

### Removed

- **Sub-GHz: removed non-functional 150/200/250 MHz bands** — The Si4463 radio
  config and antenna matching network on the M1 are designed for 300–928 MHz.
  The 150/200/250 MHz band options were initialising the radio with the 300 MHz
  config and retuning the VCO, which does not produce correct output at those
  frequencies. The bands have been removed from the firmware UI, the spectrum
  analyser sweep presets, and the README.
## [0.9.0.137] - 2026-04-20

### Added

- **Sub-GHz: Bind New Remote wizard** — new guided wizard for creating and binding
  brand-new rolling-code remotes to receivers directly from the M1.  Accessible via
  Sub-GHz → Bind Remote (13th menu item).  Supported protocols (all have
  `SubGhzProtocolFlag_PwmKeyReplay` — bind once, replay forever from Saved):
  CAME Atomo 433, Nice FloR-S 433, Alutech AT-4N 433, DITEC GOL4 433,
  KingGates Stylo4k 433.  The wizard generates an entropy-seeded random
  key, saves the `.sub` file to `0:/SUBGHZ/`, then walks the user
  through the receiver-side binding steps with optional countdown timers and inline
  one-press TX at each transmit step.  The generated file is immediately replayable
  from Sub-GHz → Saved with full counter-increment logic.
## [0.9.0.136] - 2026-04-20

### Added

- **Sub-GHz: Acurite 5n1 weather station decoder** — Added decoder for Acurite 5-in-1 weather transmitters (64-bit OOK PWM, 433.92 MHz). Flipper `.sub` files with `Protocol: Acurite_5n1` are now recognised and displayed. Validates the 7-bit checksum; decodes both message types (0x31: wind/rain, 0x38: wind/temperature/humidity).
- **Sub-GHz Config: configurable hopper RSSI threshold** — A new "RSSI Thresh" row in the Sub-GHz Config screen lets the user choose the hopping threshold between −50 and −100 dBm (5 dBm steps; default −70 dBm, matching Flipper). The value is persisted in `settings.cfg` as `subghz_rssi_threshold=`. Previously the threshold was hardcoded at −70 dBm.
- **Sub-GHz Config: custom frequency entry** — A "Custom" option (index 62) has been added after the 62 standard frequency presets. Selecting it and pressing OK opens the virtual keyboard to type a frequency in MHz (e.g. `433.92`). The value is validated to the SI4463 operating range (300–930 MHz) and persisted in `settings.cfg` as `subghz_custom_freq=`. This closes the last meaningful UX gap vs Flipper's frequency config screen.
- **Sub-GHz Playlist: inter-signal delay support** — Playlist `.txt` files now support `# delay: <ms>` comment directives (e.g. `# delay: 500`). When present, the player waits the specified number of milliseconds between signals. Compatible with UberGuidoZ and RocketGod playlist collections that rely on inter-signal gaps to avoid double-triggering devices. Delays are per-entry and are applied after the preceding signal transmits. Valid range: 0–60000 ms.
- Documentation: **Sub-GHz Emulation Status reference** — new
  `documentation/subghz_emulation_status.md` tracking every Dynamic protocol's
  emulation capability, blocking reason, and research pointers for future work.
- **Sub-GHz Remote** — New "Remote" scene in the Sub-GHz menu. Load a `.rem` manifest file that maps the five hardware buttons (UP / DOWN / LEFT / RIGHT / OK) to individual `.sub` signal files. Pressing a mapped button fires that signal immediately, making the M1 act as a multi-button RF remote control. Manifest format is plain text with `up:`, `down:`, `left:`, `right:`, and `ok:` directives pointing to `.sub` paths; Flipper-style `/ext/subghz/` paths are remapped automatically. This is a Momentum-parity feature not present in upstream Monstatek firmware.

### Changed

- **Sub-GHz: larger RAW offline-decode buffer** — `FLIPPER_SUBGHZ_RAW_MAX_SAMPLES` increased from 2048 to 8192 samples. The offline decode path (Saved scene) can now handle real-world Flipper captures of garage doors, TPMS bursts, and security sensors without truncation.

### Fixed

- **Battery: voltage-based SoC correction for miscalibrated fuel gauges** — When
  the BQ27421 fuel gauge reports 0% (or ≤5%) state of charge but the measured
  battery voltage indicates meaningful charge remains (above the configured
  terminate threshold), a piecewise-linear voltage-to-SoC estimate is applied
  as a floor.  This prevents the "Asian M1" hardware variant — where the device
  stays powered and fully functional at a reported 0% — from incorrectly blocking
  firmware updates that require ≥25% battery.
- **Tests: add missing CI path filters for NFC and Esp_spi_at** — `test_nfc_poller`
  (sources in `NFC/`) and `test_esp_queue` (sources in `Esp_spi_at/`) were not
  triggering on CI when their source directories changed. Added `NFC/**` and
  `Esp_spi_at/**` to the `tests.yml` path filter. Also documented the CI path
  filter maintenance rule in `DEVELOPMENT.md` and `CLAUDE.md` so future agents
  keep the filter in sync when adding new tests.
- Documentation: Fixed `python3` snippet in `CLAUDE.md` Quick audit section — switched from `python3 -c "..."` (indented code caused `IndentationError`) to `python3 - <<'PY' ... PY` heredoc style and corrected the regex backslash escaping accordingly.
- **Tests: fix lfrfid_manchester test infrastructure** — correct `lfrfid_evt_t` stub
  to use `uint16_t edge` matching the production struct; add `lfrfid/**` to the
  `tests.yml` CI path filter so changes to LFRFID source files automatically
  trigger the unit test suite.
## [0.9.0.134] - 2026-04-20

### Changed

- **Sub-GHz: Frequency Analyzer overhaul** — Rewrote `sub_ghz_frequency_reader()` to match
  Momentum's frequency-analyzer UX. Fixes the incorrect "Frequency Reader" title. Now
  continuously sweeps a user-selected ISM band (300-316 / 387-464 / 779-928 MHz) each pass
  and reports the peak-signal frequency with a live RSSI bar graph. New controls: L/R cycles
  the scan band, UP/DOWN adjusts the detection threshold (−50…−100 dBm in 5 dBm steps), OK
  toggles hold/resume (freezes the displayed frequency), and BACK exits. Threshold marker is
  drawn over the RSSI bar so the user can see at a glance whether the current signal crosses
  it. A brief buzzer pulse fires when a signal above threshold is detected. Cleanup now uses
  `radio_set_antenna_mode(ISOLATED)` + SI4463 sleep + `menu_sub_ghz_exit()`, matching the
  patterns used by the Spectrum Analyzer and Freq Scanner.
## [0.9.0.133] - 2026-04-20

### Added

- **Sub-GHz: RocketGod SubGHz Toolkit integration** — The `keeloq_mfcodes` manufacturer
  key store parser now accepts both the compact Flipper-compatible format
  (`HEX:TYPE:Name`) and the multi-line format exported by
  [RocketGod's SubGHz Toolkit](https://github.com/RocketGod-git/RocketGods-SubGHz-Toolkit)
  for Flipper Zero.  Users can copy the toolkit's `keeloq_keys.txt` directly to
  `SUBGHZ/keeloq_mfcodes` on the M1's SD card without a conversion step.  A new
  `scripts/convert_keeloq_keys.py` utility is also included for users who prefer the
  compact format.  The new `keeloq_mfkeys_load_text()` API enables host-side unit
  testing of the parser; 22 new C tests and 28 Python tests cover both format variants.
## [0.9.0.132] - 2026-04-20

### Added

- **Games/Splash: main splash screen shows current local time** — the back-button idle
  screen now displays the current time ("HH:MM") centered horizontally at the top of
  the screen.  When the user's UTC offset is non-zero (configured in Settings → LCD &
  Notifications → Local TZ), the offset label (e.g. "UTC+5") is shown underneath the
  time in a smaller font.  The M1 logo and version text block have been shifted down
  and centered horizontally to accommodate the time display without obscuring any
  existing content.

### Fixed

- **Games: World Clock — local timezone setting** — the world clock now uses the
  user's configured UTC offset (Settings → LCD & Notifications → Local TZ) to
  correctly derive world-zone times from local RTC time.  The Local page now
  displays the configured timezone label (e.g. "Local UTC+5").  The offset is
  persisted in `settings.cfg` as `clock_tz_offset` and survives reboots.
## [0.9.0.131] - 2026-04-20

### Fixed

- **Infrared: fix "Learned" and Universal Remote showing "file not found" with no browse option**
  — `Infrared > Replay` now goes directly to the Learned files browser instead of the
  full Universal Remote dashboard, so saved .ir files are immediately accessible.
  — Quick-remote categories (TV, AC, Audio, etc.) now fall back to browsing the full
  `0:/IR/` tree when the category subdirectory is empty, instead of showing a dead-end
  "No files found" message with no way to navigate.
  — Empty-directory messages are now context-sensitive: the Learned folder tells the user
  to use the Learn screen; other empty folders tell the user where to copy .ir files.
## [0.9.0.130] - 2026-04-20

### Added

- **Sub-GHz: KeeLoq counter-mode rolling-code replay** — KeeLoq, Jarolift (Flipper
  format), and Star Line signals can now be replayed from Flipper `.sub` files when
  the manufacturer master key is present in `0:/SUBGHZ/keeloq_mfcodes` on the SD
  card.  The M1 derives the per-device key via Normal or Simple Learning, increments
  the 16-bit counter in the encrypted hop word using the full 528-round KeeLoq NLFSR,
  re-encrypts, and retransmits.  Export the keystore from a Flipper Zero using
  RocketGod's SubGHz Toolkit app.  The `Manufacture:` field in `.sub` files is now
  parsed so the correct master key is selected automatically.
## [0.9.0.129] - 2026-04-20

### Changed

- **Display: legacy submenu menus now honour user text-size preference** — `m1_gui_submenu_update()` (used by NFC and RFID action menus) now uses the font-aware helpers `m1_menu_max_visible()`, `m1_menu_item_h()`, and `m1_menu_font()` instead of a hardcoded 4-row / 16 px layout, so all menus in the system respond correctly to Settings → LCD & Notifications → Text Size.
## [0.9.0.128] - 2026-04-20

### Added

- **Sub-GHz: persist radio config across sessions** — frequency, modulation, hopping, sound, and TX power settings are now saved to `settings.cfg` when the Config screen is exited. On next launch the Sub-GHz app restores the last-used values instead of resetting to defaults.
## [0.9.0.127] - 2026-04-20

### Fixed

- **Sub-GHz RSSI Meter: fixed dBm/Pk label shift** — "Pk:" label is now drawn at a
  fixed pixel position so it no longer shifts left/right as the current RSSI value
  changes width. Refresh rate reduced from 20 Hz to ~6 Hz so the values are stable
  and easy to read.
## [0.9.0.126] - 2026-04-20

### Changed

- **Sub-GHz: ⚠ Migration note — Sub-GHz files saved before v0.9.0.124 must be recaptured** —
  Any `.sub` or `.sgh` signal file that was **saved by the Hapax firmware itself** in a
  build earlier than v0.9.0.124 contains a zeroed key value (`Key: 00 00 00 00 00 00 00 00`)
  and a missing frequency field. These files will load and display without error, but
  **emulation will fail silently** because the key that drives the OOK PWM waveform is zero.
-   **Root causes (both fixed in v0.9.0.124):**
-   1. The legacy save path (`subghz_save_history_entry`) did not copy the decoded key into
     the signal struct before writing it to disk — the key was always written as 0x0.
  2. The frequency field was empty because `snprintf("%.2f MHz", ...)` is a no-op under
     `--specs=nano.specs` (newlib-nano) without the `-u _printf_float` linker flag.
-   **Who is affected:**
  - Files captured and saved using **any Hapax build prior to v0.9.0.124**.
-   **Who is NOT affected:**
  - `.sub` / `.sgh` files saved by **C3.12, SiN360, or stock Monstatek v0.8.0.x** firmware —
    those files carry the correct key value and load/emulate correctly on Hapax v0.9.0.124+.
  - Files from the bundled **`subghz_database/`** signal library — these are pre-validated
    Flipper `.sub` format files and are unaffected.
-   **Action required:** Delete all `.sub`/`.sgh` files saved by Hapax before v0.9.0.124
  and recapture the signals using v0.9.0.124 or later. The new save path writes the correct
  key, bit count, TE, and frequency every time.

### Fixed

- **Sub-GHz: frequency display now shows correctly on device** — The frequency value (e.g.
  "433.92 MHz") was blank in the Signal Info screen, Decode Results detail, hopper status
  bar, and Receiver Info screen because `%.2f` format is not supported by newlib-nano
  (`--specs=nano.specs`) without `-u _printf_float`. All four sites now use integer
  arithmetic formatting (`%lu.%02lu MHz`) so frequency always renders correctly.
## [0.9.0.125] - 2026-04-20

### Fixed

- **ESP32 OTA / M1 FW Download: auto-upgrade stale `fw_sources.txt`** — Users who upgraded from an older Hapax build that predates the ESP32 OTA download feature (or the category system) would see "No ESP32 sources / Check fw_sources.txt" immediately. The downloader now detects this by regenerating `fw_sources.txt` with current defaults on the first "no sources" result, then retrying — making the ESP32 and M1 firmware download screens work out-of-the-box after an upgrade without any manual SD card edits.
- **Web Updater: fix CORS policy block on firmware download** — The web updater was blocked by the browser's CORS policy when trying to download firmware binaries directly from GitHub's CDN (`objects.githubusercontent.com`), which does not send `Access-Control-Allow-Origin` headers. Release asset downloads are now routed through the corsproxy.io CORS proxy, resolving the `ERR_FAILED` / "CORS policy" error in the browser console. The GitHub API calls (release listing) are unaffected — they already respond with correct CORS headers and are not proxied. Closes #251.
- **Web Updater: SHA-256 verification + proxy notice** — After every firmware download (from GitHub releases or a local file), the web updater now computes and displays the SHA-256 hash of the binary in the log so users can optionally verify it against the GitHub release page. A calm informational note is also shown in the "Select Firmware" panel explaining that downloads are routed through the corsproxy.io CORS proxy (a widely-used open-source proxy) and linking to the release page for verification.
## [0.9.0.124] - 2026-04-20

### Fixed

- **Sub-GHz Read Raw: instant recording start and Flipper-compatible output** — Radio now
  starts in passive listen mode when entering the Read Raw scene, so pressing REC gives
  immediate response with no ~100ms delay (Flipper/Momentum pattern). Recorded files are
  saved as Flipper-compatible `.sub` files (`RAW_Data:` keyword with signed timing values,
  `Preset: FuriHalSubGhzPresetOok650Async` header) and can be opened directly in Magellan
  and other Flipper-ecosystem tools. The animated sine wave in Start state now runs
  continuously at ~5 fps to clearly signal the scene is ready to record.
## [0.9.0.123] - 2026-04-17

### Fixed

- **Sub-GHz: Save from read-history now respects save format setting** — `subghz_save_history_entry()` previously hardcoded `.sub` regardless of the user's configured save format. It now honours the Sub-GHz config setting and writes `.sgh` (M1 native) or `.sub` (Flipper) accordingly.
## [0.9.0.122] - 2026-04-17

### Fixed

- **Sub-GHz: 330 MHz emulation fixed for Asia region** — Added 322–348 MHz to the
  Asia ISM allowed band, enabling emulation of 330 MHz and 345 MHz gate/garage
  remotes common in APAC markets. Also fixed a display bug where the Sub-GHz
  saved-file replay screen incorrectly showed "emulating" when the ISM region
  check blocked the transmission; the function now exits cleanly after showing
  the "TX Blocked" message instead of entering the TX event loop.
## [0.9.0.121] - 2026-04-17

### Added

- **Sub-GHz Brute Force: Security+ 1.0 (Chamberlain) rolling-code mode** — Brute Force
  now supports Security+ v1 / Chamberlain as a counter mode: the ternary OOK two-sub-packet
  encoding is computed on-device from the counter value and transmitted via the existing raw
  TX path.  A new pure-C encoder module (`subghz_secplus_v1_encoder`) implements the
  argilo/secplus algorithm (MIT) adapted from Flipper Zero firmware (GPLv3) with 11 host-side
  unit tests.

### Changed

- **Sub-GHz: Replace string-based rolling-code replay exclusion with `SubGhzProtocolFlag_PwmKeyReplay`** — Dynamic protocols that use plain OOK PWM encoding (CAME Atomo, CAME TWEE, Nice FloR-S, Alutech AT-4N, KingGates Stylo4k, Scher-Khan Magicar/Logicar, Toyota, DITEC_GOL4) are now explicitly marked replayable via a registry flag instead of fragile name-string comparisons. Manchester-encoded protocols (FAAC SLH, Somfy Telis, Somfy Keytis, Revers_RB2, Star Line) that were previously silently accepted by the key encoder and would have produced invalid OOK output are now correctly rejected.

### Fixed

- **Frequency Analyzer: fix missing 330 MHz coverage** — The 315 MHz band was
  disabled (0 channel steps), leaving a gap between 320 MHz and 345 MHz. Enabled
  the band with 80 channel steps (250 kHz each), extending coverage from 315 MHz
  to 335 MHz and restoring detection of 330 MHz remote control signals.
## [0.9.0.119] - 2026-04-17

### Added

- **Sub-GHz: CC1101 FEC encode/decode utility** — imported and adapted the CC1101
  Forward Error Correction (FEC) algorithm from
  [SpaceTeddy/urh-cc1101_FEC_encode_decode_plugin](https://github.com/SpaceTeddy/urh-cc1101_FEC_encode_decode_plugin).
  Adds `Sub_Ghz/cc1101_fec.c` / `cc1101_fec.h`: a hardware-independent C module
  implementing the rate-1/2 Viterbi convolutional codec, 4-byte block interleaver,
  and CRC-16/IBM used by TI CC1101-based IoT sensors when their FEC feature is enabled.
  Enables the M1 to decode raw GFSK packets from CC1101-FEC devices in software.
  Covered by 26 host-side unit tests (encode/decode roundtrip, known vector, edge cases).
## [0.9.0.118] - 2026-04-17

### Added

- **Sub-GHz: FireCracker (CM17A) home-automation RF decoder** — decodes 40-bit
  CM17A packets (0xD5AA header + 16-bit data + 0xAD footer) on 310/433 MHz.
  Displays house code (A-P), unit number (1-16), and command (ON/OFF/DIM/BRIGHT).
  Ref: https://github.com/evilpete/flipper_toolbox/raw/refs/heads/main/subghz/firecracker_spec.txt
## [0.9.0.117] - 2026-04-17

### Added

- **Sub-GHz: Configurable save format** — Config screen now includes a "Save Format" option (Flipper `.sub` / M1 native `.sgh`). Decoded signals are saved in the chosen format; M1 native `.sgh` PACKET files are also fully supported for emulation via the Saved file browser.
## [0.9.0.116] - 2026-04-17

### Added

- **Infrared: ESL Tag Tinker** — IR-based tool for Pricer Electronic Shelf Label tags,
  inspired by github.com/i12bp8/TagTinker. Accessible via Infrared → ESL Tags.
  Features: broadcast page flip (pages 0–7), broadcast diagnostic screen, and
  targeted ping of a specific tag by 17-digit barcode. Uses the tag's native
  ~1.25 MHz PP4 carrier (TIM1_CH4N, PC5) with DWT cycle-accurate symbol timing
  scaled for the STM32H573's 250 MHz core clock.
## [0.9.0.115] - 2026-04-17

### Added

- **Sub-GHz: expanded protocol compatibility tests** — Added 13 new decoder
  roundtrip tests covering Princeton (24-bit, auto te-detect from pulse[2]/[3]),
  Holtek_HT12X (12-bit, 1:3 ratio), and Ansonic (12-bit, 1:2 ratio).  Added 18
  new registry validation tests verifying that all static AM protocols carry the
  Send and Save flags, weather/TPMS protocols carry no Send flag, dynamic
  (rolling-code) protocols carry no Send flag, all decodable protocols have
  min_count_bit_for_found > 0, and all AM protocols declare at least one
  frequency band.  Added presence tests for 12 Momentum-ported protocols
  (Magellan, Marantec24, Clemsa, Centurion, BETT, Legrand, LinearDelta3,
  CAME TWEE, Nice FloR-S, Elplast, KeyFinder, Acurite_606TX).
## [0.9.0.114] - 2026-04-17

### Fixed

- **Sub-GHz: fix three 300 MHz implementation bugs** — (1) `SUBGHZ_FCC_ISM_BAND_310_000`
  was incorrectly defined as `300.00001` (copy-paste error); corrected to `310.00001` and
  updated all three ISM-band tables (NA/EU/Asia) to use `SUBGHZ_FCC_ISM_BAND_300_000` as
  the lower bound so 300 MHz frequencies remain within the allowed TX range. (2) Brute
  Force always initialised the radio at 433.92 MHz regardless of protocol; the "Linear"
  entry now correctly uses `SUB_GHZ_BAND_300` so 300 MHz is actually transmitted. (3)
  `SubGhzProtocolFlag_300` was missing from the protocol-flag enum; added it and tagged
  `Linear` and `LinearDelta3` with `F_STATIC_300`, and `Princeton` / `KeeLoq` with the
  new `F_STATIC_300_MULTI` / `F_ROLLING_300_MULTI` shorthands for RogueMaster feature
  parity.
## [0.9.0.113] - 2026-04-17

### Fixed

- **Sub-GHz Saved: M1 native .sgh files now show the action menu** — Files recorded with C3.12 (fw 0.8.x) or SiN360 (fw 0.9.x) and saved in M1 native `.sgh` format could not be opened from the Saved scene: selecting a file went straight back to the Sub-GHz menu instead of showing the Emulate/Info/Rename/Delete action menu. Root cause: `flipper_subghz_load()` only accepted Flipper `.sub` format versions "1" and "2"; M1 native files use the firmware version string (e.g. "0.8", "0.9") which the version check rejected. Fixed by saving the `Filetype:` value before reading the `Version:` line, then routing M1 native files (identified by "M1 SubGHz" in the filetype) through dedicated `m1sgh_parse_raw()` / `m1sgh_parse_packet()` body parsers. RAW `.sgh` pulse data is now also parsed for offline protocol decode (unsigned M1 durations are converted to alternating-signed Flipper-style samples).
## [0.9.0.112] - 2026-04-17

### Fixed

- **Sub-GHz Magellan decoder: fix inverted bit polarity and header skip** — The Magellan decoder
  incorrectly delegated to the generic OOK PWM decoder which reads standard polarity
  (bit 1 = LONG HIGH + SHORT LOW). Magellan uses inverted polarity (bit 1 = SHORT HIGH + LONG LOW),
  so every decoded bit was wrong. The decoder also failed to skip Magellan's unique frame header
  (800µs burst + 12 toggles + 1200µs start bit) before reading data bits. Replaced the
  broken generic-PWM delegation with a dedicated Magellan decoder that correctly identifies the
  start bit and decodes bits with the proper inverted polarity. Verified with 16 roundtrip unit
  tests covering bare-data buffers, full-frame buffers, and representative real-world keys.
  Protocol analysis also confirmed that CAME 12-bit, GateTX 24-bit, and Nice FLO 12-bit
  encoder/decoder pairs use consistent standard OOK PWM polarity (no bugs found in those).
## [0.9.0.111] - 2026-04-16

## [0.9.0.110] - 2026-04-16

### Added

- **Settings: System Dashboard** — 3-page at-a-glance status display ported from
  dagnazty/M1_T-1000, accessible from Settings menu. Shows overview (date/time,
  battery, voltage, uptime), I/O (SD card, USB, ESP32 status), and system info
  (firmware version, active bank, orientation, buzzer/LED state).
## [0.9.0.109] - 2026-04-16

### Fixed

- **Sub-GHz: Fix Magellan protocol emulation and improve Flipper .sub compatibility** — Magellan KEY files (e.g. Gulf Star Marina alarm signals from issue #188) now transmit the correct waveform with proper preamble, start/stop bits, and inverted bit polarity matching Flipper Zero's encoder. Protocol name lookup is now case-insensitive for better .sub file compatibility. Unknown protocols with a TE field in the .sub file now use a generic 1:3 OOK PWM fallback instead of failing.
## [0.9.0.108] - 2026-04-16

### Added

- **Games: Hex Viewer** — SD card hex/ASCII file viewer ported from
  dagnazty/M1_T-1000. Browse any file and view hex dump + ASCII preview
  with scroll navigation (UP/DOWN by row, LEFT/RIGHT by page, OK to
  browse another file). Accessible from Games menu.
## [0.9.0.107] - 2026-04-16

### Added

- **NFC: Poll profile support** — added `nfc_poll_profile_t` enum with
  `NFC_POLL_PROFILE_NORMAL` (all technologies) and `NFC_POLL_PROFILE_FAST_A`
  (NFC-A only with shorter 220ms discovery window) modes, plus
  `nfc_poller_set_profile()` / `nfc_poller_get_profile()` accessors.
  Ported from dagnazty/M1_T-1000.
## [0.9.0.106] - 2026-04-16

### Added

- **Games: World Clock utility** — standalone clock display with local time
  + 4 world time zones (UTC, UTC+1, UTC+5, UTC+9). Large digit display,
  leap year handling, weekday display. Pages through zones with LEFT/RIGHT.
  Ported from dagnazty/M1_T-1000 with pure logic extracted to
  m1_clock_util.c/h and host-side unit tests.
## [0.9.0.105] - 2026-04-16

### Added

- **CI: Auto-merge main into agent branches** — New `update-branches.yml`
  GitHub Actions workflow that triggers on every push to `main` and
  automatically merges main into all active `copilot/*` branches, keeping
  long-running agent branches up-to-date and reducing merge conflicts.

### Changed

- **Changelog fragment system** — Replaced direct CHANGELOG.md editing with
  fragment files in `.changelog/` to eliminate merge conflicts when multiple
  branches are in flight.  CI assembles fragments at release time.  Documented
  the workflow in DEVELOPMENT.md and CONTRIBUTING.md for human contributors.
## [0.9.0.104] - 2026-04-16

### Added

- **GPIO: USB-UART Bridge** — Momentum-style USB-to-serial adapter using
  USART1 (PA9 TX / PA10 RX) on J7 header and USB CDC virtual COM port.
  Features configurable baud rate (9600–921600, LEFT/RIGHT to cycle),
  on-screen scrolling terminal with ASCII and HEX display modes (OK to
  toggle), and bidirectional USB↔UART data forwarding via the existing VCP
  task infrastructure.  Debug logging is automatically suppressed during
  bridge operation to prevent UART data corruption.

## [0.9.0.103] - 2026-04-16

### Added

- **IR Universal Remote: Custom Remote Builder** — New "Create Remote" entry in
  the Universal Remote dashboard.  Users choose a template (TV / AC / Audio /
  Custom), then assign each button slot a signal via:
  - **Learn** — capture a live IR signal from a physical remote (point-and-press);
  - **Browse IRDB** — browse `.ir` files in the IRDB tree and pick from the
    commands currently listed by the browser UI;
  - **Skip** — leave the slot unmapped.
  Assigned slots display a 7-character truncated label.  After editing all slots,
  pressing RIGHT opens the virtual keyboard to name the file; the remote is saved
  to `0:/IR/Custom/<name>.ir` using the existing `flipper_ir_write_header()` /
  `flipper_ir_write_signal()` primitives.  Custom remotes are accessible via
  "Browse IRDB" → Custom/.
- **IR infrared_capture_one_signal()** — New exported function in `m1_infrared.c`
  that initialises the IR decoder, captures exactly one signal from a physical
  remote, displays the result briefly, and returns the `IRMP_DATA` to the caller.
  Used by the custom remote builder for in-builder signal learning.

## [0.9.0.102] - 2026-04-15

### Added

- **IR Universal Remote: IRDB Search** — New "Search" option on the Universal
  Remote dashboard (between Browse IRDB and Learned). Type a brand, model, or
  filename fragment using the virtual keyboard; the firmware walks all 3 levels
  of the IRDB tree (category → brand → device) and displays up to 16 matching
  `.ir` files in a scrollable list. Selecting a result opens its command list
  and records it in Recent history. Search results list uses font-aware helpers
  (`m1_menu_font()`, `m1_menu_item_h()`) to respect user text size settings.

### Changed

- **Documentation: Text size compliance for imports** — Added agent instructions
  to CLAUDE.md and `documentation/flipper_import_agent.md` requiring all imported
  features with scrollable lists to use the Hapax font-aware helpers
  (`m1_menu_font()`, `m1_menu_item_h()`, `m1_menu_max_visible()`, `M1_MENU_VIS()`)
  as a blocking merge requirement. Neither Flipper nor upstream Monstatek have
  user-configurable text size — every imported UI must be adapted.

## [0.9.0.101] - 2026-04-15

### Added

- **Infrared: Universal Remote quick-access remotes** — Momentum-style category
  quick-remotes (TV, AC, Audio, Projector, Fan, LED) accessible directly from
  the Universal Remote dashboard.  Each category opens a visual button grid
  with labeled buttons arranged like a real remote (e.g., Power, Vol+/−, Ch+/−,
  Mute, OK, Menu for TV).  Navigation with D-pad, OK sends the highlighted
  command.  First launch prompts user to select a brand/device from IRDB;
  subsequent launches load the last-used device instantly.  RIGHT button
  allows switching to a different device file.
- **Infrared: Brute-force power scan** — Iterate through all known power codes
  from the Universal_Power.ir file for a category (TV, Audio, Projector, Fan).
  Shows progress with brand name and progress bar.  User presses OK when
  device responds.  Accessible via LEFT button from any category quick-remote.
- **Infrared: Per-function universal IR files for TV** — Added
  Universal_Vol_up.ir, Universal_Vol_dn.ir, Universal_Mute.ir,
  Universal_Ch_next.ir, and Universal_Ch_prev.ir covering 19 major TV brands
  each (Samsung, LG, Sony, Philips, Panasonic, Vizio, TCL, Hisense, Toshiba,
  Sharp, JVC, Insignia, Roku, Fire TV, plus NEC/RC5/RC6 generics).

## [0.9.0.100] - 2026-04-15

## [0.9.0.99] - 2026-04-15

### Fixed

- **Firmware Download: Hapax source showing only 1 release** — Increased the
  GitHub API response buffer from 12 KB to 32 KB to accommodate Hapax releases
  which have 4 assets each (~5.5 KB of JSON per release vs ~3 KB for single-asset
  sources like C3).  Also fixed `http_get()` to detect silent buffer truncation
  and made the release parser handle truncated responses gracefully by showing
  whatever complete releases fit rather than an error.
- IR Universal Remote: exiting the dashboard with "Remote Mode" active no longer
  leaves the entire device stuck in portrait (90°) orientation.  The original
  screen orientation is now saved on entry and restored on exit.

## [0.9.0.98] - 2026-04-15

### Added

- **Sub-GHz: Momentum-compatible frequency list** — Expanded the frequency
  preset list from 17 to 62 entries, matching the Momentum firmware's default
  Sub-GHz frequency list. Adds coverage for 330 MHz (common Asian gate remotes),
  300–350 MHz band (27 presets), 387–468 MHz band (25 presets including full
  LPD433 range), and 779–928 MHz band (10 presets including 868 EU ISM
  variants). Hopper frequencies also updated to match Momentum defaults.

## [0.9.0.97] - 2026-04-15

### Fixed

- Config menus (Sub-GHz Config, LCD & Notifications settings): colon at end of
  label no longer abuts the value text in medium and large font modes.  Value
  x-position is now computed dynamically from the widest label in the current
  font instead of using a hardcoded pixel offset.

## [0.9.0.96] - 2026-04-15

### Changed

- **Documentation: ST-Link as primary debugger reference** — Release notes and
  hardware docs now reference ST-Link instead of J-Link as the primary SWD
  debugger, matching the standard STM32 development workflow. J-Link remains
  listed as an alternative where appropriate (VSCode debug configs, README).
- **VSCode: dynamic ELF path in debug configs** — All three debug
  configurations in `launch.json` (ST-Link IDE, ST-Link VSCode, J-Link) now
  use `${command:cmake.launchTargetPath}` instead of a hardcoded
  `MonstaTek_M1_v0800.elf` path, matching the pattern already used by the
  CubeProg flash tasks. Removed the stale `projectName` field.
- **J-Link flash script updated** — `scripts/program.jlink` now references the
  default source-tree Hapax build output (`M1_Hapax_v0.9.0.1.bin`) with
  comments documenting the version coupling to `m1_fw_update_bl.h`.

## [0.9.0.95] - 2026-04-15

### Changed

- Documentation: added CI stamper safety rule to CLAUDE.md and GUIDELINES.md —
  the [Unreleased] heading must only appear once (as the actual heading);
  writing that exact heading string in body text risks the CI stamper matching
  body text instead of the real heading (caused corruption at v0.9.0.78–83)
- Documentation: updated GUIDELINES.md changelog instructions — corrected
  misleading guidance that said `[Unreleased]` was only for non-compilation
  changes; all new entries go under `[Unreleased]` and CI handles version
  promotion automatically
- CI: changelog stamp PRs now labeled `changelog-stamp` and excluded from
  auto-generated release notes via `.github/release.yml`; added instructions
  in CLAUDE.md and GUIDELINES.md that stamp PRs must not appear in changelogs
  or release notes

## [0.9.0.93] - 2026-04-15

### Changed

- **NFC: Range extender support aligned with Flipper Zero** — Updated the RFAL
  analog config table (`rfal_analogConfigTbl.h`) to match Flipper Zero's
  `furi_hal_nfc.c` init sequence (stock and Momentum are identical here).
  Settings that now match Flipper: enable external load modulation (`lm_ext`),
  enable internal load modulation (`lm_dri`), disable overshoot/undershoot
  protection across all Poll NFC-A TX bitrates (106/212/424/848).  Intentional
  deviations from Flipper for maximum extender range: field activation thresholds
  lowered to 75mV (Flipper uses 105mV), deactivation rfe threshold lowered to
  25mV (Flipper uses 75mV), regulator forced to manual max voltage (Flipper
  auto-calibrates).  Also boost regulator voltage to max in `ReadIni()` and
  reduce polling interval from 1000ms to 500ms.  All range-extender-sensitive
  settings are now in the RFAL analog config table so they persist through
  `rfalSetMode()` / bitrate changes.
- **Documentation**: Added human-facing documentation for preferred patterns
  (UI/Button Bar Rules, Font-Aware Menu Implementation, Hardware State
  Management) to `DEVELOPMENT.md`, `.github/GUIDELINES.md`, and
  `.github/CONTRIBUTING.md`.  These patterns were previously documented only
  in `CLAUDE.md` (agent instructions).
- **Documentation**: Added button model and button-to-column mapping rule
  to `DEVELOPMENT.md`, `CLAUDE.md`, `.github/GUIDELINES.md`, and
  `m1_subghz_scene.h`.  Button bar columns must correspond to physical
  buttons (LEFT=LEFT, CENTER=OK, RIGHT=RIGHT).  Identified two existing
  violations in the migration backlog (`m1_subghz_scene_read.c`,
  `m1_subghz_scene_receiver_info.c`).

### Fixed

- **Sub-GHz Read scene button bar**: Fixed button-to-column mapping — moved
  `↓Config`/`↓Save` (DOWN actions) from CENTER to LEFT column, moved
  `Listen`/`Info`/`View` (OK actions) from RIGHT to CENTER column.  Also
  removed misleading `↓Config` label in history view (DOWN scrolls there).
- **Sub-GHz Receiver Info button bar**: Fixed button-to-column mapping — moved
  `↓Save` (DOWN action) from CENTER to LEFT column, moved `Send` (OK action)
  from RIGHT to CENTER column.
- **BLE Spam mode menu**: Converted hardcoded `MENU_ROW_H 9` to font-aware
  helpers (`m1_menu_item_h()`, `m1_menu_font()`, layout constants from
  `m1_scene.h`).  Menu now respects the user's text size setting.
- **IR Universal Remote dashboard**: Converted hardcoded `DASHBOARD_ITEM_HEIGHT`
  and `DASHBOARD_START_Y` to font-aware helpers.  Added scrollbar.  Dashboard
  now respects the user's text size setting.

## [0.9.0.91] - 2026-04-15

### Changed

- **NFC: Boost power and polling rate for range extender support** — Configure the
  ST25R3916 NFC frontend after RFAL init for improved range-extender compatibility,
  modelled after Flipper Zero's `furi_hal_nfc.c` init sequence. Changes reflected in
  this PR include boosting regulated voltage to maximum (`rege=0x0F`, `reg_s=1`),
  enabling external load modulation (`lm_ext`), lowering field detection thresholds
  for extended coupling distances, and reducing polling interval from 1000ms to
  500ms. During polling, the ST25R3916 poller bitrate path reapplies
  `CHIP_POLL_COMMON`, but does not rerun `CHIP_INIT`, so post-init `lm_ext` and
  field-threshold adjustments generally persist rather than being broadly reset by
  RFAL polling. These changes improve NFC range-extender support and overall NFC read
  responsiveness.
- **Read Raw scene rebuilt to match Momentum firmware workflow** — Complete rewrite of
  the Sub-GHz Read Raw scene with three distinct states (Start → Recording → Idle) and
  a Momentum-aligned button bar that correctly maps physical buttons to display columns
  (LEFT=Config/Erase, OK=REC/Stop/Send, RIGHT=Save).  Key improvements:
  - **Button bar fixed**: Eliminated the mismatched `↓Config` in center / `OK:Rec` on
    right layout.  All three button bar columns now correspond to their physical buttons
    (LEFT column ← LEFT button, CENTER column ← OK button, RIGHT column ← RIGHT button).
  - **Post-recording actions**: After stopping a recording, users can now Send (replay
    the captured raw signal via OK), Save (rename with virtual keyboard via RIGHT), or
    Erase (delete and start over via LEFT) — matching Flipper/Momentum's Read Raw UX.
  - **BACK during recording stops (not exits)**: Pressing BACK while recording now stops
    the capture and transitions to the Idle state, preserving the recording.  Previously
    it would exit the scene entirely.
  - **Status bar cleaned up**: Eliminated the separate sample count and state indicator
    that competed for space.  Now shows a single combined string on the right side of the
    status bar (e.g. "REC 42k" during recording, "42k spl" after recording).
  - **Filename display**: After recording, the auto-generated filename is shown centered
    in the waveform area (matching Momentum's loaded-key display pattern).
  - **No more clipped text**: Long labels like "OK:Stop" and "OK:New" that extended past
    the 128px display edge are replaced with concise single-word labels in the correct
    column positions.
- Documentation updated across `README.md`, `ARCHITECTURE.md`, `DEVELOPMENT.md`,
  `CONTRIBUTING.md`, `GUIDELINES.md`, and the Web Updater documentation to
  highlight Hapax's unique GitHub-first development model — automated CI/CD
  builds, GitHub Releases, GitHub Pages Web Updater, automated testing, and
  transparent development all on GitHub.

## [0.9.0.90] - 2026-04-15

### Fixed

- **OTA firmware download "Bad response" error** — HTTP response headers arriving
  in fragments over SSL (common when the ESP32 delivers data in separate SSL records)
  caused `parse_http_headers()` to fail because the initial `tcp_recv()` did not
  contain the complete header block (`\r\n\r\n` terminator missing).  Added a header
  accumulation loop that reads additional data until headers are complete or timeout.
  Also separated the SPI working buffer used by `tcp_recv()` / `tcp_recv_available()`
  from the main `s_at_buf` so accumulated header data is not clobbered between reads.

## [0.9.0.88] - 2026-04-14

### Fixed

- **Home screen battery indicator now updates while idle** — the battery percentage
  and charging icon on the home screen (splash/welcome screen) previously showed a
  stale snapshot taken at the time the screen was last drawn.  The home screen now
  redraws its battery indicator every 1 second while the device is idle (reduced from
  2 s), and only when the battery level or charging state actually changed — matching
  Momentum firmware's conditional-refresh pattern.  This eliminates unnecessary redraws
  and reduces latency for charge-state changes appearing on screen.

## [0.9.0.87] - 2026-04-14

### Fixed

- **Web updater: Android "No compatible devices found"** — Added Android-specific
  troubleshooting panel with connection tips (USB OTG requirement, system permission
  dialog) and a "Grant USB Access" button that uses the WebUSB API to trigger
  Android's USB device permission dialog before the Web Serial port picker is shown.
  Improved error message when port selection fails on mobile to guide users through
  the permission flow.

- **OTA download: misleading error code when ESP32 deinit** — `http_get()` and
  `http_download_to_file()` previously returned `HTTP_ERR_NO_WIFI` for any
  `http_is_ready()` failure, even when the real cause was a deinitialized ESP32
  HAL (e.g. after `wifi_scan_ap()` exits).  Both functions now check WiFi and
  ESP32 readiness separately: `HTTP_ERR_NO_WIFI` when WiFi is not connected,
  `HTTP_ERR_ESP_NOT_READY` when the ESP32 HAL or SPI task is not initialized.
  Five additional regression tests added to `test_http_client_parse` covering
  the `http_readiness_status()` split-check logic.

- **OTA download: unnecessary ESP32 init/deinit when WiFi not connected** —
  `fw_download_start()` and `esp32_fw_download_start()` unconditionally called
  `m1_esp32_init()` / `esp32_main_init()` at entry, even when WiFi was not
  connected or `M1_APP_WIFI_CONNECT_ENABLE` was absent.  The block is now
  guarded with `#ifdef M1_APP_WIFI_CONNECT_ENABLE` and gated on
  `wifi_is_connected()`, so no hardware init/deinit side effects occur when the
  download will immediately fail the WiFi readiness check.

## [0.9.0.86] - 2026-04-14

### Fixed

- **OTA download: DNS error after WiFi connect** — `fw_download_start()` and
  `esp32_fw_download_start()` did not initialize the ESP32 SPI interface before
  making HTTP requests.  After `wifi_scan_ap()` exits (user presses BACK after
  connecting), `m1_esp32_deinit()` disables the SPI hardware.  The old
  `http_is_ready()` check only tested the task-level flag (never cleared by
  deinit) and the WiFi connected flag, so both download functions proceeded with
  a disabled SPI, causing all `AT+CIPDOMAIN` commands to time out and return
  `HTTP_ERR_DNS_FAIL`.  Fix: both functions now call `m1_esp32_init()` and
  `esp32_main_init()` (no-op if already done) before using the network, and
  call `m1_esp32_deinit()` on all exit paths per the architecture rules.
  `http_is_ready()` now also checks `m1_esp32_get_init_status()` (HAL-level
  flag) as a defense-in-depth guard.  Two regression tests added to
  `test_http_client_parse`.

- **Web Updater — Flash section hidden when device info query times out.** The
  "Flash Firmware" panel was only revealed after a successful device info RPC
  response.  If the device info query timed out (as seen on some connections),
  the flash section stayed hidden even though the device was connected and
  responsive.  The flash section is now shown as soon as the serial connection
  is established, regardless of device info query outcome.

## [0.9.0.85] - 2026-04-14

### Changed

- **Home-screen status icons now reflect actual state** — The SD/BT/WiFi status
  icons on the home screen (reachable at boot and by pressing BACK from the main
  menu) are now gated on actual peripheral state rather than shown unconditionally.
  SD card icon already required physical detection; BT icon now only appears when
  a Bluetooth device is actively connected (`bt_get_connection_state()->connected`),
  and WiFi icon only appears when associated to an AP (`wifi_is_connected()`).
  At boot, BT and WiFi are absent until a connection is established; the SD icon
  continues to appear whenever a card is physically detected.

## [0.9.0.84] - 2026-04-14

### Fixed

- **OTA download menus respect font size setting** — the source and release
  selection lists in the firmware and ESP32 download flows now use
  `m1_scene_draw_menu()` instead of a custom draw function.  This brings them
  in line with the rest of the UI: they honour the user's Text Size preference
  (Small/Medium/Large), display the standard proportional scrollbar, use the
  correct `m1_menu_max_visible()` item count for the active font size, and show
  the standard centred title with separator line.

## [0.9.0.78] - 2026-04-14

> **Note:** Versions 0.9.0.79 through 0.9.0.83 were released during a CI
> changelog stamper bug where the stamper matched body text instead of the
> heading (see [0.9.0.95]).  Their entries are included in this section.
> Detailed entries for features and fixes in the 0.9.0.28–0.9.0.77 range
> that were previously duplicated here have been removed — see each
> individual version section below for those entries.

### Added

- **SubGhz unit tests: signal history ring buffer** (`tests/test_subghz_history.c`) —
  19 tests covering `subghz_history_add/get/reset`: duplicate detection, circular
  overflow, RSSI update, extended fields, saturation at 255, ordering (index 0 =
  most recent), and boundary conditions.

- **LFRFID Manchester decoder tests** (`tests/test_lfrfid_manchester.c`) — 18 unit
  tests for the generic Manchester decoder: `manch_init()` parameter setup,
  `manch_push_bit()` MSB shift register with byte patterns and overflow,
  `manch_get_bit()` position extraction, `manch_is_full()` completion check,
  `manch_reset()` state clearing, and `manch_feed_events()` half/full period
  classification with edge normalization and overflow protection.

- **HTTP client URL parser tests** (`tests/test_http_client_parse.c`) — 9 unit tests
  for `parse_url()`: validates HTTPS detection (is_https flag triggers SSL path),
  host/port/path extraction, custom ports, default path, invalid scheme rejection,
  buffer overflow protection, and real GitHub API URL parsing for OTA scenarios.

### Changed

- **Extracted `asset_matches_filter()`** — The OTA asset name filtering function
  in `m1_fw_source.c` is now non-static and declared in `m1_fw_source.h` as
  `fw_source_asset_matches_filter()`, enabling host-side unit testing of the
  include/exclude filter logic without firmware HAL dependencies.

- **ESP32 firmware OTA download** — new "Download" option in Settings → ESP32
  update menu.  Downloads ESP32-C6 AT firmware (`.bin` + `.md5`) from GitHub
  Releases to SD card (`0:/ESP32_FW/`), then user flashes via the existing
  Image File → Firmware Update flow.  Reuses the same `fw_sources.txt`
  configuration and GitHub Releases API infrastructure as M1 firmware download.
  Default sources: C3 ESP32 AT (`bedge117/esp32-at-monstatek-m1`) and
  Deauth ESP32 AT (`neddy299/esp32-at-monstatek-m1`).

- **Documentation**: ESP32 coprocessor firmware reference
  (`documentation/esp32_firmware.md`) — source repos, custom AT commands,
  SPI pin mapping, flash methods, build instructions.

- **Documentation: Preferred Modularization Pattern** — Documented the
  extract-pure-logic-to-standalone-module approach (established in PR #106)
  as the canonical development pattern.  Added to `CLAUDE.md` (full
  specification with examples, callback decoupling technique, what NOT to
  extract), `DEVELOPMENT.md`, `.github/GUIDELINES.md`, and `ARCHITECTURE.md`
  (with list of successfully extracted modules).  This pattern applies to
  all new development, refactors, and bug fixes where monolithic files mix
  pure logic with hardware-coupled code.

- **Firmware download source config** — `fw_sources.txt` now supports a
  `Category:` field (`firmware` or `esp32`) to distinguish M1 firmware
  sources from ESP32 AT firmware sources.  Existing configs without a
  `Category:` field default to `firmware`.

- **Documentation: font inventory in CLAUDE.md** — Added a comprehensive font
  inventory table listing the 22 u8g2 fonts linked/used by application code,
  their display-role macros, BadUSB API availability, ascent values, and
  lowercase support.  Includes u8g2 suffix reference and font maintenance
  rules so future agents keep the table current when fonts are added,
  removed, or reassigned.

- **Settings — About screen** — Removed the bottom Prev/Next inverted bar.
  L/R navigation is intuitive; replaced with a subtle centered `< 1/3 >` page
  indicator.  Added title header with separator line for visual consistency.
  Content repositioned to use the full display area.

- **IR commands bottom bar** — The bottom bar now shows "< More" (for file
  actions) and "Send >" instead of the generic "Open" label.

- **NFC menu: merged "Tools" into "Extra Actions"** — The top-level NFC menu
  had both "Extra Actions" and "Tools" submenus, which is inconsistent with
  Flipper Zero and Momentum firmware (both only have "Extra Actions").  All
  eight former Tools items (Tag Info, Clone Emulate, NFC Fuzzer, Write UID,
  Wipe Tag, Cyborg Detector, Read NDEF, Write URL) are now part of the
  Extra Actions submenu.  The NFC main menu is now 6 items: Read, Detect Reader,
  Saved, Extra Actions, Add Manually, Field Detect.

- **NFC post-read submenu: renamed "Utils" to "Card Actions"** — The contextual
  submenu shown after reading or loading an NFC card (More Options → Utils) has been
  renamed to "Card Actions" for clarity, since these tools operate on the
  currently-loaded card data.

- **Sub-GHz Config scene: add TX Power and ISM Region settings** — The legacy
  `sub_ghz_radio_settings()` screen (stock Monstatek) exposed TX Power, Modulation,
  and ISM Region.  The scene-based Config only had Frequency, Hopping, Modulation,
  and Sound — TX Power and ISM Region were inaccessible.  Now all 6 settings are
  available in the scene Config screen with scrollable navigation.  ISM Region
  changes are persisted to SD card on exit via `settings_save_to_sd()`.  TX Power
  changes are applied via new `_ext` accessor functions that bridge the static
  `subghz_tx_power_idx` to scene code.

### Fixed

- **Sub-GHz CUSTOM band antenna switch** — Frontend (antenna path) for CUSTOM
  band frequencies is now selected based on the actual target frequency, not the
  base config band.  Fixes incorrect antenna path when the radio config base band
  differs from the target frequency (e.g. 915 FSK config loaded for 433 MHz FSK).

- **Sub-GHz preset parser consistency** — `flipper_subghz_preset_to_modulation()`
  now uses case-insensitive matching and recognises ASK presets, matching the replay
  function's `stristr()` approach.

- **Misleading "Failed. Retrying..." WiFi message** — The scan failure screen
  said "Failed. Retrying..." but no retry logic existed; the device just waited
  for the user to press Back with no on-screen hint.  Changed to "Scan failed!"
  which accurately describes the state.

## [0.9.0.77] - 2026-04-14

### Fixed

- OTA "Connection failed" — add SNTP time sync, DNS reachability pre-check, stale TCP connection cleanup, and SSL session retry logic

### Changed

- CI: create changelog-stamp PR instead of pushing directly to main

## [0.9.0.76] - 2026-04-13

### Fixed

- Dark mode light border — clear full ST7567 display RAM (132×65) on mode change to eliminate residual lit pixels at LCD edges

## [0.9.0.75] - 2026-04-13

### Changed

- Documentation: highlight Web Updater as recommended flashing method in README
- Documentation: CI trigger docs clarification

### Fixed

- Agent-confusing CRC comments and `va_list` undefined behavior in firmware source

## [0.9.0.74] - 2026-04-13

### Fixed

- Web updater showing "No compatible devices found" on Android — skip WebSerial VID filter on mobile browsers

### Added

- Host-side unit tests, Python RPC test harness, and testing strategy documentation

## [0.9.0.73] - 2026-04-13

### Fixed

- OTA "Connection failed" — configure SSL (`AT+CIPSSLCCONF`) before HTTPS connections

## [0.9.0.71] - 2026-04-13

### Added

- Browser-based firmware updater using Web Serial API — flash firmware directly from a web page without installing desktop software

### Fixed

- BLE Spam crashes — thread-safe `esp_queue` linked-list operations with task suspension around critical sections

## [0.9.0.70] - 2026-04-12

### Added

- Sub-GHz Read Raw: Flipper-style RSSI spectrogram visualization — real-time frequency-domain signal strength display during raw capture

## [0.9.0.69] - 2026-04-12

### Added

- 5 non-Sub-GHz test suites (Flipper file parser, IR file parser, RFID file parser, NFC file parser, OTA asset filter) and preferred unit testing pattern documentation

## [0.9.0.68] - 2026-04-12

### Added

- Large text size option — Settings → LCD & Notifications → Text Size now has Small / Medium / Large with per-size row height, font, and visible item count

## [0.9.0.67] - 2026-04-11

### Fixed

- OTA firmware update — never actually worked due to chunked HTTP transfer encoding, response buffer aliasing, and silent error swallowing; rewrote download pipeline with streaming TCP/SSL reader

## [0.9.0.66] - 2026-04-11

### Fixed

- Dark mode — hardware LCD inversion via ST7567 command + replaced all stock `u8g2_FirstPage()`/`u8g2_NextPage()` calls with wrapper functions that apply inversion consistently

## [0.9.0.65] - 2026-04-11

### Changed

- BLE Spam rewrite with dynamic packet generation — ported Momentum-style per-cycle randomization of model IDs, battery levels, colors, and encrypted payloads; MAC rotation; ~100ms cycle time (was 1500ms); per-brand mode selection menu (Apple, Samsung, Google, Microsoft, Random)

## [0.9.0.64] - 2026-04-11

### Added

- 67 new unit tests for block decoder, block encoder, Manchester codec, and datatype utilities
- Extracted offline RAW decoder and playlist path remapper into standalone modules with 30 new tests

### Changed

- Refactored `sub_ghz_replay_flipper_file()` to use extracted modules (key encoder, raw line parser, RAW decoder, playlist remapper)

## [0.9.0.63] - 2026-04-11

### Changed

- Documentation: replaced hardcoded `M1_Hapax_v0.9.0.1` references in CLAUDE.md, README.md, and DEVELOPMENT.md with `M1_Hapax_v<VERSION>` placeholders

## [0.9.0.62] - 2026-04-11

### Added

- Dark mode (display inversion) toggle in Settings → LCD & Notifications — initial software-only implementation

## [0.9.0.61] - 2026-04-11

### Fixed

- Splash screen "M1" reading as "MI" — switched to `helvB08_tr` font with distinct `1` glyph; documented font inventory and maintenance rules in CLAUDE.md

## [0.9.0.60] - 2026-04-11

### Added

- Text Size setting (Small / Medium) in Settings → LCD & Notifications — adjustable menu row height and font for readability

## [0.9.0.59] - 2026-04-11

### Added

- Battery indicator on splash screen — shows battery level during boot

## [0.9.0.58] - 2026-04-11

### Fixed

- PR #94 review findings: deduplicate decode results in Sub-GHz Read history, sync `npulsecount` between ISR and event loop, fix stale comment

### Changed

- Documentation: add no-duplicate-subsection heading rule to changelog instructions

## [0.9.0.57] - 2026-04-11

### Added

- WiFi deauthentication and station scan — `AT+DEAUTH` and `AT+STASCAN` commands for ESP32 custom AT firmware; new WiFi scene menu items (requires neddy299/esp32-at-monstatek-m1 firmware)

## [0.9.0.56] - 2026-04-11

### Changed

- Build: suppress `-Woverlength-strings` for vendored `u8g2_fonts.c` via per-file CMake compile options
- CI: automatic changelog `[Unreleased]` version stamping on each release build

## [0.9.0.55] - 2026-04-10

### Fixed

- Sub-GHz Read scene: lightweight resume after child scene pop, live retune during RX, hopper state preservation across Config visits

### Added

- Decode action for saved RAW `.sub` files — offline protocol decode from the Saved action menu

## [0.9.0.54] - 2026-04-10

### Added

- Regression unit tests for JSON parser, Flipper Sub-GHz parser, Flipper file parser, and protocol registry
- Bug-fix regression test requirement added to project docs
- GitHub Actions workflow for Jekyll / GitHub Pages deployment

## [0.9.0.53] - 2026-04-10

### Added

- Text-mode virtual keyboard with SPACE key — enables WiFi password entry with spaces and special characters

## [0.9.0.52] - 2026-04-10

### Fixed

- OTA release fetch — replaced `AT+HTTPCLIENT` (4 KB response limit) with raw TCP/SSL streaming in `http_get()` to handle GitHub API's large JSON responses

## [0.9.0.51] - 2026-04-10

### Added

- Code quality infrastructure: on-demand cppcheck static analysis, Unity test framework, AddressSanitizer support, Doxygen API docs, MISRA compliance guidance

### Changed

- CI: removed push-to-main trigger from `ci.yml` to avoid redundant builds (release workflow handles main branch)

## [0.9.0.50] - 2026-04-10

### Changed

- Read Raw waveform rendering polished — oscilloscope-style square wave with mark/space visualization, clamped amplitude, and smoothed transitions

## [0.9.0.49] - 2026-04-10

### Fixed

- Splash screen: use `_tr` font variant to include lowercase characters (was `_tu` — uppercase only)

### Changed

- File browser: removed "Press OK to browse" prompt; directories sort before files

## [0.9.0.48] - 2026-04-10

### Fixed

- IR Send All: wait specifically for `Q_EVENT_IRRED_TX` in transmission loop (was consuming unrelated queue events)
- Hardware state management across ESP32, NFC, and IR modules — documented `init`/`deinit` patterns and ensured all exit paths call deinit

## [0.9.0.47] - 2026-04-10

### Fixed

- Sub-GHz playlist radio reinit — call `menu_sub_ghz_init()` after each file replay to restore radio power; documented SI4463 radio state management pattern
- Sub-GHz Read Raw radio sleep bug — ensure `menu_sub_ghz_init()` is called before starting RX in both Read and Read Raw scenes

## [0.9.0.46] - 2026-04-10

### Changed

- Splash screen layout updated

## [0.9.0.45] - 2026-04-10

### Fixed

- 2FSK replay — extended FSK modulation support to all Sub-GHz frequencies (was limited to 433 MHz band)

## [0.9.0.44] - 2026-04-10

### Added

- Hapax H-mark logo bitmaps and PNG previews for all three display sizes

### Fixed

- Sub-GHz Read Raw feedback and Emulate for native `.sgh` files
- Windows reserved filename error: renamed `ir_database/AC/AUX.ir` to `AUX_.ir`

## [0.9.0.43] - 2026-04-08

### Fixed

- NFC Amiibo emulation for Nintendo Switch compatibility — fixed HALT response timing in T2T listener

## [0.9.0.42] - 2026-04-08

### Changed

- Standardized Settings menus to match Sub-GHz Config layout — consistent `< value >` arrows, UP/DOWN selection, LEFT/RIGHT value change

## [0.9.0.41] - 2026-04-08

### Fixed

- WiFi/BT scan regression — removed AT readiness probe and shortened mode-set timeout that caused false failures
- Sub-GHz raw recording — implemented SD card streaming, waveform display, and save flow; fixed dangling pointer for datfile infix

## [0.9.0.40] - 2026-04-07

### Fixed

- Delayed ESP32 screen response — optimized AT probe loop, added mode-set timeouts (`MODE_SET_RESP_TIMEOUT`), drained stale button events on module entry

## [0.9.0.39] - 2026-04-07

### Fixed

- Overlapping text and tight spacing in Sub-GHz scenes — adjusted Y coordinates and row heights for clean rendering

## [0.9.0.38] - 2026-04-07

### Fixed

- Sub-GHz config scene — removed redundant button bar, fixed row overlap, aligned layout with menu scene pattern

## [0.9.0.37] - 2026-04-07

### Added

- Sub-GHz: Info action in saved file menu — displays protocol, key, frequency, and modulation for the selected `.sub` file
- IR: Saved File Actions menu — Send All, Info, Rename, Delete for `.ir` files

### Changed

- Documentation: elevated Saved Item Actions as canonical UX standard across all modules

## [0.9.0.36] - 2026-04-07

### Fixed

- WiFi/BT scan failure — added AT readiness probe with retry after ESP32 init to ensure SPI transport is ready before sending commands

### Changed

- Removed ESP32 boot-time auto-init — ESP32 is now initialized on-demand only, matching stock firmware behavior

## [0.9.0.35] - 2026-04-07

### Removed

- Legacy dead code from Infrared (~10 lines), GPIO, NFC (~28 lines), WiFi (~50 lines), and Bluetooth (~300 lines) modules — empty functions, unused view tables, dead `#if 0` blocks, and never-compiled fallback paths

## [0.9.0.34] - 2026-04-07

### Fixed

- Sub-GHz Read never recognising signals — batch-drain pulse events from FreeRTOS queue, use TIM1 CCR1 hardware capture instead of software delta, increase timer period to avoid rollover on long pulses

## [0.9.0.33] - 2026-04-07

### Fixed

- Bottom-bar overlap in Sub-GHz Config, Read, Playlist, NeedSaving, Add Manually list, and Radio Settings screens — adjusted Y coordinates so button bar text does not collide with menu items

## [0.9.0.32] - 2026-04-06

### Fixed

- Sub-GHz DMA buffers aligned to 32-byte boundary for D-Cache safety — `malloc` + manual alignment replaced with `aligned_alloc`-style wrapper

## [0.9.0.31] - 2026-04-06

### Fixed

- Main menu off-by-one — drained stale button events on module exit and validated `disp_window_active_row` matches `sel_item` on `MENU_UPDATE_REFRESH`

## [0.9.0.30] - 2026-04-06

### Fixed

- `uint8_t`/`bool` type mismatch in Oregon V1 and Oregon3 decoders — changed `bit_val` to `bool` and updated `subghz_protocol_blocks_add_bit()` parameter type

## [0.9.0.29] - 2026-04-06

### Fixed

- Sub-GHz Read scene: frequency=0 saved for non-hopper signals, history auto-select picked oldest signal, hopper never actually retuned the radio, `current_freq_hz` never populated

### Changed

- Documentation: comprehensive audit and consistency update across CLAUDE.md, DEVELOPMENT.md, README.md, and ARCHITECTURE.md

## [0.9.0.28] - 2026-04-06

### Added

- **Generic scene framework** (`m1_scene.h/c`) — Shared, reusable scene manager with
  stack-based navigation, button event translation, generic event loop, and Flipper-style
  scrollable menu draw helper.  All modules except Sub-GHz (radio-specific) share this
  framework, eliminating 90% of boilerplate code.
- **Scene-based menus for all modules** — Migrated RFID, NFC, Infrared, GPIO, WiFi,
  Bluetooth, Games, and Settings from the legacy `S_M1_Menu_t` menu system to the
  scene-based architecture.  Each module now uses its own scene manager with blocking
  delegates wrapping the existing legacy functions (no rewrites needed).
  - **RFID**: 4–5 items (Read, Saved, Add, Import, Utilities)
  - **NFC**: 7 items (Read, Detect Reader, Saved, Extra Actions, Add Manually, Tools, Field Detect)
  - **Infrared**: 3 items (Universal Remotes, Learn, Replay)
  - **GPIO**: 5–6 items (GPIO Control, 3.3V, 5V, USB-UART, Signal Gen, CAN Bus sub-menu)
  - **WiFi**: 4–6 items (Scan+Connect, Zigbee, Thread, Saved, Status, Disconnect)
  - **Bluetooth**: 3–7 items (Scan, Saved, Advertise, Bad-BT, BT Name, BLE Spam, BT Info)
  - **Games**: 6 items (Snake, Tetris, T-Rex Runner, Pong, Dice Roll, Music Player)
  - **Settings**: 7 items + 4 nested sub-menus (Storage/5, Power/3, FW Update/4, ESP32/3)
- **Sub-GHz Spectrum Analyzer** — Bar-graph spectrum display with zoom, pan, peak detection,
  and 5 preset sweep bands.  Accessible from the scene-based Sub-GHz menu.
- **Sub-GHz RSSI Meter** — Continuous signal strength meter with bar graph, peak tracking,
  and band switching.
- **Sub-GHz Freq Scanner** — Frequency scanner that sweeps a range, captures signal hits
  above threshold, and displays a deduplicated hit list with RSSI and counts.
- **Sub-GHz Weather Station** — Weather protocol decoder for 433.92 MHz stations
  (Oregon V2, LaCrosse TX, Acurite, etc.) with temperature, humidity, and battery display.
- **Sub-GHz Brute Force** — Brute-force RF code transmitter supporting Princeton, CAME,
  Nice FLO, Linear, and Holtek protocols with progress display.

- **WiFi Firmware Download**: New "Download" option in the Firmware Update menu
  that allows browsing and downloading firmware images from Internet sources
  (GitHub Releases) directly to the M1's SD card for flashing. Requires active
  WiFi connection.
  - **Configurable sources**: User-editable `fw_sources.txt` on SD card defines
    download sources. Ships with three defaults: Monstatek Official, Hapax Fork,
    and C3 (bedge117).
  - **Source type architecture**: Pluggable source-type system (currently supports
    `github_release`, extensible to direct URLs and other forges).
  - **Asset filtering**: Each source specifies suffix filters (e.g., `_wCRC.bin` for
    Hapax, `.bin` for Monstatek) and exclusion patterns (`.elf`, `.hex`) to
    automatically select the correct firmware binary from release assets.
  - **Download progress UI**: Real-time progress bar with percentage, KB counter,
    and cancel support (BACK button during download).
  - **Reusable HTTP client** (`m1_http_client.c/h`): General-purpose module for
    both small API requests (`AT+HTTPCLIENT`) and large file downloads
    (`AT+CIPSTART` streaming to SD). Supports HTTPS, HTTP redirect following,
    and progress callbacks.
  - **Minimal JSON parser** (`m1_json_mini.c/h`): Lightweight parser for GitHub
    API responses — extracts strings, integers, booleans, and navigates arrays
    and nested objects without heap allocation.
  - **ESP32 AT command extensions**: Added TCP/SSL and HTTP AT command definitions
    (`AT+HTTPCLIENT`, `AT+CIPSTART`, `AT+CIPSEND`, `AT+CIPRECVDATA`, etc.) to
    the host command list. No ESP32 firmware rebuild needed — these commands were
    already compiled into the AT firmware.
  - **WiFi state accessor**: Added `wifi_is_connected()` and
    `wifi_get_connected_ssid()` public functions for external module use.

- **Sub-GHz Playlist Player** — new scene that reads `.txt` playlist files from
  `/SUBGHZ/playlist/` and transmits each referenced `.sub` file sequentially.
  - Playlist format: one `sub: /SUBGHZ/path/to/file.sub` entry per line;
    comments (`#`) and blank lines are ignored
  - Flipper Zero path compatibility: `/ext/subghz/...` paths are automatically
    remapped to `/SUBGHZ/...` so UberGuidoZ playlists work without editing
  - Adjustable repeat count (1–9 or infinite) via L/R buttons
  - Progress display with file list, current-file highlight, and progress bar
  - Maximum 16 files per playlist (firmware memory constraint)
  - Curated playlist database included (`subghz_playlist/`) from
    UberGuidoZ/Flipper: Tesla charge port, doorbells, fans on/off
- **Sub-GHz Scene Manager** — new Flipper-inspired scene architecture for the
  Sub-GHz UI.  Replaces the monolithic 6,456-line `m1_sub_ghz.c` state machine
  with a clean stack-based scene system where each screen owns its own
  `on_enter` / `on_event` / `on_exit` / `draw` callbacks.
  - **Scene framework**: `m1_subghz_scene.h/.c` — scene stack push/pop/replace,
    event dispatch, `SubGhzApp` context struct
  - **Button bar**: `m1_subghz_button_bar.h/.c` — standardized 3-column bottom
    bar, status bar, and RSSI bar renderers (fixed x-positions, consistent fonts)
  - **Menu scene**: streamlined 5-item entry menu (Read, Read Raw, Saved,
    Frequency Analyzer, Add Manually)
  - **Read scene**: protocol-aware receive with always-visible RSSI bar,
    scrollable signal history, green LED + beep on decode
  - **Read Raw scene**: raw RF capture with oscilloscope waveform, IDLE →
    RECORDING → STOPPED state machine with context-dependent bottom bar
  - **Receiver Info scene**: full signal detail (protocol, key, bits, TE, freq,
    RSSI, serial/rolling code) with Save and Send actions
  - **Config scene**: consistent UP/DOWN = select, LEFT/RIGHT = change value
    with visual `< value >` indicators; BACK always exits
  - **Save flow**: SaveName (VKB filename entry), SaveSuccess (auto-dismiss
    confirmation with green LED), NeedSaving ("Unsaved signals?" dialog)
  - **Saved scene**: file browser with Emulate/Rename/Delete action menu
  - **Freq Analyzer scene**: wrapper for existing `sub_ghz_frequency_reader()`
- **Sub-GHz entry point**: `sub_ghz_scene_entry()` — single function called
  from the main menu, replaces the 11-item submenu with the scene manager
- **Bridge functions**: `*_ext()` wrappers in `m1_sub_ghz.c` expose static
  radio control, RSSI read, protocol TX, and waveform functions to scene files

- **IR database expansion** — imported 1,296 curated IR remote files from
  [Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB) (CC0 license,
  commit `ed18b8dc`) into `ir_database/`.  Covers TVs (395), ACs (158),
  audio receivers (102), soundbars (105), speakers (69), fans (154),
  projectors (125), LED lighting (167), and streaming devices (25).
  Two new categories added: `LED/` and `Streaming/`.  Existing 116 M1
  original files preserved at top level; IRDB files live in brand
  subdirectories.  Total IR library now 1,412 files.

- **Sub-GHz signal database** — created `subghz_database/` with 313
  curated `.sub` files from
  [UberGuidoZ/Flipper](https://github.com/UberGuidoZ/Flipper) (GPLv3,
  commit `c074cebb`).  Categories: outlet switches (179), doorbells (81),
  weather stations (39), smart home remotes (10), fans (4).  Includes
  GPLv3 LICENSE and SOURCES.md attribution.

- **Enclosure STEP files** — added 6 enclosure 3D CAD models (STEP AP214,
  rev 2025-02-26) under `cad/step/`.  Includes back case, front panel,
  front shell, mid case, direction button, and mid/back button.

### Changed

- **m1_menu.c simplified** — Removed ~400 lines of individual submenu item definitions and
  conditional compilation variants.  Each module entry now uses a single-line scene entry
  point (e.g. `rfid_scene_entry`) with `num_submenu_items = 0`, matching the Sub-GHz pattern.
  BadUSB and Apps retain direct function calls (single-function modules, no submenus).
- **Scene-based architecture is now complete** — All 9 modules with submenus (Sub-GHz, RFID,
  NFC, Infrared, GPIO, WiFi, Bluetooth, Games, Settings) use the scene manager.  Only BadUSB
  and Apps (single-function leaf items) remain as direct function calls.
- **Sub-GHz menu expanded to 11 items** — Added Spectrum Analyzer, RSSI Meter, Freq Scanner,
  Weather Station, Brute Force, and wired up Add Manually (was a no-op).  Now matches C3
  feature parity.  Menu scrolls with 6 visible items and scrollbar position indicator.
- **CI: skip builds for non-compilation changes** — Added `paths-ignore` filters to
  `ci.yml` so that PRs and pushes touching only documentation, database files, IDE
  configs, or CI workflow files no longer trigger a firmware build.  Updated `CLAUDE.md`
  Workflow Rules and `.github/GUIDELINES.md` to instruct agents and contributors that
  builds are not required for such changes.
- **Sub-GHz menu: Flipper-style selection list** — Removed the full-width "OK" button bar
  from the Sub-GHz main menu scene and replaced it with a right-edge scrollbar position
  indicator.  All 6 menu items now display without scrolling, using the full vertical space.
- **Sub-GHz Saved action menu** — Removed the "OK" button bar from the Emulate / Rename /
  Delete action menu and redistributed item spacing to fill the available screen area evenly
  (17px per item instead of 13px).
- **Documentation**: Added scene-based application architecture guidance and updated button
  bar rules in `CLAUDE.md` to prohibit "OK"-only button bars on selection lists.
- **Documentation**: Scene-based architecture is now **mandatory** for all modules.
  `CLAUDE.md` includes a migration status table (Sub-GHz done, 9 modules pending),
  step-by-step migration instructions for agents, and the blocking-delegate pattern
  for wrapping legacy functions without rewriting them.

- **Renamed release binary suffix `_SD.bin` → `_wCRC.bin`** — aligns Hapax release
  file naming with Monstatek Official (`MonstaTek_M1_v0800_wCRC.bin`) and
  C3/bedge117 (`M1_v0800_C3.12_wCRC.bin`). Affected: CMake output filename,
  CI workflow artifact paths, firmware download source defaults, and documentation.
- **Removed redundant "Back" labels from all app button bars and menus** — the
  hardware back button is self-explanatory. Button bars now only show hints for
  non-obvious directional actions (Config, Save, OK:Listen, etc.), freeing
  screen space on the 128px display. Affected apps: Sub-GHz (all scenes),
  Bluetooth, 802.15.4, BadUSB, BadBT, Infrared, IR Universal, CAN, Settings.
- **Removed "Back" from Sub-GHz saved file action menus** — the action menu
  (Emulate / Rename / Delete) no longer includes a redundant "Back" item.
- **Documentation**: Added UI / Button Bar Rules to CLAUDE.md prohibiting
  "Back" labels in button bars and action menus.
- **Redistributed Sub-GHz saved action menu layout** — after removing the
  "Back" item (3 items instead of 4), increased row height to fill the
  available vertical space evenly (13px rows in scene version, 16px in legacy).
- **Documentation**: Added layout redistribution rule to CLAUDE.md — when
  item count changes, recompute row height to fill the display zone evenly.

- **Sub-GHz Read scene — Flipper-consistent behavior**:
  - RX auto-starts on scene entry (no "Press OK to listen" idle screen)
  - L/R buttons retune frequency while actively receiving (live retune)
  - History list auto-opens when first signal is decoded
  - Newest signal auto-selected in history list
  - History preserved across child scene navigation (ReceiverInfo, Config)
  - Config accessible via DOWN during active RX (not just idle)
  - BACK exits scene directly instead of requiring two presses (stop → exit)
  - Bottom bar updated to show available actions contextually

- **SiN360 fork sync** — merged sincere360/M1_SiN360 v0.9.0.4
  (`sincere360/main`, `997c9ce`) using `ours` strategy to record ancestry.
  SiN360 includes LCD settings with SD persistence, screen orientation,
  IR remote mode, expanded IR protocols, SPI handshake fix, NFC tools
  (Cyborg Detector, Fuzzer, Write URL, Utils), and IR file loader.  Many
  features already present in Hapax or planned for cherry-pick.  No files
  changed; merge recorded for branch comparison and future cherry-picks.

- **C3 fork sync** — merged bedge117/M1 C3.12 (`bedge117/main`, `8842866`)
  using `ours` strategy to record ancestry.  C3 includes RTC/NTP sync,
  BadUSB forced type, PicoPass/iCLASS support, and 56 Sub-GHz protocols —
  most already present in Hapax or planned for cherry-pick.  No files
  changed; merge recorded for branch comparison and future cherry-picks.

- **Upstream sync** — merged Monstatek/M1 upstream (`monstatek/main`) using
  `ours` strategy to resolve GitHub's "behind" indicator.  Upstream commits
  (`bb619f9`, `217ca99`) add documentation files and a v0.8.0.1 Release
  binary — none applicable to the Hapax fork (ESP32 firmware is UART-based,
  Release/ binary already gitignored, documentation superseded by Hapax
  docs).  No files changed; merge recorded for branch comparison only.

- Renamed `hardware/` directory to `cad/` to avoid case-insensitive name
  collision with `HARDWARE.md` (which upstream Monstatek/M1 places at
  repo root).

- **Documentation: Public Forks Tracker** — added a "Public Forks Tracker"
  section to `CLAUDE.md` with a table of all known Monstatek/M1 public forks,
  their latest commit hashes/dates (UTC), last-reviewed timestamps, and
  instructions for agents to discover new forks and keep the table current.

### Fixed

- **Firmware update menu overflow**: The 4th menu item ("Download") no longer
  overflows into the info box below. Switched from the tall info box (Y=32) to
  the short info box (Y=42) and condensed the version display from three rows
  to two (file name + compact "old > new" version line).

- **Sub-GHz signal detection not working** — fixed three issues preventing the
  Read scene from decoding captured signals:
  1. **ISR state machine not synchronized**: The pulse handler's return value
     (PULSE_DET_EOP / PULSE_DET_IDLE) was discarded by the scene manager event
     loop, leaving the ISR in NORMAL state permanently. This caused every RF
     noise edge to flood the 256-item FreeRTOS queue, drowning actual signal
     edges and preventing protocol decoders from accumulating enough pulses.
  2. **No pulse handler state reset**: The `subghz_pulse_handler` static
     `interpacket_gap` variable persisted across sessions. Starting a new RX
     session could begin with stale decoder state.
  3. **subghz_record_mode_flag not cleared**: Entering the Read scene after
     a Read Raw session could leave `subghz_record_mode_flag=1`, causing the
     event loop to skip the pulse handler path entirely.

- **Sub-GHz Read crash** — fixed three bugs that caused a consistent crash
  shortly after launching the Read operation in the new scene-based Sub-GHz UI:
  1. **Missing decoder init**: `subghz_decenc_init()` was never called, leaving
     all function pointers in `subghz_decenc_ctl` NULL. Calling
     `subghz_decenc_read()` dereferenced a NULL function pointer → HardFault.
  2. **Uninitialized ring buffer**: `subghz_record_mode_flag` was set to 1
     without calling `sub_ghz_ring_buffers_init()`, causing the ISR to write
     raw pulse data into an uninitialized ring buffer → memory corruption.
  3. **Pulse data never fed to decoder**: `Q_EVENT_SUBGHZ_RX` events were
     mapped to a generic scene event without extracting the pulse duration.
     `subghz_pulse_handler()` was never called, so protocol decoders never ran.
  - Fix adds `subghz_decenc_init()` at scene app startup, removes the
    incorrect `subghz_record_mode_flag` usage from the Read scene, and
    processes pulses directly in the event loop via the `subghz_pulse_handler`
    function pointer.
  - RSSI now updates via periodic 200ms timeout during active RX instead of
    on every pulse event, avoiding excessive display redraws.

- **Sub-GHz recording stability** — removed protocol decoder polling
  (`subghz_decenc_read()`) from the `Q_EVENT_SUBGHZ_RX` handler in
  `subghz_record_gui_message()`.  Running the decoder plus a full display
  redraw on every RX batch competed with time-critical SD-card writes and
  could cause ring-buffer overflows and device reboots under sustained RF
  activity.  Decoding still works normally in Read and Weather Station modes.
  (Ref: bedge117/M1 C3.4 crash fix.)

## [0.9.0.27] - 2026-04-06

### Added

- 5 Sub-GHz tools added to scene menu: Spectrum Analyzer, RSSI Meter, Freq Scanner, Weather Station, Brute Force — now 11 menu items matching C3 parity

### Changed

- CI: skip builds for non-compilation changes (documentation, databases, IDE configs, CI workflow files)
- Documentation: mandated scene-based architecture for all modules in CLAUDE.md, added migration guide

## [0.9.0.26] - 2026-04-06

### Changed

- Sub-GHz menu and saved action scenes — removed "OK" button bar, added right-edge scrollbar position indicator; items fill available vertical space

## [0.9.0.25] - 2026-04-06

### Fixed

- Firmware update menu overflow — 4th item ("Download") no longer overflows into the info box; switched to short info box layout

## [0.9.0.24] - 2026-04-06

### Changed

- Renamed release binary suffix `_SD.bin` → `_wCRC.bin` — aligns with Monstatek Official and C3/bedge117 naming convention

## [0.9.0.23] - 2026-04-06

### Added

- C3 (bedge117) as third default firmware download source in `fw_sources.txt`

## [0.9.0.22] - 2026-04-06

### Added

- WiFi Firmware Download — browse and download firmware images from GitHub Releases directly to SD card; configurable sources via `fw_sources.txt`; real-time download progress bar
- Reusable HTTP client (`m1_http_client.c/h`) for API requests and large file downloads with HTTPS, redirect following, and progress callbacks
- Minimal JSON parser (`m1_json_mini.c/h`) for GitHub API responses — no heap allocation
- ESP32 AT TCP/SSL and HTTP command definitions (`AT+HTTPCLIENT`, `AT+CIPSTART`, etc.)
- WiFi state accessors: `wifi_is_connected()` and `wifi_get_connected_ssid()`

## [0.9.0.21] - 2026-04-04

### Changed

- Removed redundant "Back" labels from all app button bars and action menus — hardware back button is self-explanatory
- Redistributed Sub-GHz saved action menu layout for 3-item spacing after removing Back item

## [0.9.0.20] - 2026-04-04

### Fixed

- Sub-GHz signal detection not working — synchronized ISR state machine (`PULSE_DET_EOP`/`PULSE_DET_IDLE` return values were discarded), added pulse handler state reset, cleared stale `subghz_record_mode_flag`

### Changed

- Sub-GHz Read scene — Flipper-consistent behavior: RX auto-starts on entry, L/R live retune, history auto-opens on first decode, BACK exits directly

## [0.9.0.19] - 2026-04-04

### Fixed

- Sub-GHz Read crash — added missing `subghz_decenc_init()` (NULL function pointer → HardFault), fixed pulse data never fed to decoder, removed incorrect `subghz_record_mode_flag` usage from Read scene

## [0.9.0.18] - 2026-04-04

### Added

- Sub-GHz Playlist Player — reads `.txt` playlist files from `/SUBGHZ/playlist/` and transmits each referenced `.sub` file sequentially; adjustable repeat count; Flipper path remapping; curated UberGuidoZ playlist files included

## [0.9.0.17] - 2026-04-04

### Added

- IR database expansion — imported 1,296 curated IR remote files from Flipper-IRDB (CC0 license) into `ir_database/`; total IR library now 1,412 files
- Sub-GHz signal database — 313 curated `.sub` files from UberGuidoZ/Flipper (GPLv3) in `subghz_database/`

## [0.9.0.16] - 2026-04-04

### Added

- Sub-GHz Scene Manager framework — Flipper-inspired stack-based scene architecture with `on_enter`/`on_event`/`on_exit`/`draw` callbacks, button bar, status bar, and RSSI bar renderers
- Sub-GHz scenes: Menu (5 items), Read (protocol decode + history), Read Raw (oscilloscope waveform), Receiver Info (signal detail), Config, Save flow (name → success → unsaved dialog), Saved (file browser + action menu), Freq Analyzer wrapper
- Bridge functions (`*_ext()` wrappers) exposing static radio control, RSSI read, protocol TX, and waveform functions to scene files

### Changed

- SiN360 fork sync — merged sincere360/M1_SiN360 v0.9.0.4 using `ours` strategy

## [0.9.0.15] - 2026-04-02

### Changed

- Renamed `hardware/` directory to `cad/` to avoid case-insensitive name collision with `HARDWARE.md`

## [0.9.0.14] - 2026-04-02

### Added

- Enclosure STEP files — 6 M1 enclosure 3D CAD models (STEP AP214) under `cad/step/`

## [0.9.0.13] - 2026-04-02

### Added

- Public Forks Tracker section in CLAUDE.md — table of all known Monstatek/M1 public forks with commit hashes, dates, and review status

### Fixed

- Sub-GHz recording stability — removed protocol decoder polling (`subghz_decenc_read()`) from the `Q_EVENT_SUBGHZ_RX` handler to prevent ring-buffer overflows under sustained RF activity

## [0.9.0.12] - 2026-04-02

### Changed

- Added `[Unreleased]` changelog convention and upstream merge policy to CLAUDE.md
- CI: skip release builds for docs-only merges to main

## [0.9.0.11] - 2026-04-02

### Removed

- Legacy `Release/` folder — removed STM32CubeIDE v0.8.0.0 build artifacts; added `Release/` to `.gitignore`

## [0.9.0.10] - 2026-04-02

### Removed

- **Release/ folder** — removed legacy STM32CubeIDE v0.8.0.0 build artifacts
  (binaries, makefiles, object lists) inherited from the upstream Monstatek repo.
  Hapax uses CMake + Ninja with `build/` output and GitHub Releases for distribution.
  Added `Release/` to `.gitignore` to prevent re-introduction.
- **RC version floor** — removed the temporary RC ≥ 10 floor guard from
  `build-release.yml` now that v0.9.0.10 has been published.

### Changed

- **Automatic releases on merge to main** — `build-release.yml` now triggers on
  every push to `main` (including PR merges) in addition to manual dispatch.
  Each merge auto-increments the version RC from the latest published release
  and creates a new GitHub Release with firmware artifacts.
- **Automatic pre-release flag** — versions with `FW_VERSION_MAJOR` < 1 are
  automatically marked as pre-release.  Manual dispatch can still force the
  flag for any version via the workflow input.

## [0.9.0.9] - 2026-04-01

### Added

- **CI build check** (`ci.yml`) — automated firmware build runs on every PR
  targeting `main` and on direct pushes to `main`. Ensures the project compiles
  and produces valid ARM artifacts before a PR can be merged. Pair with GitHub
  branch-protection "required status checks" to enforce the gate.

### Fixed

- Fixed CI build failure caused by `lib/furi/core/string.h` (FuriString shim)
  shadowing the system `<string.h>` header.  Removed `lib/furi/core` from the
  CMake include path; all furi headers are already reachable via the `lib/furi`
  include path using the `core/` prefix.

### Changed

- Updated Hapax H-crossbar mountain logo across all three display sizes:
  - **128x64** (splash screen): Wider H crossbar with vertical pillars clearly
    separated from the mountain slopes
  - **40x32** (boot logo): Mountain now floats on black background instead of
    sitting in a filled white rectangle; H crossbar with visible vertical pillars
  - **26x14** (status bar icon): H crossbar detail visible even at this small size
- Added `tools/png_to_xbm_array.py` — bidirectional PNG ↔ u8g2 XBM byte array
  converter for future logo editing. Supports img2c, c2img, and export-all modes.

## [0.9.0.8] - 2026-03-31

### Added

- **CAN Commander** — FDCAN1 support via J7 (X10) connector (PD0 RX / PD1 TX).
  Requires external 3.3 V CAN transceiver (recommended: Waveshare SN65HVD230 CAN Board).
  - **Sniffer** — real-time CAN bus monitor with scrolling message display, baud rate
    cycling (125 k / 250 k / 500 k / 1 Mbps), and buffer clear
  - **Send Frame** — manual CAN frame builder (ID, DLC, data) with one-tap transmit
  - **Saved** — placeholder for future .can log file support on SD card
  - Located under GPIO → CAN Bus in the menu system
  - Gated by `M1_APP_CAN_ENABLE` compile flag (enabled by default)
  - STM32 HAL FDCAN driver (`stm32h5xx_hal_fdcan.c/.h`) added from STM32CubeH5

- **Furi compatibility layer** (`lib/furi/`) — minimal shim that implements the
  subset of Momentum/Flipper's Furi runtime used by Sub-GHz protocol decoders.
  Enables near-direct porting of protocol code from Momentum-Firmware with minimal
  edits.  Provides:
  - `FuriString` — dynamic string type (`furi_string_alloc/free/cat_printf/get_cstr`)
  - `FURI_LOG_E/W/I/D/T` — logging macros mapped to M1's `m1_logdb_printf()`
  - `furi_assert` / `furi_check` / `furi_crash` — assertion macros
  - Common defines (`MAX`, `MIN`, `CLAMP`, `COUNT_OF`, `UNUSED`, etc.)
  - Aggregate `<furi.h>` header matching Momentum's include convention

- **Sub-GHz Phase 4 — Specialty protocols**: Treadmill37 (QH-433 OOK PWM, 37 bits),
  POCSAG (pager decode, auto-detects 512/1200/2400 baud, FSK/NRZ),
  TPMS Generic (catch-all TPMS Manchester decoder), PCSG Generic (pager Manchester
  catch-all).  All registered in `subghz_protocol_registry.c`.
- **Sub-GHz Phase 3 — Weather/Sensor protocols** (12 new decoders):
  Auriol AHFL (42-bit, PPM), Auriol HG0601A (37-bit, PPM), GT-WT-02 (37-bit, PPM),
  Kedsum-TH (42-bit temp/humidity, PPM), Solight TE44 (36-bit, PPM),
  ThermoPro TX-4 (37-bit, PPM), Vauno EN8822C (42-bit, PPM),
  Acurite 606TX (32-bit temp, PPM), Acurite 609TXC (40-bit temp/humidity, PPM),
  Emos E601x (24-bit, PWM), LaCrosse TX141THBv2 (40-bit, PWM),
  Wendox W6726 (29-bit, PWM).
- **Sub-GHz Phase 4 — Remote/Gate/Automation protocols** (5 new decoders):
  DITEC GOL4 (54-bit gate remote, PWM, dynamic/rolling),
  Elplast (18-bit remote, inverted PWM, static),
  Honeywell WDB (48-bit wireless doorbell, PWM w/ parity, static),
  KeyFinder (24-bit keyfinder tag, inverted PWM, static),
  X10 (32-bit home automation, PWM w/ preamble, dynamic).
- **Sub-GHz Phase 5 — Advanced weather protocols** (5 new decoders with CRC/checksum
  validation):
  Acurite 592TXR (56-bit, sum checksum + parity validation),
  Acurite 986 (40-bit, CRC-8 poly 0x07, LSB-first bit reversal),
  TX-8300 (72-bit, Fletcher-8 checksum + inverted-copy validation, uses 128-bit decoder),
  Oregon V1 (32-bit Manchester, byte-sum checksum with carry),
  Oregon 3 (32-bit Manchester inverted, preamble detection + nibble checksum).
- **`subghz_decode_generic_ppm()`** — generic PPM decoder utility for weather sensors,
  reducing boilerplate across PPM-based protocol decoders.
- **LF-RFID Phase 5 — Indala 224-bit**: PSK2 long-format Motorola card (28 decoded
  bytes).  Files: `lfrfid_protocol_indala224.{h,c}`.  Ported from Momentum Firmware.
- **LF-RFID Phase 5 — InstaFob**: Hillman Group Manchester-encoded fob (8 decoded
  bytes, Block 1 = 0x00107060).  Files: `lfrfid_protocol_insta_fob.{h,c}`.
  Ported from Momentum Firmware.

## [0.9.0.7] - 2026-03-31

### Changed

- **Sub-GHz protocol registry refactor** — replaced the manually-synchronised
  quartet of enum + `subghz_protocols_list[]` + `protocol_text[]` + switch-case
  dispatch with a single table-driven `SubGhzProtocolDef` registry
  (`Sub_Ghz/subghz_protocol_registry.{h,c}`).  Adding a new Sub-GHz protocol now
  requires only: (1) write the decode function, (2) add one entry to the registry
  array, (3) add the `.c` to CMakeLists.  No more switch-case edits or
  three-way manual sync.

- **Flipper/Momentum compatibility macros** — added `DURATION_DIFF()`,
  `subghz_protocol_blocks_add_bit()`, and `subghz_protocol_blocks_reverse_key()`
  helpers in the registry header so ported Flipper decode logic compiles with
  minimal changes.

- **Protocol metadata** — each protocol now carries Flipper-compatible type
  (`SubGhzProtocolTypeStatic` / `Dynamic` / `Weather` / `TPMS`), capability
  flags (frequency bands, AM/FM, save/send), and category filter alongside its
  timing parameters and name.

- **Documentation** — updated `flipper_import_agent.md` porting instructions to
  reflect the registry-based workflow, added Momentum Firmware as a reference
  source, updated checklist.

- **Documentation: Flipper-weighted pattern adoption policy** — added a Pattern
  Adoption Policy section to `documentation/flipper_import_agent.md` that gives
  Flipper and community forks (Momentum, Unleashed) higher weight than
  Monstatek/M1 patterns for protocol decoders, struct layouts, naming, and HAL
  decisions while the Monstatek stock firmware remains at version ≤ 1.0.0.0.
  Added a Monstatek Pattern Deviation Log table.

### Added

- **Flipper-compatible decoder building blocks** — new header files that mirror
  Flipper's `lib/subghz/blocks/` directory structure:
  - `Sub_Ghz/subghz_block_decoder.h` — `SubGhzBlockDecoder` state machine struct
    with `parser_step`, `te_last`, `decode_data`, `decode_count_bit` fields plus
    `subghz_protocol_blocks_add_bit()`, `add_to_128_bit()`, and `get_hash_data()`
    helpers.  Ported protocol decoders can use the exact same field names as
    Flipper source.
  - `Sub_Ghz/subghz_block_generic.h` — `SubGhzBlockGeneric` decoded output struct
    (`data`, `serial`, `btn`, `cnt`, `data_count_bit`) with a
    `subghz_block_generic_commit_to_m1()` bridge function that writes results
    into M1's global state after a successful decode.
  - `Sub_Ghz/subghz_blocks_math.h` — Flipper-named wrappers (`bit_read`,
    `bit_set`, `bit_clear`, `bit_write`, `DURATION_DIFF`,
    `subghz_protocol_blocks_crc8`, `_crc16`, `_parity8`, `_get_parity`,
    `_lfsr_digest8`, etc.) that delegate to M1's existing `bit_util.h`
    implementations.  Ported Flipper code calling these functions compiles
    without renaming.

- **Manchester codec building blocks** — new inline headers porting Flipper's
  Manchester encoder/decoder from `lib/toolbox/`:
  - `Sub_Ghz/subghz_manchester_decoder.h` — table-driven Manchester decoder
    state machine (`ManchesterEvent`, `ManchesterState`, `manchester_advance()`)
    used by Somfy Telis, Somfy Keytis, Marantec, FAAC SLH, Revers RB2, and
    other Manchester-coded protocols.
  - `Sub_Ghz/subghz_manchester_encoder.h` — Manchester encoder
    (`manchester_encoder_advance/reset/finish`) that converts data bits into
    Manchester-coded half-bit symbols for TX waveform generation.

- **TX encoder building blocks** — new inline headers porting Flipper's
  encoder infrastructure:
  - `Sub_Ghz/subghz_level_duration.h` — `LevelDuration` type (compact
    level + duration pair) used by encoder upload buffers and the TX ISR.
  - `Sub_Ghz/subghz_block_encoder.h` — `SubGhzProtocolBlockEncoder` struct
    for TX state tracking, MSB-first bit-array helpers
    (`set_bit_array`/`get_bit_array`), and `get_upload_from_bit_array()` to
    convert encoded bit arrays into `LevelDuration[]` waveforms.  All inline.

- **Generic decoder conversion** — both `subghz_decode_generic_pwm()` and
  `subghz_decode_generic_manchester()` now use the Flipper-compatible building
  blocks (`SubGhzBlockDecoder`, `SubGhzBlockGeneric`, `DURATION_DIFF`,
  `subghz_protocol_blocks_add_bit`, `manchester_advance`,
  `subghz_block_generic_commit_to_m1`).  Reads timing from the protocol
  registry directly, removing the legacy `subghz_protocols_list[]` dependency.
  All protocols that delegate to these generic decoders benefit automatically.

### Fixed

- **`.sub` file interop — registry-based protocol matching** — replaced the
  fragile `strstr()` chain for KEY-type `.sub` file playback with a
  registry-driven lookup.  `subghz_protocol_find_by_name()` resolves the
  protocol, checks the `SubGhzProtocolType`, and computes encoding timing
  from the registry's `te_short`/`te_long` ratio.  This fixes:
  - **Cham_Code** (Chamberlain) — previously fell through to "unsupported"
  - **Marantec24** — previously caught by rolling-code check via substring
    match on `"Marantec"` (which is Dynamic); Marantec24 is Static
  - **All static protocols** added in March 2026 (Clemsa, BETT, MegaCode,
    Centurion, Elro, Intertechno, Firefly, etc.) — previously missing from
    both strstr branches
  - Legacy strstr matching retained as fallback for protocol names not in
    the registry (e.g. third-party Flipper firmware captures)

- **`subghz_protocol_is_static()` — registry-driven** — replaced hardcoded
  23-entry switch-case with a single registry type check
  (`SubGhzProtocolTypeStatic`).  Any static protocol in the registry is now
  automatically eligible for TX emulation — no manual maintenance needed.

## [0.9.0.6] - 2026-03-30

### Changed

- **Hapax-branded logos** — updated all three display logos (`menu_m1_icon_M1_logo_1` 128×64
  splash, `m1_logo_40x32` boot, `m1_logo_26x14` menu icon) with the Hapax H crossbar design,
  replacing the original V-notch mountain silhouette.

## [0.9.0.5] - 2026-03-28

### Added

- **PicoPass/iCLASS NFC support** — full read, write, and emulate support for HID
  iCLASS / PicoPass cards over ISO15693 PHY. Includes DES cipher for key
  diversification, poller for card reading with authentication, and listener for
  card emulation via NFC-V transparent mode. Eight new source files in
  `NFC/NFC_drv/legacy/picopass/`. Merged from bedge117/M1 (C3 fork).

- **RTC/NTP time synchronization** — new `wifi_sync_rtc()` function syncs the
  STM32 RTC via ESP32 SNTP (`pool.ntp.org`). New `m1_time_t` struct and
  `m1_get_datetime()` / `m1_set_datetime()` / `m1_get_localtime()` API in
  `m1_system.c/h`. Merged from C3 fork.

- **AES-256-CBC encryption with custom keys** — new `m1_crypto_encrypt_with_key()`
  and `m1_crypto_decrypt_with_key()` functions allow AES operations with
  externally-provided 32-byte keys (e.g. PicoPass diversified keys). Existing
  `m1_crypto_encrypt()` / `m1_crypto_decrypt()` refactored as thin wrappers.
  Merged from C3 fork.

- **BadUSB keyboard emulation API** — `badusb_send_key()`, `badusb_type_char()`,
  `badusb_type_string()` made public. New `badusb_type_string_forced()` auto-
  switches to HID mode, waits for USB enumeration, types the string, then returns.
  Merged from C3 fork.

- **Choice dialog UI** — new `m1_message_box_choice()` displays a multi-button
  dialog with cursor-based selection (LEFT/RIGHT/UP/DOWN to navigate, OK to
  select, BACK to cancel). Returns 1-based button index or 0 for cancel.
  Merged from C3 fork.

- **USB mode detection** — added `M1_USB_MODE_NORMAL`, `M1_USB_MODE_HID` defines
  and `m1_usb_get_current_mode()` inline helper to `m1_usb_cdc_msc.h`.
  Merged from C3 fork.

- **App API expansions** — 25+ new exported symbols for external ELF apps:
  RTC (datetime get/set, NTP sync), crypto (custom key encrypt/decrypt),
  display (choice dialog), USB HID (mode switch, key send, string type).
  `API_MAX_SYMBOLS` increased from 200 to 256. Merged from C3 fork.

## [0.9.0.4] - 2026-03-28

### Added

- **NFC Cyborg Detector** — new NFC tool that turns on the NFC field continuously
  so body implants with LED indicators light up when held near the M1's back. Press
  BACK to stop. Accessible from the NFC Tools submenu.

- **NFC Read NDEF** — new NFC tool that scans a T2T tag and parses its NDEF content
  (URI and Text records), displaying up to 4 lines of decoded text on screen. Supports
  both short-record (SR) and standard NDEF TLV framing.

- **NFC Write URL** — new NFC tool that prompts for a URL via the virtual keyboard and
  writes it as an NDEF URI record (https:// prefix) to an NTAG-compatible T2T tag,
  starting at user-data page 4. Includes a confirmation screen before writing.

- **IRSND RC6A protocol** — enabled RC6A infrared transmit support
  (`IRSND_SUPPORT_RC6A_PROTOCOL` 0→1 in `Infrared/irsndconfig.h`).

- **IRSND Samsung48 protocol** — enabled Samsung48 infrared transmit support
  (`IRSND_SUPPORT_SAMSUNG48_PROTOCOL` 0→1 in `Infrared/irsndconfig.h`).

### Changed

- **NFC Tools menu expanded 5→8 items** — "Cyborg Detector", "Read NDEF", and
  "Write URL" added after "Wipe Tag". Dispatch updated in both the UIView
  (`nfc_utils_kp_handler` cases 5–7) and the standalone `nfc_tools()` loop.

## [0.9.0.3] - 2026-03-28

### Added

- **Sub-GHz Signal History** — the Read/Record screen now keeps a scrollable history of all
  decoded signals (up to 50 entries). Previously only the most recent decoded signal was
  displayed. Press UP during recording to open the history list, UP/DOWN to scroll, OK to
  view signal details, BACK to return to the live view. Duplicate consecutive signals are
  counted instead of creating separate entries.

- **Protocol-aware signal display** — decoded signals now show extended protocol fields
  (serial number, rolling code, button ID) when available. Protocols that populate these
  fields include KeeLoq, Security+ 2.0, Somfy Telis, Chamberlain, StarLine, FAAC SLH,
  Hörmann, and Schrader TPMS.

- **History count badge** — the live recording view shows a `[N]` badge indicating how
  many unique signals have been captured so far.

- **Signal detail view** — selecting a signal from the history list shows full protocol
  details including frequency, RSSI, timing element, and protocol-specific fields.

- **Frequency hopping / auto-detect** — enable "Hopping" in the Config screen to
  automatically cycle through 6 common frequencies (310, 315, 318, 390, 433.92, 868.35 MHz)
  during recording. The radio dwells 150ms per frequency and uses RSSI-based detection
  (threshold −70 dBm) to stay on a frequency when signal activity is detected. Each
  history entry records the frequency it was captured on. The display shows "Scanning..."
  with the current frequency in the top-right corner.

- **Save individual signals from history** — in the signal detail view (reached by pressing
  OK on a history entry), press DOWN to save the signal as a Flipper-compatible `.sub` file.
  A virtual keyboard prompts for the filename with a default based on the protocol name and
  key value. Saved files appear in `/SUBGHZ/` on the SD card and are compatible with Flipper
  Zero for replay or analysis.

- **RAW waveform visualization** — press LEFT during recording to toggle a real-time pulse
  waveform display (like Flipper's Read RAW). Shows a scrolling mark/space waveform at
  500μs per column across the full 128px display width. The waveform renders marks (high)
  above and spaces (low) below a center reference line. Includes a sample counter and
  recording duration. Press BACK to return to the live/protocol view.

- **Protocol-specific TX emulation** — press RIGHT in the signal detail view to transmit a
  decoded static-code signal directly from the history, without needing a raw recording.
  The encoder generates OOK PWM pulse durations from the decoded key + protocol timing
  parameters and transmits at the signal's original capture frequency with 4 repeats.
  Supported for 23 static-code protocols: Princeton, CAME 12-bit, Nice FLO, Linear 10-bit,
  Holtek HT12E, Gate TX, SMC5326, Power Smart, Ansonic, Marantec, Firefly, Clemsa, Bett,
  Megacode, Intertechno, Elro, Centurion, Marantec 24-bit, HAY21, Magellan, Intertechno V3,
  Linear Delta3, and Roger. Rolling-code protocols (KeeLoq, Security+, etc.) are excluded
  and show no "Send" button. Region/FCC restrictions are enforced before transmitting.

### Changed

- **Continuous signal decoding** — the decoder now runs continuously during recording,
  capturing every decoded signal into the history buffer. Previously, decoding stopped
  after the first successful protocol match.

- **`SubGHz_Dec_Info_t` extended** with `serial_number`, `rolling_code`, and `button_id`
  fields, copied from the decoder control struct after each successful protocol decode.

- **`subghz_reset_data()` now clears extended fields** (`n32_serialnumber`,
  `n32_rollingcode`, `n8_buttonid`) to prevent stale data from persisting across decodes.

## [0.9.0.2] - 2026-03-28

### Changed

- **Homescreen layout updated to match SiN360 style** — now shows "MONSTATEK M1" on the first
  line, "v{major}.{minor}.{build}.{rc}" on the second line, and "Hapax" on the third line.
  Previously showed "M1 BY Hapax" and "v0.9.0.x-Hapax.x" (two lines only).

- **CRC extension block shifted from offset 20 → 24** in the 1 KB reserved area. The 4-byte
  stock-compatible CRC now occupies offset 20 (`0xFFC14`), and the Hapax CRC extension block
  (CRC2 magic + size + CRC) starts at offset 24 (`0xFFC18`). Hapax metadata moved from
  offset 32 → 36. All firmware readers (RPC, boot screen, CRC verifier) use the header
  constants and adapt automatically.

- **`bl_verify_bank_crc()` now supports both CRC formats** — when the CRC2 extension magic
  is not found at offset 24, the function falls back to the stock Monstatek CRC format
  (plain CRC at offset 20, covering the firmware + config struct). This enables correct
  rollback verification for both stock and Hapax firmware images in the inactive bank.

- **Rollback path uses `bl_verify_bank_crc()`** instead of the raw `bl_crc_check()` call
  in `m1_system.c`, which only understood the stock CRC format.

- **`append_crc32.py` now injects three CRC values**: the Hapax CRC (firmware-only region),
  the stock-compatible self-referential CRC (GF(2) linear solver), and the trailing file CRC.
  The self-referential CRC is verified immediately after computation to catch solver errors.

### Fixed

- **SD card firmware update now works from stock Monstatek firmware** — the `_SD.bin` binary
  now includes a self-referential CRC at offset `0xFFC14` (the stock `FW_CRC_ADDRESS`) that
  satisfies the stock firmware's post-flash `bl_crc_check()` verification. Previously, the
  Hapax CRC extension magic sentinel (`0x43524332`) occupied that offset, causing the stock
  firmware to always fail the CRC comparison with "Update failed!".

## [0.9.0.1] - 2026-03-27

### Changed

- **CI: Release title now "M1 Hapax vX.Y.Z"** — auto-generated GitHub release titles and
  release-body headings changed from `"M1 Firmware — v…"` to `"M1 Hapax v…"`, matching
  SiN360's `"SiN360 v0.9.0.4"` naming convention. The `release_name` workflow input still
  overrides the title when supplied manually.

- **Version scheme aligned with SiN360**: `FW_VERSION_MINOR` bumped from `8` to `9` and
  `FW_VERSION_RC` / `M1_HAPAX_REVISION` both start at `1`, matching SiN360's `0.9.x.x`
  versioning approach. First public release is `v0.9.0.1`; subsequent releases increment
  automatically. Release tag is a clean `v0.9.0.{RC}` (no `-Hapax.X` suffix in the tag
  or filename).

- **CI auto-increment**: The `build-release.yml` workflow now queries the latest published
  GitHub release tag matching `v0.9.0.*`, extracts the RC number, and patches only
  `FW_VERSION_RC` and `M1_HAPAX_REVISION` in `m1_fw_update_bl.h` before compiling.
  `CMakeLists.txt` is never patched — `CMAKE_PROJECT_NAME` is derived automatically from
  those header values at CMake configure time. Each CI build automatically produces the next
  sequential version with no manual edits required. Local builds use the source-file
  defaults (RC=1).

- **CMake project name fully dynamic**: `CMAKE_PROJECT_NAME` (`M1_Hapax_v{MAJOR}.{MINOR}.{BUILD}.{RC}`)
  is derived entirely at CMake configure time by reading the four `FW_VERSION_*` macros from
  `m1_fw_update_bl.h`. `CMakeLists.txt` never needs to be edited for a version bump — only
  the header is the single source of truth. All output files — ELF, BIN, HEX, and `_SD.bin`
  — derive their versioned names from this variable, eliminating the separate
  `M1_RELEASE_NAME` variable.

- **Documentation: `documentation/hardware_schematics.md`** — expanded from partial 2-sheet
  extract to full 7-sheet hardware inventory. Added IC designators for NFC board (U2–U7,
  Q4), crystal refs (Y1/Y2), SWD/USB-UART header pinouts, LCD1 spec (128×64, 1/65 duty),
  J4/J5/J6/J7 connector details, IR subsystem (U6, LD1/LD2, Q3), LED indicators (D11, IC1),
  complete power-rail summary, passive component groupings (R/C/L), test points, and
  mounting holes. Capability summary updated with IR TX/RX, RGB LED, FDCAN, and corrected
  component references throughout.

- **Renamed `--c3-revision` → `--hapax-revision`** in `tools/append_crc32.py` and all
  callers (`CMakeLists.txt`, `README.md`, `CLAUDE.md`). The old `--c3-revision` alias is
  preserved for backward compatibility with existing local scripts.
- **Updated Hapax metadata magic sentinel** from `0x43334D44` ("C3MD") to `0x48415058`
  ("HAPX") in `tools/append_crc32.py` and `m1_csrc/m1_fw_update_bl.h`. The C3 name was a
  carry-over from the merged C3 fork; the new value reflects the Hapax identity. Renamed
  the `c3_magic` / `c3_addr` local variables in `m1_csrc/m1_rpc.c` to `hapax_magic` /
  `hapax_addr` accordingly.

- **Music Player** (`Games` menu): plays Flipper Music Format (`.fmf`) files from
  `SD:/Music/`. Full FMF parser (BPM, Duration, Octave, Notes), buzzer-based playback
  with progress bar and per-note display. BACK button aborts playback.
- **Field Detect** (`NFC` menu): passive NFC (13.56 MHz) and LF-RFID (125 kHz) field
  detector. Displays real-time bar indicators for both technologies and beeps on first
  detection. Powered by `m1_field_detect.c`.
- **Signal Generator** (`GPIO` menu): continuous square-wave output via the buzzer timer.
  18 frequency presets from 200 Hz to 8 kHz; UP/DOWN to change frequency, OK to
  toggle on/off. Implemented in `signal_gen.c`.
- **Buzzer continuous-tone API**: `m1_buzzer_tone_start(freq)` and `m1_buzzer_tone_stop()`
  — start/stop a tone without an auto-stop timer, used by Music Player and Signal Gen.

- Documentation governance: added "Documentation Update Rules" to `CLAUDE.md` and expanded
  `.github/GUIDELINES.md` with project-specific CHANGELOG format guidance; all future agent
  sessions are required to update `CHANGELOG.md`, `README.md`, and
  `documentation/flipper_import_agent.md` as part of every change

- Documentation: expanded `HARDWARE.md` with MCU specs, RAM, speed, and peripheral table;
  added secondary-reference note in `CLAUDE.md` pointing to new hardware schematics doc

### Fixed

- **`m1_fw_update_bl.c` — SD-card flash now succeeds**: `bl_flash_binary()` was calling
  `bl_crc_check()`, which reads the "stored CRC" from `FW_CRC_ADDRESS` (`0x080FFC14`).
  Our binary places the CRC2 magic sentinel (`0x43524332`) there, not the CRC value itself,
  so `bl_crc_check()` always returned `BL_CODE_CHK_ERROR` and flashing appeared to succeed
  but then reported failure. Fixed by replacing the call with `bl_verify_bank_crc()`, which
  correctly interprets the CRC extension block (magic/size/crc at offsets 0/4/8 from
  `FW_CRC_EXT_BASE = 0x080FFC14`).

- **Documentation: `documentation/hardware_schematics.md`** — removed `NFC_CS` and `NFC_IRQ`
  from the 125 kHz LF-RFID signal table where they were incorrectly listed; added a note
  clarifying they belong to the 13.56 MHz HF/NFC transceiver on the main board.

- **signal_gen.c**: Replace undeclared `BUTTON_EVENT_HOLD` with `BUTTON_EVENT_LCLICK` (long-press
  enum value) for UP/DOWN navigation in the signal generator screen; fixes CI build failure.

- Crash on RFID read caused by rogue `pulse_handler` call in `TIM1_CC` ISR

### Added

- **CI: Manual build-and-release workflow** (`.github/workflows/build-release.yml`):
  `workflow_dispatch`-only GitHub Actions workflow that installs the ARM GCC toolchain,
  builds the firmware with CMake + Ninja, injects CRC32 + Hapax metadata via
  `append_crc32.py`, and publishes a GitHub Release with `.elf`, `.hex`, raw `.bin`, and
  `_wCRC.bin` artifacts. Tag and release title are auto-derived from source versions but
  can be overridden as inputs.

- `documentation/hardware_schematics.md`: schematic-derived hardware reference covering ICs,
  power subsystem, RF subsystems, interface signals, and a capability assessment table mapping
  hardware evidence to firmware support status — intended as a secondary reference for AI
  agents determining potential device support beyond what official firmware exposes

**Flipper Zero Compatibility**
- Import and use Flipper Zero `.sub`, `.rfid`, `.nfc`, and `.ir` files directly from SD card
- Generic Flipper key-value file parser (`flipper_file.c`)

**Sub-GHz**
- 73 protocol decoders (up from stock): Princeton, CAME, Nice Flo, Keeloq, Security+ 1.0/2.0,
  Linear, Holtek, Hormann, Marantec, Somfy, Ansonic, BETT, Clemsa, Doitrand, Dickert, FireFly,
  CAME Twee/Atomo, Nice Flor S, Alutech AT-4N, Centurion, Kinggates Stylo, Megacode,
  Mastercode, Chamberlain 7/8/9-bit, Liftmaster 10-bit, Dooya, Honeywell, Intertechno, Elro,
  Acurite, Ambient Weather, Bresser 3ch/5in1/6in1, TFA Dostmann, Nexus-TH, ThermoPro TX-2,
  GT-WT03, Oregon v2, LaCrosse, Infactory, Scher-Khan Magicar/Logicar, Toyota, and all
  remaining Flipper gap protocols (17 newly added to reach 73 total)
- Spectrum Analyzer — visual RF spectrum display
- RSSI Meter — real-time signal strength indicator
- Frequency Scanner — find active frequencies
- Weather Station — decode Oregon v2, Acurite, LaCrosse, Infactory sensors
- Radio Settings — adjustable TX power, custom frequency entry
- Extended band support — 150, 200, 250 MHz bands added
- Record screen shows "Recording..." during capture, clears on stop
- Record complete screen shows "Recording complete" with Play/Reset/Save
- Transmit screen shows "Transmitting..." with OK to replay

**LF-RFID**
- 20+ protocol decoders: HID Generic, Indala, AWID, Pyramid, Paradox, IOProx, FDX-A/B,
  Viking, Electra, Gallagher, Jablotron, PAC/Stanley, G-Prox II, Keri, Nexwatch, Noralsy,
  Securakey, IDTECK, HID Extended, EM4100, H10301, and more
- Clone Card — write to T5577 tags
- Erase Tag — reset T5577 to factory defaults
- T5577 Info — read tag configuration block
- RFID Fuzzer — protocol testing tool
- Manchester decoder with carrier auto-detection (ASK/PSK)

**NFC**
- Tag Info — manufacturer lookup, SAK decode, technology identification
- T2T Page Dump — read and display Type 2 Tag memory pages
- Clone & Emulate — copy and replay NFC tags
- NFC Fuzzer — protocol testing tool
- MIFARE Classic Crypto1 support

**Infrared**
- Universal Remote Database — pre-built remotes for Samsung, LG, Sony, Vizio, Bose, Denon,
  and more (see `ir_database/`)
- Learn & Save — record IR signals and save to SD card
- Import Flipper Zero `.ir` files
- New database files use "IR library file" header matching Flipper format

**BadUSB**
- DuckyScript interpreter — run keystroke injection scripts from SD card
- Supports `STRING`, `DELAY`, `GUI`, `CTRL`, `ALT`, `SHIFT`, key combos, and `REPEAT`
- Place `.txt` scripts in `BadUSB/` on the SD card

**Bad-BT (Bluetooth)**
- Wireless DuckyScript — same scripting as BadUSB but over Bluetooth HID

**External Apps**
- ELF app loader — browse and launch `.m1app` files from the Apps menu

**WiFi**
- Scan — discover nearby access points
- Connect — join networks with password entry
- Saved Networks — manage stored WiFi credentials
- Status — view connection state, IP address, signal strength
- ESP32-C6 coprocessor via SPI AT interface (SPI Mode 1)

**NFC/RFID Field Detector**
- Detect external 13.56 MHz NFC and ~125 kHz RFID reader fields

**Bluetooth Device Manager**
- Scan, save, and manage BLE devices

**Dual Boot**
- Two firmware banks with CRC validation before boot
- Swap banks from menu or companion app; falls back to working bank on corruption
- DFU boot mode: hold Up+OK at power-on to enter STM32 ROM USB DFU bootloader

**RPC / Companion App**
- RPC protocol for [qMonstatek](https://github.com/bedge117/qMonstatek) desktop companion app
- Device info, firmware flash over USB, screen mirror, SD card browsing, WiFi management,
  ESP32 firmware update; `hapax_revision` field distinguishes Hapax builds from stock

**System / Stability**
- FreeRTOS heap increased from 120 KB to 256 KB
- Settings persistence — LCD brightness, southpaw mode, and preferences saved to SD card
- Southpaw mode — swap left/right button functions
- Safe NMI handler — proper ECC double-fault recovery with protected flash read helper
- Watchdog suspend/resume around long operations (flash, UART, firmware update)
- ESP32 serial flasher: MD5 verification, RX flush before retries, watchdog reset during TX
- Post-build CRC + Hapax metadata injection via `tools/append_crc32.py` (`--hapax-revision`)

## [0.8.0.0] - 2026-02-05

### Added

- Initial open source release
- STM32H573VIT6 support (2MB Flash, 100LQFP)
- Hardware revision 2.x support
