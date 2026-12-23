<!-- See COPYING.txt for license details. -->

# Sub-GHz Protocol Emulation Status

This document tracks every **Dynamic (rolling-code)** protocol implemented in the
M1 firmware, recording its current emulation capability, the technical reason for
any limitation, and where to look for new information that might unlock emulation
in the future.

**Last reviewed:** 2026-12-22

---

## Quick Summary

| Status | Count | Notes |
|--------|-------|-------|
| ✅ **Replayable** — plain OOK PWM, no cipher | 9 | No key material needed; direct OOK PWM re-encode |
| 🔑 **Replayable with manufacturer key** | 3 | Keys embedded at build time; SD card fallback supported |
| 🔒 **Custom path — special encoder** | 1 | Security+ 1.0 ternary brute-force counter mode |
| 🔁 **Exact replay — decoder-derived/custom frame encoders** | 42 | Complete saved frame fields; no unsupported fresh-code claims |
| ❌ **Not emulatable** — cipher or protocol barrier | 8 | See per-protocol notes below |

---

## ProtoPirate Kia / VAG key injection

The release workflow optionally embeds `KIA_V6_KEYSTORE_RAW` and
`VAG_AUT64_KEYSTORE_RAW` into firmware flash. Encrypted (`Encryption: 1`) files are
skipped; malformed plaintext inputs fail the build rather than silently producing
partial key data. Accepted plaintext inputs:

- Kia: a RAW file with 16 payload bytes (legacy layout: Type 11 key then Type 12
  key, each big-endian) or 32 payload bytes (Types 10, 11, 12 and 13 in order), or
  plaintext Type 10/11/12/13 entries in a standard Flipper keystore with or
  without its file header. Any non-empty subset of the four types is accepted;
  each key gets its own availability flag. Type 10 (KIA_KEY1) is the Kia V3/V4
  manufacturer key, Types 11/12 the Kia V6 AES keys, and Type 13 (KIA_KEY4) the
  Kia V5 counter-mixer key.
- VAG: 48 bytes of packed AUT64 records, either as contiguous hex or a sequential
  offset hexdump. A 64-byte dump is accepted when its final 16 padding bytes are
  zero; only the first 48 bytes are embedded.

The Actions secrets may contain just the decrypted payload lines; the `#` comments
from a local decryption report are not required. Keep real key material in Actions
secrets only, not in source, tests, or documentation. Host-side tests use synthetic
values and exercise parsing and generated-source availability flags.

The Kia V6 decoder uses the injected keys to decrypt frames and validate their
CRC. The Kia V3/V4 decoder uses the Type 10 manufacturer key for direct KeeLoq
plaintext validation (button nibble + serial low byte cross-check); without it,
V3/V4 frames still commit structurally with zeroed fields so the raw word can be
saved and replayed bitwise. The Kia V5 decoder recovers serial/button cipher-free
and uses Type 13 for the counter mixer; without it the counter reads as 0. The
V3/V4 and V5 TX encoders likewise take their key from `extra[0..7]` or the
embedded key and refuse to transmit when no key is provisioned (upstream refuses
too). The VAG decoder uses the AUT64 records to recover serial/counter fields for
type 1; type 2 uses its fixed TEA schedule. Without injected Kia or VAG type-1
keys, VAG still identifies the protocol and button but cannot recover its
encrypted fields. Keys embedded in firmware can be extracted from a firmware
image.

## Decoder and build-injected data organization

ProtoPirate frame identification is implemented in the pure-logic parse helpers
and waveform decoders under `Sub_Ghz/protocols/`: Honda Static/V1/V2
(`m1_honda_static_decode.c`, `m1_honda_v1_decode.c`,
`m1_honda_v2_decode.c`), Ford V0/V1/V2 (`m1_ford_v0_decode.c`,
`m1_ford_v1_decode.c`, `m1_ford_v2_decode.c`), Kia V0/V1/V2/V3/V4/V5/V7
(`m1_kia_v0_decode.c`, `m1_kia_v1_decode.c`, `m1_kia_v2_decode.c`,
`m1_kia_v3_v4_decode.c` + the `m1_kia_v3_decode.c`/`m1_kia_v4_decode.c`
polarity wrappers, `m1_kia_v5_decode.c`, `m1_kia_v7_decode.c`), Fiat
V0/V1/V2 (`m1_fiat_v0_decode.c`, `m1_fiat_v1_decode.c`,
`m1_fiat_v2_decode.c`), Renault V0/V1 (`m1_renault_v0_decode.c`,
`m1_renault_v1_decode.c`), Mazda V0 (`m1_mazda_v0_decode.c`), Subaru
(`m1_subaru_pp_decode.c`), Chrysler V0 (`m1_chrysler_v0_decode.c`), PSA
(`m1_psa_decode.c`), Ford V3 (`m1_ford_v3_decode.c`), Kia V6
(`m1_kia_v6_decode.c`), and VAG (`m1_vag_decode.c`). These handle frame
recognition and the protocol-specific fields documented by each decoder; they
are separate from the generic job lifecycle in `subghz_bruteforce_job.c`.

## Remaining ProtoPirate parity programme

Evaluated against RocketGod-git/ProtoPirate commit `dc3446b9` on 2026-10-17.
The remaining items are not equivalent blockers: the app helpers and all 19
placeholder automotive protocols have upstream source. Renault V1 full-key TX
now uses verified imported UID keys or the existing IV/seed recovery path.

| Item | Assessment | M1 implementation boundary |
|------|------------|----------------------------|
| Saved-capture match/update | **Portable** | Match protocol plus serial (or key when no serial is available), apply the upstream 50-count margin, and update the matched `.sub` or `.sgh` file from Receiver Info. |
| Models DB | **Implemented in this branch** | Bounded host-tested v2 parser (`Sub_Ghz/subghz_models_db.c`) + "Models DB" scene in the Proto Pirate menu: entries map Flipper preset names to M1's SI4463 AM/FM modulation presets. The Honda custom CC1101 blob has a dedicated WDS-generated HondaFM profile (15.362 ksps, 15.874 kHz deviation, 67.708 kHz nominal RX bandwidth), replacing the former FM476 approximation; selecting an entry applies the frequency/modulation and opens Read with the ProtoPirate filter. Ships as `subghz_database/models_db/models.txt` → install at `SubGHz/models_db/models.txt`. |
| Remote Analyzer | **Implemented in this branch** | Reuse the detection concepts, not the CC1101 worker: two-stage RSSI sweep (6 region-aware hopper frequencies coarse, ±300 kHz @ 20 kHz fine), AM classification by >6 dB neighbor drop, adaptive frequency smoothing, and the 5-frame sample hold are pure host-tested logic (`Sub_Ghz/subghz_remote_analyzer.c`); the async scene (`m1_subghz_scene_proto_pirate_analyzer.c`) tunes the SI4463 directly, pauses/resumes on OK, adjusts the trigger with LEFT/RIGHT, and shares the tuner scene's radio lifecycle. |
| Name-only automotive decoders | **Portable as RX decoders** | Replace all 19 placeholders with host-tested parsers and waveform decoders. A real decoder does not by itself add TX, key recovery, or private key material. **All 19 done** (Honda ×3, Ford ×3, Kia ×7, Fiat V0/V1, Renault V0, Mazda V0, Subaru, Chrysler V0). |
| Renault V1 Hitag2 full-key path | **Implemented** | Verified `hitag2_keys.txt` records generate fresh frames; unverified captures replay exactly. The faster IV/seed recovery and TX-after-recovery remain available. |

Implementation phases (each requires host tests, a firmware build, and a RAM
headroom check):

1. **Saved-capture match/update — implemented in this branch.** Pure matching
   helpers, dual-format storage scan, Serial/Btn/Cnt persistence, and Receiver
   Info Update flow; targeted host tests and the firmware build pass.
2. **Honda decoders — implemented in this branch.** Static, V1, and V2 use real
   parsers and waveform state machines with positive/negative host tests. The
   registry now reflects their dynamic AM/FM, dual-band capabilities, and the
   capture window accommodates the full V2 preamble.
3. **Ford decoders — implemented in this branch.** V0, V1, and V2 use real
   parsers and waveform decoders with positive/negative host tests. Ford V1's
   full 64-bit `Key_2` and CRC-derived `Key_3`, and Ford V2's `Tail31`/`TailRaw`,
   are persisted in both save formats and feed the existing TX encoders.
4. **Kia decoders — implemented in this branch.** V0 (including the
   Suzuki/Honda V0/Mitsubishi sub-types, persisted via the upstream-compatible
   `Type:` field), V1, V2, the shared V3/V4 core with polarity-filtered
   wrappers, V5 (mixer counter recovery gated on the Type 13 key), and V7
   (complemented-word CRC-8 gate) are real host-tested waveform decoders.  The
   V0 encoder was brought to the upstream wire format (symmetric PWM pairs,
   CRC-8 poly 0x7F, 1500/1500 copy separator, lone 1000 µs commit gap) — the
   previous asymmetric-pair/XOR-CRC output could not be decoded by the upstream
   algorithm at all.  The V3/V4 encoder now encrypts with the manufacturer key
   directly (no KeeLoq simple learning) and both it and the V5 encoder refuse
   to transmit without key material (upstream behaviour); the V7 encoder's
   Manchester pair emission, saved-key field layout, and 15-pair tail pass were
   aligned with upstream.  Two capture-pipeline caveats were fixed alongside:
   the pulse handler and the offline RAW decoder now keep an undecoded buffer
   open across 1.5–5 ms gaps (`INTERPACKET_REOPEN_MAX`), so long-symbol frames
   (Kia V1 te_long = 1.6 ms, Honda V1 2 ms, Ford V0's 3.5 ms mid-frame gap)
   accumulate instead of being shredded at every long pulse, and
   `PACKET_PULSE_COUNT_MAX` grew 1088 → 1280 to hold gapless Kia V2 two-burst
   uploads.  Kia V1/V2 commit gating is stricter than upstream by design:
   frames whose leading symbols were reconstructed through hidden-pair recovery
   additionally require a valid CRC-4, which drops tail-truncated phantom
   commits (model-validated: no legitimate frame lost; shifted commits reduced
   to the 1/16 CRC-collision residual).
5. **Fiat/Renault decoders — implemented in this branch.** Fiat V0
   (differential Manchester, hop/fix split, end-byte button; M1 seeds a
   leading 1 on a `te_long`-high first data pulse, fixing an upstream
   mis-decode of bit-63-set frames, and commits at the trailer/buffer end
   because M1's 25 ms hard gap never delivers upstream's next-burst commit
   artifacts), Fiat V1 (dual timing variants A 250/500 and B 100/200,
   structural commit plus validation against the 9 public known BCM/Hitag2
   keys, auxiliary fields packed into an 8-byte `Key_2`), and Renault V0
   (te 125/250, 82-bit frame, C1/C2 checksum gate) are real host-tested
   waveform decoders.  Renault V0's 18-bit tail word persists as the
   upstream-spelled `Key2:` field in both save formats, and its encoder
   replays captured frames verbatim when `Key2` is present — the upstream
   rebuild model does not fold the serial into the parity bits and fails
   the decoder's checksum gate for ~255/256 serials (an upstream
   limitation, documented here rather than silently "fixed" with invented
   crypto). Fiat V1 TX uses a verified known/imported key when available and
   emits timing variant A. Fiat V1 variant-B captures only reach the decoder
   once a ≥1.5 ms gap or the buffer cap ends the capture, so a continuous
   >6-frame variant-B stream would overflow before decode — not observed
   with normal button presses. Fiat V1/V2 and Renault V1 also accept verified
   keys from `SubGHz/assets/hitag2_keys.txt`; see below.
6. **Remaining automotive decoders — implemented in this branch.** Mazda V0
   (Manchester, 0xD7/0x5A sync-tail bytes, bytewise-sum checksum), Subaru
   (PWM 800/1600 µs, structural only — upstream has no checksum and its own
   validity flag is inconsistent even for upstream-encoder output, kept
   faithful), and Chrysler V0 (300 µs short marks, 3400/3700 µs long marks,
   80-bit dual payload with seed/XOR-transform blocks and a 16-bit second
   wire word) are real host-tested waveform decoders.  Chrysler's upstream
   decoder arms on the 15.6 ms frame gap that M1's capture model
   hard-separates, so the M1 decoder additionally re-runs the upstream
   machine pre-armed in its Data state — both passes are structural-gate
   protected.  Chrysler's second wire word persists as a 2-byte `Key_2` and
   reloads into a verbatim replay path (extra[9..10]) that coexists with the
   encoder's plaintext-block rebuild path; the full loop (plaintext rebuild
   → decode → verbatim replay → identical decode) is host-tested.  Subaru
   (800/1600/200 µs) and Chrysler (300/3400/3700 µs, 80-bit) registry
   timings were corrected to upstream, the proto-pirate catalog entries
   match, and the generic PWM replay flags were removed from all three.
7. **Models DB — implemented in this branch.** The v2 models-file parser
   (`Sub_Ghz/subghz_models_db.c`, pure logic, 20 host tests) validates the
   header, bounds names/frequencies, skips unknown presets and out-of-range
   frequencies, and maps Flipper preset names to M1's SI4463 modulation
   presets. The published Honda `FuriHalSubGhzPresetCustom` CC1101 blob maps to
   the dedicated WDS-generated HondaFM profile (15.362 ksps, 15.874 kHz
   deviation, 67.708 kHz nominal RX bandwidth) instead of the former FM476
   approximation. The "Models DB" scene in the Proto Pirate
   menu lists entries from `SubGHz/models_db/models.txt` on the SD card
   (shipped in the repo as `subghz_database/models_db/models.txt`), applies
   frequency + modulation through the existing config seam, and opens the
   Read scene with the ProtoPirate filter; a missing/invalid database or an
   unmappable frequency shows a plain info screen.
8. **Remote Analyzer — implemented in this branch.** The detection core is
   pure host-tested logic (`Sub_Ghz/subghz_remote_analyzer.c`, 23 tests):
   coarse/fine peak tracking, AM classification by steep (>6 dB) neighbor
   drop at the fine peak, adaptive EMA frequency smoothing (with a
   first-sample initialization fix — upstream's smoother starts from
   uninitialized heap), the upstream sample-hold delivery policy, and
   nearest-frequency rounding.  The "Remote Analyzer" scene in the Proto
   Pirate menu drives the SI4463 directly with a tick-chunked scan
   (≤ ~25 ms per tick, instant BACK cancellation, the tuner scene's radio
   lifecycle), pausing on OK and a LEFT/RIGHT trigger adjustment.  M1 has
   no narrow-BW second stage, so the fine sweep runs with the normal RX
   config — the documented SI4463 adaptation.  **On-device detection
   validation is still outstanding** (requires hardware + a live fob).
9. **Closeout — done in this branch.** Full host suite (218 suites) and
   firmware build pass; RAM 568,904 B / 640 KB (86.81%), FLASH 914,940 B /
   1023 KB (87.34%); the protocol/feature inventories and this matrix are
   updated, and the temporary `PHASE_CHECKLIST.md` was removed.

### On-device validation outstanding

All of the above is host-tested only (synthetic waveforms, model-validated).
Before relying on these features with real fobs, the following need hardware
validation (none were RF-tested on-device):

- Each new automotive decoder against a live fob (frame identification and
  Serial/Btn/Cnt fields), especially the Kia V1 path that depends on the
  1.5–5 ms gap-reopen capture change, and the gap-reopen change's effect on
  unrelated protocols in noisy environments.
- Saved-capture replay round trips on air for the corrected TX encoders
  (Kia V0 symmetric-PWM wire format, Kia V7 Manchester polarity, Renault V0
  and Chrysler V0 verbatim replay, Fiat V1 variant-A emission).
- The Models DB scene flow with `SubGHz/models_db/models.txt` installed.
- The Remote Analyzer's detection accuracy (frequency estimate, AM verdict)
  against known fobs on both bands.
- Kia V3/V4/V5 field validation with provisioned keystore types 10/13.

The working phase checklist was tracked in `PHASE_CHECKLIST.md` on the
`feature/protopirate-parity` branch and removed at closeout.

## PSA TEA-mode brute-force key recovery

PSA frames that fail the Direct-XOR (type 0x23) decode use a TEA-based scheme
(reference type 0x36) whose cleartext can only be recovered by a key search.
The port from RocketGod-git/ProtoPirate (`protocols/psa_crypto_bf.c`) is:

- **Decoder** (`Sub_Ghz/protocols/m1_psa_decode.c`): structurally valid frames
  whose Direct-XOR path fails are still identified as PSA and surfaced with
  `serial_number == 0` ("needs brute force") and the 16-bit Key_2 word in the
  `rolling_code` slot.  The Read-scene save paths (manual and autosave) write
  such captures as Flipper Key `.sub` files with a `Key_2:` line.
- **Parser/saver** (`m1_csrc/flipper_subghz.c`): `Key_2:` is parsed into
  `flipper_subghz_signal_t.key_2`/`has_key_2`;
  `flipper_subghz_save_key_with_key2()` persists it and
  `flipper_subghz_save_psa_recovered()` writes the post-search write-back set
  (Key, Key_2, Serial, Btn, Cnt, Type 0x36, CRC, Seed).
- **Search core** (`Sub_Ghz/subghz_psa_bruteforce.c`, pure logic, host-tested):
  the upstream two-phase search — phase 1 derives a per-candidate 128-bit
  working key by two scheduled TEA encryptions over the range
  0x23000000–0x23FFFFFF; phase 2 XORs a fixed schedule with candidates over
  0xF3000000–0xF3FFFFFF.  Hits are confirmed by a 24-bit echo check plus an
  additive CRC-8 (phase 1) or CRC-16/0x8005 (phase 2).  Progress, result and
  cancellation ride the generic `subghz_bruteforce_job_t` lifecycle.
- **UI** (Proto Pirate → Brute Force,
  `m1_csrc/m1_subghz_scene_proto_pirate_bruteforce.c`): file-browser pick of a
  PSA `.sub` with `Key_2:`, search on a low-priority worker task with a live
  progress bar (2 × 2^24 candidates worst case — minutes; BACK cancels), and
  OK saves `<name>_recovered.sub` with the recovered fields.

The upstream Renault V1 Hitag2 IV search is also ported
(`Sub_Ghz/subghz_renault_v1_bruteforce.c`): M1's Renault V1 decoder recovers
serial/button/counter cipher-free, so the 2^18-candidate IV search exists to
recover the 32-bit seed needed for **TX after recovery** — implemented in
`Sub_Ghz/subghz_renault_v1_encoder.c` (seed-path `hitag2_encrypt_frame` port +
the 1295-entry upload waveform builder).  Renault V1 captures are saved in the
upstream-compatible layout (Key = frame bytes 0..7, Key_2 = bytes 8..10).  In
the Proto Pirate → Brute Force scene, a Renault V1 hit offers Emulate (RIGHT):
a fresh frame with an incremented counter is synthesized and handed to the
Read Raw scene for async TX, and the recovered capture is saved with Seed +
Recovered: 01 (upstream write-back set).  Kia V6 and VAG AUT64 have **no**
search upstream — both use provisioned keys there exactly as M1's
build-injected keystores do.

### HiTag2 key import and full-key recovery

`SubGHz/assets/hitag2_keys.txt` accepts Flipper/doctor-firmware `UID KEY EPOCH
SEED` records. Keys and epochs are used only after reproducing the captured
hop; Fiat and standard byte orders are both tried. Fiat V1/V2, Renault V1, and
Hitag2 RKE then generate fresh frames through the normal saved-file TX path,
while unverified Fiat V2 and Renault V1 captures replay their complete frames.
Hitag2 RKE persists the full 32-bit keystream and FoxFW `Data`; its recovered
key is stored in standard byte order and TX stops at the 10-bit counter wrap so
an equivalent key can be re-fit from fresh captures.

The same Brute Force scene also performs two-capture Fiat V1/V2 and Hitag2 RKE
full-key recovery. The second capture must have the same UID and a different hop.
`Sub_Ghz/subghz_hitag2_hell.c` streams all 2^19 candidates through qDoctor's
32-lane Hitag2 Hell CPU kernel and verifies each state immediately, avoiding
multi-megabyte candidate and result arrays. All four Fiat V2 IV interpretations
are checked. The existing low-priority worker reports progress and BACK cancels;
a successful key is saved in the UID database for subsequent fresh-frame TX.
Real FCA button-flag frames and checked Maserati frames remain exact-replay
only; no unvalidated hop is synthesized.

Microchip HCS361/HCS362 captures retain their decoded line variant and chip
status. When a keystore entry reproduces the captured button/discriminator and
counter, the custom encoder advances the counter, regenerates the chip CRC, and
transmits in all six HCS361 PWM/PIWM modes or HCS362 PWM/Manchester mode.
Unknown or mismatched keys reject TX. Chrysler-CarRemote additionally has exact
sync/preamble/two-packet fixed-code TX, and HT680 has validated 41-symbol TX.

## ProtoPirate TX encoders (PSA / Kia V6 / VAG)

The upstream encoder/transmit paths are ported for the three protocols whose
crypto M1 fully implements:

- **PSA** (`Sub_Ghz/subghz_psa_encoder.c`): type 0x23 (inverse direct-XOR
  network with the nibble-search checksum validation) and type 0x36 (TEA
  re-encryption with the working key derived from the recovered serial).
  TX is offered as Emulate (RIGHT) on the Brute Force scene's found screen —
  a fresh frame with an incremented counter is written as a temp Flipper RAW
  `.sub` and handed to the Read Raw scene's async TX.
- **Kia V6** (`Sub_Ghz/subghz_kia_v6_encoder.c`): AES-128-ECB payload
  encryption (keystore halves via `m1_kia_v6_keys_builtin`) + the 1928-entry
  upload builder, dispatched through the standard KEY replay pipeline
  (`subghz_proto_pirate_encode` custom-encoder seam).  M1 captures persist
  `Btn:`/`Fx:` on save (the decoder surfaces Fx in the aux `key2` slot);
  the replay converter parses `Btn:`/`Fx:` lines back in.  Keystore-gated:
  TX returns an error in public builds without the injected keys.
- **VAG** (`Sub_Ghz/subghz_vag_encoder.c` + AUT64 encrypt port in
  `Sub_Ghz/protocols/m1_aut64.c`): all four frame types (types 1/3/4 AUT64,
  type 2 fixed-schedule TEA; Passat type-1 with type byte 0x00 is emitted as
  type 2, as upstream).  M1 captures persist Key/`Key_2:`/Serial/Btn/Cnt/Type
  on save (the decoder surfaces Key2+type in the aux slot); the converter
  accepts both `Key_2:` and legacy `Key2:` plus `KeyIdx:`.  The rolling counter
  auto-increments per TX (reference behaviour).  AUT64 key auto-detection
  trial-decrypts the original capture per key when the file lacks `KeyIdx:`.

Note (decoder robustness): the Kia V6 and VAG decoders read fixed pulse
windows, and the live packetizer appends the closing inter-packet gap to
the pulse buffer before decode (`subghz_pulse_handler()` in
`Sub_Ghz/m1_sub_ghz_decenc.c`), so a real capture always ends in an
unclassifiable duration — merged with the final data pulse when the frame
ends low (always the case for VAG: every valid dispatch byte is even, so
the last wire bit is 1).  Both decoders therefore treat an unclassifiable
trailing duration as end-of-frame once the window is full, padding the
merged-away trailing cell(s) with the merged pulse's level (VAG pads up to
2 cells; Kia V6 pads up to 2, with wrong guesses rejected by the
fx/AES/CRC validation in `m1_kia_v6_parse()`).  Synthetic test feeds no
longer need to exclude the trailing separator — the regression suites
exercise both the merged and separate trailing-gap shapes
(`tests/test_kia_v6_decode.c`, `tests/test_vag_decode.c`).

Build-injected data is likewise protocol-specific:

- Kia V6 and VAG AUT64 key data are generated by
  `scripts/gen_protopirate_keys_builtin.py` from the
  `KIA_V6_KEYSTORE_RAW` and `VAG_AUT64_KEYSTORE_RAW` release secrets and
  declared in `Sub_Ghz/subghz_protopirate_keys_builtin.h`.
- Nice FloR-S and Alutech AT-4N use separate 32-byte cipher tables, generated
  by `scripts/gen_nice_flor_s_table_builtin.py` and
  `scripts/gen_alutech_at_4n_table_builtin.py` from their respective release
  secrets.

The key data and cipher tables are inputs to their specific decoders or
protocol operations, not a shared search table or brute-force engine. Keep
their parsing and interpretation protocol-specific; the generic lifecycle
module owns only job status, progress, result, and cancellation state.

---

## ✅ Replayable — Plain OOK PWM (no cipher needed)

These protocols use simple counter-increment or fixed rolling-code counters with no
encryption.  The M1 firmware re-encodes them from the stored key value + TE timing
directly via `subghz_key_resolve_timing()` + `subghz_key_encode_pwm()`.
All carry `SubGhzProtocolFlag_PwmKeyReplay` in the registry.

| Protocol | Bits | Freq | Notes |
|----------|------|------|-------|
| **CAME TWEE** | 54 | 433 MHz | Counter in upper byte; no crypto |
| **CAME Atomo** | 62 | 433 MHz | Counter-edit supported (P4); LFSR cipher ported — self-contained, no external table needed |
| **Nice FloR-S** | 52 | 433 MHz | Counter-edit supported (P3); 32-byte rainbow table injected at build time via `NICE_FLOR_S_RAINBOW_TABLE` secret |
| **Alutech AT-4N** | 72 | 433 MHz | Counter-edit supported (P4); TEA cipher ported; 32-byte rainbow table injected at build time via `ALUTECH_AT_4N_RAINBOW_TABLE` secret. **Table not yet sourced from public sources** — Flipper/Momentum asset is AES-encrypted; no plaintext equivalent found in rtl_433 or other public decoders. Shows "table?" placeholders until the secret is set. |
| **KingGates Stylo4k** | 60 | 433 MHz | Counter-based OOK PWM; no crypto |
| **Scher-Khan Magicar** | 64 | 433 MHz | OOK PWM counter; no crypto |
| **Scher-Khan Logicar** | 64 | 433 MHz | OOK PWM counter; no crypto |
| **Toyota** | 64 | 433 MHz | OOK PWM rolling counter; no crypto |
| **DITEC_GOL4** | 40 | 433 MHz | OOK PWM counter-based; no crypto |

---

## 🔑 Replayable with Manufacturer Key (KeeLoq cipher family)

These protocols use the **KeeLoq NLFSR block cipher** for hop-word
encryption.  The device key is derived from the serial number plus the
manufacturer's 64-bit master key.  M1 implements full counter-mode replay:
decrypt the captured hop word → increment the 16-bit rolling counter →
re-encrypt → transmit as OOK PWM.

**Supported learning types:** Simple (1), Normal (2), Secure (3),
Magic XOR Type 1 (4), and FAAC SLH (5).  Types 4 and 5 are parsed from key
files; type 4 (Beninca and similar) is fully replay-capable; type 5 (FAAC SLH)
is stored but the encoder refuses to replay because the seed required for
device-key derivation is not available from the `.sub` file.

**Key delivery:** Manufacturer keys are embedded directly into the firmware at build time
via `scripts/gen_keeloq_mfkeys_builtin.py` and the `KEELOQ_KEY_VAULT` GitHub Actions
secret (Flipper-compatible — keys never appear on the SD card).  When no built-in keys
are present (public/CI builds without the vault), the firmware falls back to the SD card:
`0:/SUBGHZ/keeloq_mfcodes.enc` (AES-256-CBC encrypted) or the legacy plaintext
`0:/SUBGHZ/keeloq_mfcodes` (auto-migrated on first load).

**Supported file formats** (both may coexist in the same file):

```
# Compact format (one entry per line)
AABBCCDDEEFFAABB:2:ManufacturerName    # type 2 = Normal Learning
AABBCCDDEEFFAABB:1:ManufacturerName    # type 1 = Simple Learning
AABBCCDDEEFFAABB:4:ManufacturerName    # type 4 = Magic XOR Type 1
AABBCCDDEEFFAABB:5:ManufacturerName    # type 5 = FAAC SLH

# RocketGod multi-line format (as exported by the SubGHz Toolkit for Flipper Zero)
Manufacturer: ManufacturerName
Key (Hex):    AABBCCDDEEFFAABB
Key (Dec):    <decimal — ignored>
Type:         2
------------------------------------
```

Manufacturer keys are embedded at build time via `scripts/gen_keeloq_mfkeys_builtin.py`
and the `KEELOQ_KEY_VAULT` CI secret, or can be loaded from the SD card as a fallback
(`0:/SUBGHZ/keeloq_mfcodes.enc` or `0:/SUBGHZ/keeloq_mfcodes`).

| Protocol | Bits | Cipher / Learning | Notes |
|----------|------|-------------------|-------|
| **KeeLoq** | 64 (Flipper) | KeeLoq; Normal or Simple Learning | Most common garage remote standard in EU/NA |
| **Star Line** | 64 (Flipper) | KeeLoq; Normal or Simple Learning | Russian car alarm OEM variant |
| **Jarolift** | 64 (Flipper) | KeeLoq; Normal or Simple Learning | Roller shutter / blind remote |

> **Note on bit widths:** M1 native captures produce 66-bit (KeeLoq) or 72-bit (Jarolift)
> frames.  The counter-mode encoder only handles the 64-bit **Flipper-format** layout.
> Use a Flipper Zero to capture `.sub` files with the `Manufacture:` field populated —
> these import and replay correctly via `sub_ghz_replay_flipper_file()`.

### Where to get manufacturer keys

Keys are delivered at **build time** via the `KEELOQ_KEY_VAULT` GitHub Actions secret —
set this secret to the full text of a key file (RocketGod format or compact
`HEX:TYPE:NAME` format) and `scripts/gen_keeloq_mfkeys_builtin.py` will embed the keys
directly into the firmware binary.  Keys embedded this way never appear on the SD card.

The following sources provide key files that can be loaded into `KEELOQ_KEY_VAULT`:

1. **RocketGod's SubGHz Toolkit** (Flipper Zero app store) — exports a `keeloq_mfcodes`
   file containing all community-sourced manufacturer keys in the format M1 already
   parses.  This is the primary source.
   - App: `Applications > Sub-GHz > SubGHz Toolkit`
   - Output file: `SD:/subghz/assets/keeloq_mfcodes`
   - Paste the file contents into the `KEELOQ_KEY_VAULT` repository secret.

2. **Flipper Zero firmware keystores** (community-maintained):
   - [`flipperdevices/flipperzero-firmware` — `assets/subghz/keeloq_mfcodes`](https://github.com/flipperdevices/flipperzero-firmware)
   - [`DarkFlippers/unleashed-firmware` — `assets/subghz/keeloq_mfcodes`](https://github.com/DarkFlippers/unleashed-firmware)
   - [`Next-Flip/Momentum-Firmware` — `assets/subghz/keeloq_mfcodes`](https://github.com/Next-Flip/Momentum-Firmware)

3. **Community databases** — search GitHub for `keeloq_mfcodes` to find community-curated
   expansions with 100+ manufacturer entries covering BFT, CAME, Nice, Faac (non-SLH),
   Roger, Beninca (non-ARC), Aprimatic, Ditec, Gibidi, Doorhan, AEHS, Allmatic, Erreka,
   Mpower, Marantec (KeeLoq-variant products), etc.

**SD card fallback** (for users without the vault secret): place a key file at
`0:/SUBGHZ/keeloq_mfcodes.enc` (AES-256-CBC encrypted) or `0:/SUBGHZ/keeloq_mfcodes`
(plaintext — auto-migrated to encrypted on first load).  This path is supported but not
recommended for production builds.

---

## 🔒 Custom Encoder Path

| Protocol | Freq | Approach | Status |
|----------|------|----------|--------|
| **Security+ 1.0** | 315/390 MHz | Ternary encoding (0/1/2 symbols); brute-force counter mode | ✅ Implemented — `Sub_Ghz/subghz_secplus_v1_encoder.c`; the saved counter value is incremented and all three ternary symbols are tried in sequence |

---

## 🔁 Decoder-derived exact replay (reviewed 2026-12-22)

These M1 encoders reproduce a captured frame from persisted fields. An upstream
"decode-only" annotation is not treated as a replay barrier when the wire format
is known and every required byte is available. These paths do not infer a fresh
rolling code; fresh-code TX remains limited to the separately documented keyed
algorithms. TX→decoder host tests cover each row, but external off-air fixtures
remain necessary for independent RF validation.

| Protocol | TX decision | Persistence and compatibility |
|----------|-------------|-------------------------------|
| **X10** | Exact constant-short-HIGH replay | Existing saved key |
| **FireCracker** | Exact constant-short-HIGH replay | Existing saved key |
| **CodeAlarm-FRDPC2002** | Exact replay; folded ID/button retained | Ordinary key persistence |
| **MIC6SC2-CarRemote** | Exact replay | Bit-length-aware 0–3-byte auxiliary word |
| **Siemens-5WY72XX** | Exact replay | Four-byte auxiliary word |
| **Alps-FWB1U545** | Exact replay | Ten-byte Raw plus FoxFW Key/Data; legacy no-Raw import retained |
| **Cardin S508** | Exact replay | High/low 64-bit Key/Data words |
| **Renault 1-Button** | Exact replay | Auxiliary word retained |
| **Isuzu Static** | Exact replay | Existing saved key |
| **Kia Mobis** | Exact replay | Auxiliary word retained |
| **Kia Denso** | Exact replay | Six-byte prefix retained |
| **Kia Forte** | Exact replay | Three-byte prefix retained |
| **Opel V0** | Exact replay with nominal reference timing | All 62–66 bits and trailing seed retained |
| **Opel V1** | Exact replay with XTEA tail validation | Complete 93-bit frame and 29-bit auxiliary word |
| **JLR V2** | Locked/encrypted exact replay; existing open next-counter TX retained | Complete 18-byte payload and CRC retained |
| **Honda V5** | Exact 135-bit TX with regenerated CRC; exact 168-bit TX | 168-bit TX requires both 64-bit words and raw[16..21]; older tail-less files stay receive-only |
| **Honda-KR5V2X1X** | Exact replay | Seven-byte auxiliary word |
| **Opel-Mokka** | Exact replay | First 82-bit packet and 18-bit auxiliary word |
| **Continental-KR5V2X** | Exact replay | Complete Raw frame; FoxFW Continental RKE alias retained |
| **Renault V2** | Exact replay | Data2/Key_2 tail retained |
| **Honda V7** | Exact replay | Mode/CRC/Tail/Data fields retained |
| **Nidec RKE** | Exact replay | Security auxiliary word retained |
| **VAG Polo** | Exact replay | Hdr/ButtonRaw/Data fields retained |
| **Honda V4** | Exact replay | Decoder fields retained |
| **Fiat Ducato V0** | Exact replay | CRC/Hop/Data fields retained |
| **BMW V2** | Exact replay | Serial/Cnt/Hdr/Trl fields retained |
| **GM RFA** | Exact replay | Three-byte prefix retained |
| **Isuzu Rolling** | Exact replay | Trailer retained |
| **Chevrolet V0** | Exact replay | Seed retained |
| **Subaru V2** | Exact replay | Complete 128-bit Key/Key_2 |
| **Toyota (FoxFW)** | Exact B- and C-variant replay | Toyota/Tail fields retained |
| **Renault/xHorse V4** | Exact replay | Data2/Data fields retained |
| **Honda V10** | Exact replay | Flags/Status/Tail/Data fields retained |
| **Honda V9** | Exact replay with regenerated CRC | Seventeen-byte Data and FoxFW metadata; zero/max serial and fingerprint gates enforced |
| **LDV V0** | Exact replay | Complete 128-bit Key/Key_2 |
| **Volvo S40** | Exact replay | Ordinary 64-bit key persistence |
| **BMW FZV** | Exact four-copy replay | Ordinary 64-bit key persistence; opaque rolling bytes are not advanced |
| **Nissan V0** | Exact replay | Ordinary 64-bit key persistence; opaque rolling bytes are not advanced |
| **Lexus UX** | Exact four-copy replay with regenerated CRC-16 | Code/ID/button and auxiliary word retained |
| **Lexus V0** | Exact replay | Complete 28-byte Raw required; older files without Raw stay receive-only |
| **HondaV2&V3** | Exact V2 replay from packed fields; exact fixed/hopping V3 replay | V3 requires complete 15-byte Raw; older V3 files without Raw stay receive-only |
| **RojaFlex-Remote** | Exact 88-bit CRC and 72-bit bridge replay | Key/Key_2 already preserve every payload bit |
| **Elero** | Exact replay with regenerated whitening and CRC-checked frame | Complete de-whitened 29–40-byte Raw required; older valid-width files without Raw stay receive-only |
| **Somfy-IOHC** | Exact replay with regenerated UART framing | Complete 11–34-byte Raw including AES-MAC required; older files without Raw stay receive-only |

The real Saved→Emulate converter uses `flipper_subghz_load_key_file()` so the
validated loader's complete auxiliary fields, raw frames, and presence flags
match these tables. Live decoding forwards the complete frames required by
Elero, Somfy-IOHC, Lexus V0, and HondaV2&V3 through `subghz_decenc_read()`;
LDV V0 and PSA 2-Button persist their 8-byte and 2-byte auxiliary words. The
`subghz_capture_integration` suite covers decoder → live read → save → reload,
while the codec suites cover save/reload → TX → decoder for both file formats.

For the opaque rolling fields in this table, exact replay is the documented TX
boundary. A new frame is synthesized only where a validated counter/cipher
implementation already exists elsewhere in this document. Source-backed cipher
barriers remain listed below; incomplete persistence is never filled with
invented bytes.

---

## ❌ Not Emulatable (current state, 2026-12-22)

### Security+ 2.0
- **Modulation:** FSK, 303/315/390 MHz
- **Barrier:** Bidirectional challenge-response.  The opener sends a challenge; the remote
  must sign it with its private key.  There is no static "next counter" to predict — the
  response changes every transmission in a way that requires the remote's secret.
- **Reference:** [`argilo/secplus`](https://github.com/argilo/secplus) — full protocol
  documentation and Python implementation; confirms bidirectional requirement.
- **What to watch:** If the challenge-response mechanism is ever bypassed via a known
  plaintext attack or if a static-seed variant is discovered, check argilo/secplus
  issue tracker and `DarkFlippers/unleashed-firmware` protocol commits.

---

### FAAC SLH (SelfLearning Hopping)
- **Modulation:** Manchester-encoded OOK, 433.92/868 MHz, 64 bits
- **Packet layout:** bits 0–31 = encrypted rolling code; bits 32–59 = 28-bit serial;
  bits 60–63 = button code
- **Barrier:** Proprietary stream cipher.  The encryption is applied to the rolling code
  portion using a per-remote seed.  Unlike KeeLoq, there is no documented manufacturer
  master key — each remote derives its own stream cipher state during the learning
  procedure with the operator.  The algorithm has not been publicly documented as of
  this review date.
- **What to watch:**
  - [`DarkFlippers/unleashed-firmware`](https://github.com/DarkFlippers/unleashed-firmware) —
    check `lib/subghz/protocols/faac_slh.c` for any new decryption fields.
  - [`flipperdevices/flipperzero-firmware`](https://github.com/flipperdevices/flipperzero-firmware) —
    upstream protocol commits.
  - Academic conference proceedings (Black Hat EU, USENIX Security) for RF rolling code
    research — FAAC SLH has been studied but the cipher has not been publicly broken.
  - If a `Seed:` or `MasterKey:` field ever appears in Flipper `.sub` files for FAAC SLH,
    that would indicate a replay path has been found.

---

### Somfy Telis (RTS)
- **Modulation:** Manchester-encoded OOK + XOR obfuscation, 433.42 MHz, 56 bits
- **Packet layout:** enc_key (4b) | checksum (4b) | command (8b) | rolling_code (16b) | address (24b)
- **Barrier:** Per-remote rolling code with no manufacturer master key.  The rolling code is
  seeded during pairing and never repeats.  The XOR obfuscation is publicly known (see
  Flipper source) but is not the barrier — the barrier is that the receiver only accepts
  the *next expected* code from a specific paired address.  Re-transmitting a captured
  code will work exactly once; predicting the next code requires knowing the 16-bit counter
  state, which increments unpredictably from the attacker's perspective.
- **What to watch:**
  - [`Nickfost/somfy-rts-protocol`](https://github.com/Nickfost/somfy-rts-protocol) and
    related RTS research — the XOR table is fully documented but no counter-predict attack
    exists.
  - If a static "test mode" code or factory reset sequence is discovered, it could allow
    pairing a cloned remote.  Watch Flipper community forums.

---

### Somfy Keytis (RTS variant)
- **Modulation:** Manchester-encoded OOK, 433.42 MHz, 80 bits
- **Barrier:** Same architecture as Somfy Telis (RTS) — per-remote paired rolling code;
  no manufacturer master key.  Longer frame but identical cryptographic barrier.
- **What to watch:** Same sources as Somfy Telis above.

---

### Revers_RB2
- **Modulation:** Manchester-encoded OOK, 433.92 MHz, 64 bits
- **Barrier:** Rolling code with no publicly documented decryption algorithm.  The protocol
  is used by Revers (Eastern European gate/barrier brand).  Momentum firmware includes
  a decoder but no encoder.
- **What to watch:**
  - [`Next-Flip/Momentum-Firmware`](https://github.com/Next-Flip/Momentum-Firmware) —
    `lib/subghz/protocols/revers_rb2.c` — watch for an encoder being added.
  - GitHub search: `Revers_RB2 encoder` or `Revers gate replay`.

---

### KIA Seed
- **Modulation:** OOK PWM, 433.92 MHz, 61 bits
- **Barrier:** Non-standard encoding — preamble detection requires >15 short pairs followed
  by a long+long start bit.  The rolling code uses a seed-based PRNG that is not
  compatible with the standard OOK PWM key encoder.  The seed derivation algorithm has
  not been publicly documented.
- **What to watch:**
  - Automotive RF security research — KIA/Hyundai remote entry has been studied by
    academic groups.  Search: `KIA remote entry rolling code attack` in IEEE/USENIX
    proceedings.
  - [`DarkFlippers/unleashed-firmware`](https://github.com/DarkFlippers/unleashed-firmware)
    protocol commits for `kia_seed`.

---

### Beninca ARC
- **Modulation:** OOK PWM, 433.92 MHz, 128 bits
- **Barrier:** AES-128 encrypted rolling code.  The 128-bit frame contains the AES
  ciphertext; decryption requires the Beninca manufacturer AES key, which is not
  publicly available.  The decoder extracts the unencrypted serial and counter fields
  from the frame header without performing AES decryption.
- **What to watch:**
  - [`Next-Flip/Momentum-Firmware`](https://github.com/Next-Flip/Momentum-Firmware) —
    `lib/subghz/protocols/beninca_arc.c`.  If Momentum ever adds a `MasterKey:` field
    and encoder, a similar approach could work here.
  - Academic research: `Beninca ARC AES key extraction` — side-channel attacks on the
    remote hardware could expose the key.

---

### Hörmann BiSecur
- **Modulation:** Manchester-encoded OOK (IEEE 802.3 biphase), **868 MHz**, 176 bits
- **Barrier:** AES-128 encrypted, 868 MHz band.  The 22-byte frame is AES-encrypted;
  the manufacturer key has not been publicly documented.  The decoder captures the raw
  frame and extracts the unencrypted message type byte.
- **What to watch:**
  - [`Next-Flip/Momentum-Firmware`](https://github.com/Next-Flip/Momentum-Firmware) —
    `lib/subghz/protocols/hormann_bisecur.c`.
  - Hörmann SDK / installer manuals sometimes leak key material; search:
    `Hormann BiSecur SDK` or `BiSecur AES key`.
  - Note: M1 hardware supports 868 MHz — the radio configuration and decode path are
    already in place.  Only the AES key material is missing.

---

## Research Resources

| Resource | URL | Notes |
|----------|-----|-------|
| argilo/secplus | https://github.com/argilo/secplus | Security+ 1.0/2.0 full documentation |
| Flipper firmware | https://github.com/flipperdevices/flipperzero-firmware | Primary upstream for protocol decoders |
| Unleashed firmware | https://github.com/DarkFlippers/unleashed-firmware | Largest extended protocol set |
| Momentum firmware | https://github.com/Next-Flip/Momentum-Firmware | Another major fork; often first to add new encoders |
| Flipper forum | https://forum.flipper.net | Community discussion on RF protocols |
| Signal ID Wiki | https://www.sigidwiki.com | Signal identification for unknown protocols |
| RTL-SDR Blog | https://www.rtl-sdr.com | RF reverse engineering news |
| RocketGod SubGHz Toolkit | Flipper app store | KeeLoq manufacturer key exporter |
| GitHub topic: keeloq | https://github.com/topics/keeloq | Community KeeLoq tools |
| GitHub topic: rolling-code | https://github.com/topics/rolling-code | Broader rolling code research |

---

## Update Checklist (for each review)

When reviewing this document (suggested: each time a new Sub-GHz protocol is added or
when a new Flipper/Momentum firmware release is published):

1. **Check Momentum `lib/subghz/protocols/`** — look for new `*_encoder.c` files for any
   protocol listed as ❌ above.  If found, assess portability to M1.
2. **Check Unleashed firmware diff** since last review date — same directory.
3. **Update `KEELOQ_KEY_VAULT`** from the latest RocketGod toolkit export to pick up new
   manufacturer entries added by the community, then trigger a release build.
4. **Update the "Last reviewed" date** at the top of this file.
5. **Move any newly-emulatable protocol** from ❌ to the appropriate ✅ or 🔑 section.

---

## Appendix A — Investigation of issue #551 attachments

Issue [#551](https://github.com/hapaxx11/M1/issues/551) ("subgghzkee") asks whether
five files extracted from a Flipper Zero can expand the M1's Sub-GHz manufacturer-code
(MC) reach, building on PRs #281, #29, #233 and #267.  Each file was fetched and mapped
against the existing M1 infrastructure.  Findings and a prioritised plan follow.

### A.1 File-by-file findings

| File | Format | What it contains | Usable today? |
|------|--------|------------------|---------------|
| `keeloq_keys.txt` | RocketGod SubGHz Toolkit text export | 65 KeeLoq manufacturer master keys (name, hex, dec, learning type) | **Yes — partially.** The exact format is already parsed by `subghz_keeloq_mfkeys_load_text()`. See the Type 4/5 caveat in A.2. |
| `came_atomo.txt` | `Filetype: Flipper SubGhz Keystore RAW File`, `Encryption: 1` | AES-encrypted blob of CAME Atomo cipher key material (IV in header, ciphertext in `Encrypt_data: RAW`) | **No.** Encrypted with Flipper's firmware keystore key, which is not included in the file. |
| `nice_flor_s.txt` | Flipper Keystore RAW, `Encryption: 1` | AES-encrypted Nice FloR-S secret (the HCS permutation/seed material) | **No.** Same encrypted-asset barrier as above. |
| `alutech_at_4n.txt` | Flipper Keystore RAW, `Encryption: 1` | AES-encrypted Alutech AT-4N key material | **No.** Same encrypted-asset barrier as above. |
| `advanced_analysis.txt` | RocketGod SubGHz Toolkit memory dump | Live registry/decoder/encoder pointer dump from `mntm-012` (Momentum) firmware: 56 protocols, flag/type bytes, function-pointer addresses | **Reference only.** No key material; confirms the upstream protocol set and per-protocol capability flags. |

### A.2 What is already covered

* **KeeLoq manufacturer keys are already a solved delivery problem.** The
  `keeloq_keys.txt` RocketGod format is parsed verbatim by
  `Sub_Ghz/subghz_keeloq_mfkeys.c`; keys are embedded at build time via
  `scripts/gen_keeloq_mfkeys_builtin.py` + the `KEELOQ_KEY_VAULT` CI secret, with an
  SD-card fallback (`0:/SUBGHZ/keeloq_mfcodes[.enc]`).  No code change is needed to
  *load* these keys — the owner pastes the file into `KEELOQ_KEY_VAULT`.  Per the
  repository's ABSOLUTE RULES the public tree must keep
  `subghz_keeloq_mfkeys_builtin.c` as the NULL stub, so the keys themselves are **not**
  committed here.

* **CAME Atomo / Nice FloR-S / Alutech AT-4N already decode and replay.** All three are
  listed in the "✅ Replayable — Plain OOK PWM" table above and are captured via
  `subghz_decode_generic_pwm()`.  Capture-and-replay works without the keystore files.

### A.3 Gaps the files reveal (concrete, actionable)

1. **KeeLoq learning types 4 and 5 are silently dropped.**
   `keeloq_keys.txt` contains entries with `Type: 4` (Beninca) and `Type: 5` (FAAC SLH).
   `subghz_keeloq_mfkeys.c` only accepts learning types 1–3
   (`KEELOQ_LEARN_SIMPLE..SECURE`; see the validation at `subghz_keeloq_mfkeys.c`
   `rg_finalize_entry()` and `parse_compact_line()`), so those rows are discarded on
   load.  The underlying decryptor (`Sub_Ghz/subghz_keeloq.c`) likewise implements only
   normal/simple/secure derivation — it has no "magic XOR" / "magic serial" learning
   modes.  This is the single clearest reach-limiting gap in the attachments.

2. **The three Keystore RAW files cannot be ingested as-is.** They are encrypted with
   Flipper's firmware-internal keystore key.  Decrypting them requires that key, which is
   not in the files.  The *plaintext* equivalents (CAME Atomo secret, the Nice FloR-S
   permutation table, the Alutech AES key) are, however, already published in
   Flipper/Momentum firmware source and could be ported directly — the encrypted blobs
   are not the route in.

### A.4 Prioritised implementation plan

| Priority | Work item | Effort | Notes / blockers |
|----------|-----------|--------|------------------|
| **P1** | Refresh `KEELOQ_KEY_VAULT` from `keeloq_keys.txt` (owner action, no code) | Trivial | Picks up the type 1–3 keys immediately; ship in next release build. |
| **P2** | ~~Extend the mfkeys parser + decryptor to accept KeeLoq learning types 4 (magic-XOR) and 5 (magic-serial) instead of dropping them~~ | ~~Medium~~ | **Done.** `KEELOQ_LEARN_MAGIC_XOR_TYPE1` and `KEELOQ_LEARN_FAAC_SLH` added to enum; `keeloq_learn_magic_xor_type1()` and `keeloq_learn_faac_slh()` derivation functions added; parser widened to accept types 1–5; encoder/create/signal-settings switch statements updated.  Type 4 is fully replay-capable; type 5 is parsed but the encoder refuses (seed not available from .sub file). |
| **P3** | ~~Port the Nice FloR-S permutation table from Flipper source to upgrade Nice FloR-S from raw replay to full counter-edit (currently `SUBGHZ_COUNTER_EDIT_DEFERRED`, "HCS perm. table req.")~~ | ~~Medium~~ | **Done.** Nice FloR-S cipher ported to `subghz_nice_flor_s.c/h` (encrypt/decrypt with a 32-byte rainbow table parameter).  Field extraction (`subghz_signal_fields_nice_flor_s_extract/assemble`) and counter decode/encode (`subghz_signal_fields_nice_flor_s_counter_decode/encode`) added to `subghz_signal_fields.c/h`.  Nice FloR-S promoted from `DEFERRED` to `SUPPORTED`; signal-settings scene updated.  The 32-byte rainbow table is injected at build time via the `NICE_FLOR_S_RAINBOW_TABLE` GitHub Actions secret using `scripts/gen_nice_flor_s_table_builtin.py` (same pattern as KeeLoq key vault); the public repo commits a NULL stub. |
| **P4** | ~~Port the CAME Atomo cipher decode and Alutech AT-4N AES path from Flipper source to enable full decode/counter-edit (both currently `DEFERRED`)~~ | ~~High~~ | **Done (cipher + infrastructure).** CAME Atomo LFSR cipher ported to `subghz_came_atomo.c/h` (self-contained, no external table needed); Alutech AT-4N TEA cipher ported to `subghz_alutech_at_4n.c/h` (32-byte rainbow table parameter).  Field extraction/assembly and counter decode/encode added for both protocols in `subghz_signal_fields.c/h`.  Both promoted from `DEFERRED` to `SUPPORTED`.  Alutech table injected at build time via `ALUTECH_AT_4N_RAINBOW_TABLE` GitHub Actions secret using `scripts/gen_alutech_at_4n_table_builtin.py`. **Alutech AT-4N table not yet sourced**: the Flipper/Momentum asset is an AES-encrypted Keystore RAW blob (no plaintext equivalent found in rtl_433 or any other public decoder). Decoded counter/serial will show "table?" placeholders until the 32-byte table is obtained and added as a repository secret. Nice FloR-S is fully operational (table extracted from rtl_433 PR #2238); Alutech AT-4N cipher infrastructure awaits table values. |
| **N/A** | Decrypt the three Keystore RAW attachments directly | — | Not pursued: requires Flipper's secret keystore key; the plaintext upstream source is the supported route instead. |

### A.5 Recommendation

The attachments do **not** unlock anything that requires the encrypted blobs.  The only
attachment with immediate value is `keeloq_keys.txt`, and only for its type 1–3 entries
(P1).  Genuine reach expansion (P2–P4) comes from porting the already-public plaintext
algorithms/tables from Flipper/Momentum source — tracked above — not from the encrypted
Keystore RAW files.  `advanced_analysis.txt` is retained as a cross-check of the upstream
56-protocol registry when prioritising future ports.
