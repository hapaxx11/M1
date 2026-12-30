---
name: subghz-protocols
description: Sub-GHz protocol reference: the four file-format types and two replay paths (.sub/.sgh taxonomy), rolling-code replay philosophy and feasibility registry, the Bind New Remote wizard rules, the 13-item Sub-GHz menu structure (with the Analyzer sub-menu), and the remaining Momentum-parity work. Load for any Sub-GHz protocol, replay, emulation, freq-preset, or bind-wizard work.
---

# Sub-GHz Protocols

> Extracted from CLAUDE.md. Load for any Sub-GHz protocol, replay, or bind work.
> See also documentation/subghz_emulation_status.md and `.github/skills/flipper-import/SKILL.md`.

### Sub-GHz File Format Taxonomy and Replay Paths

> **Every agent session that adds, modifies, or reviews Sub-GHz emulation or
> replay code MUST understand the four file types and the two replay functions.
> Conflating them is the single most common source of "Memory error" / "Emulate
> failed" bugs.**

#### File types

| File type | Extension | Filetype header | Version | Subtype field | Description |
|-----------|-----------|-----------------|---------|---------------|-------------|
| **M1 native NOISE** | `.sgh` | `M1 SubGHz NOISE` | `0.8` or `0.9` | — | Raw pulse recording by M1, C3.12, or SiN360 — **unsigned** durations on `Data:` lines |
| **M1 native PACKET** | `.sgh` | `M1 SubGHz PACKET` | `0.8` or `0.9` | — | Decoded/static key recorded by M1, C3.12, or SiN360 — uses `Payload:`, `Bits:`, `BT:`, `Modulation:` |
| **Flipper RAW** | `.sub` | `Flipper SubGhz RAW File` | `1` or `2` | `Protocol: RAW` | Raw pulse recording from Flipper — **signed** mark/space on `RAW_Data:` lines |
| **Flipper Key** | `.sub` | `Flipper SubGhz Key File` | `1` or `2` | any protocol | Decoded/static key from Flipper — uses `Key:`, `Bit:`, `TE:`, `Preset:` |

`flipper_subghz_load()` and `flipper_subghz_probe()` in `flipper_subghz.c`
detect the format automatically.  After loading, `flipper_subghz_signal_t`
carries two discriminator fields:

- **`type`** — `FLIPPER_SUBGHZ_TYPE_RAW` (NOISE / Flipper RAW) or `FLIPPER_SUBGHZ_TYPE_PARSED` (PACKET / Flipper Key)
- **`is_m1_native`** — `true` for `.sgh` files (M1 NOISE and PACKET), `false` for Flipper `.sub` files

#### The replay API — blocking wrappers and async primitives

**Blocking wrappers** (legacy one-shot replay callers):

| Function | Used for | What it does |
|----------|----------|--------------|
| `sub_ghz_replay_datafile(path, freq, mod)` | M1 native NOISE `.sgh` only | Sets up radio, points the streaming engine (`sub_ghz_raw_samples_init`) directly at the original `.sgh` file — **no temp file, no conversion**. Caller provides freq+mod from the already-loaded header. |
| `sub_ghz_replay_flipper_file(path)` | Flipper RAW `.sub`, Flipper Key `.sub`, M1 native PACKET `.sgh` | Reads the source file, **writes a temp `.sgh`** at `/SUBGHZ/_flipper_tmp.sgh`, then streams it. For RAW/NOISE types it strip-converts signed Flipper samples to unsigned M1 format. For Key/PACKET types it invokes the OOK PWM key encoder to synthesize a waveform. |

**Async prepare functions** (Read Raw scene):

| Function | Used for | What it does |
|----------|----------|--------------|
| `sub_ghz_replay_prepare_datafile(path, freq, mod)` | M1 native NOISE `.sgh` only | Populates streaming globals for the native file — same as the blocking wrapper but returns immediately without arming TX. |
| `sub_ghz_replay_prepare_flipper(sub_path, &out_tmp_path)` | Flipper RAW `.sub`, Flipper Key `.sub`, M1 native PACKET `.sgh` | Converts source to temp `.sgh`; returns the temp path via `out_tmp_path` for scene-local unlink. |
| `sub_ghz_replay_start_async()` | After either prepare call | Arms TIM1+DMA and returns immediately; completion events arrive as `Q_EVENT_SUBGHZ_TX`. |
| `sub_ghz_replay_continue_async(repeat)` | Read Raw scene `SubGhzEventTxComplete` handler | Advances streaming or tears down; returns `RUNNING`, `DONE`, or `ERROR`. |
| `sub_ghz_replay_abort()` | BACK / scene exit | Synchronous teardown; safe to call even after natural completion. |

The dispatch decision is encoded as a pure function so it is testable:

```c
/* flipper_subghz.h */
flipper_subghz_emulate_path_t
flipper_subghz_emulate_path(bool is_raw, bool is_m1_native);
// Returns DIRECT  when (is_raw && is_m1_native)  → use sub_ghz_replay_datafile()
// Returns CONVERT otherwise                       → use sub_ghz_replay_flipper_file()
```

#### Why M1 native NOISE should prefer the DIRECT path

In the current implementation, `sub_ghz_replay_flipper_file()` handles both
Flipper-style `RAW_Data:` and M1-style `Data:` lines, and sets `has_data`
accordingly.  If replay data or frequency is missing, it returns error code 2
("no data or missing frequency") rather than falling through to a memory-error
path.

M1 native NOISE should still prefer the DIRECT path via
`sub_ghz_replay_datafile()`, but for a different reason: it avoids an
unnecessary Flipper-format temp-file conversion step for data that is already
in the firmware's native representation.  That keeps the replay path simpler
and avoids edge cases around very long `Data:` payloads, including possible
truncation or line-continuation issues during conversion.  DIRECT is the
correct native fast path; CONVERT is retained for compatibility with non-native
inputs.

#### Emulate dispatch in the Saved scene (`m1_subghz_scene_saved.c`)

The Saved scene's `handle_action(SAVED_ACTION_EMULATE)` has two branches:

1. **RAW files** (`is_raw_file == true`, i.e. `type == RAW && raw_count > 0`):
   Pushes into the **Read Raw scene** in `SubGhzReadRawStateLoaded` state,
   passing replay metadata via `app->raw_load_path`, `app->raw_load_is_native`,
   `app->raw_load_freq_hz`, `app->raw_load_mod`.  When the user presses Send,
   the Read Raw scene calls `sub_ghz_replay_prepare_datafile()` (native `.sgh`)
   or `sub_ghz_replay_prepare_flipper()` (Flipper `.sub` RAW), then arms TX via
   `sub_ghz_replay_start_async()` — fully async with sine-wave animation and
   hold-to-repeat (LoadKeyTX / LoadKeyTXRepeat states).  This gives a waveform
   viewer with Send / New buttons rather than a blind one-shot inline replay.

2. **PACKET/Key files** (`is_raw_file == false`): Performs an inline blocking
   replay directly in the Saved scene by calling `sub_ghz_replay_flipper_file()`.
   This handles M1 native PACKET files, Flipper Key files, and Flipper RAW files
   that parsed as PACKET (e.g. because they decoded to a known protocol).
   After the call, `menu_sub_ghz_init()` restores radio state.

#### Emulate dispatch in the Playlist scene (`m1_subghz_scene_playlist.c`)

`playlist_transmit_next()` calls `flipper_subghz_probe()` (header-only, no
sample loading) then `flipper_subghz_emulate_path(probe.is_noise, probe.is_m1_native)`
to choose the replay function.  After every file, `menu_sub_ghz_init()` is called
to restore radio state before the next transmission.

#### Rules for new emulation code

1. **Never call `sub_ghz_replay_flipper_file()` on an M1 native NOISE `.sgh` file.**
   For blocking callers (Saved PACKET path, Playlist), check `is_m1_native && type == RAW`
   and use `sub_ghz_replay_datafile()` instead.  For the Read Raw async path, use
   `sub_ghz_replay_prepare_datafile()` + `sub_ghz_replay_start_async()`.
2. **Never call `sub_ghz_replay_datafile()` on a PACKET or Flipper `.sub` file.**
   For blocking callers, use `sub_ghz_replay_flipper_file()`.  For the Read Raw async
   path, use `sub_ghz_replay_prepare_flipper()` + `sub_ghz_replay_start_async()`.
3. **Always use `flipper_subghz_emulate_path()`** to encode the dispatch decision.
   Do not inline `if (is_m1_native && type == RAW)` in new scenes — call the shared
   function so tests catch any change to the dispatch rule.
4. **After any blocking call to `sub_ghz_replay_datafile()` or `sub_ghz_replay_flipper_file()`**,
   call `menu_sub_ghz_init()` before the radio is used again (both functions call
   `menu_sub_ghz_exit()` internally which powers off the SI4463).  The Read Raw scene
   uses the async path and restores radio state via `start_passive_rx()` — it does **not**
   call the blocking wrappers directly for its own TX.
5. **When loading metadata** for dispatch, prefer `flipper_subghz_probe()` (header only,
   low overhead) over the full `flipper_subghz_load()` when sample data is not needed
   (playlist, one-shot batch TX).  Use `flipper_subghz_load()` when the sample data
   or key fields are also needed (info screen, offline decode, saved scene).
## Rolling Code Protocol Replay Philosophy

> **The standing preference for this project is: if a rolling code protocol can be
> decrypted or replayed using publicly documented algorithms or known parameters,
> it MUST be implemented.**  Every agent session that adds, modifies, or reviews
> a rolling code protocol MUST research its replay feasibility before concluding
> that replay is impossible.  "Search high and low for sources."

### Replay Feasibility Registry (researched 2026-04-17)

The `SubGhzProtocolFlag_PwmKeyReplay` bit in `subghz_protocol_registry.h` is the
authoritative, flag-based gate for which Dynamic (rolling-code) protocols the standard
OOK PWM key encoder can replay.  **Never gate on protocol name strings — use the flag.**

| Protocol | Replay? | Reason | Flag set? |
|----------|---------|--------|-----------|
| **CAME Atomo** | ✅ Yes | OOK PWM, no crypto | ✅ |
| **CAME TWEE** | ✅ Yes | OOK PWM, no crypto | ✅ |
| **Nice FloR-S** | ✅ Yes | OOK PWM, no crypto | ✅ |
| **Alutech AT-4N** | ✅ Yes | OOK PWM, no crypto | ✅ |
| **KingGates Stylo4k** | ✅ Yes | OOK PWM, no crypto | ✅ |
| **Scher-Khan Magicar** | ✅ Yes | OOK PWM, no crypto | ✅ |
| **Scher-Khan Logicar** | ✅ Yes | OOK PWM, no crypto | ✅ |
| **Toyota** | ✅ Yes | OOK PWM, no crypto | ✅ |
| **DITEC_GOL4** | ✅ Yes | OOK PWM, no crypto | ✅ |
| **Security+ 1.0** | ✅ Special | Ternary; brute-force counter mode in `m1_sub_ghz.c` | ❌ (custom path) |
| **KeeLoq** | ✅ Yes | OOK PWM; counter-mode with Normal/Simple Learning; requires manufacturer key (built-in or SD fallback) | ✅ (counter-mode encoder) |
| **Jarolift** | ✅ Yes | KeeLoq-based OOK PWM; requires manufacturer key (built-in or SD fallback); Flipper Bit:64 format fully supported | ✅ (counter-mode encoder) |
| **Star Line** | ✅ Yes | KeeLoq-based OOK PWM; requires manufacturer key (built-in or SD fallback); Flipper Bit:64 format fully supported | ✅ (counter-mode encoder) |
| **FAAC SLH** | ❌ No | Manchester-encoded; algorithm not fully public (2026-04-17) | ❌ |
| **Somfy Telis** | ❌ No | Manchester + proprietary XOR; no feasible OTA replay method | ❌ |
| **Somfy Keytis** | ❌ No | Same RTS protocol as Telis | ❌ |
| **Revers_RB2** | ❌ No | Manchester-encoded; no public decryption method | ❌ |
| **KIA Seed** | ❌ No | Special preamble/start-bit encoding; not standard OOK PWM | ❌ |
| **Security+ 2.0** | ❌ No | FSK + bidirectional challenge-response; replay not feasible | ❌ |
| **Hormann BiSecur** | ❌ No | Manchester + AES-128; no known feasible attack | ❌ |
| **Beninca ARC** | ❌ No | AES-128 rolling code; no known feasible attack | ❌ |
| **Fiat V1** | ✅ Special | HiTag2; verified known/imported key generates fresh frames | ❌ (custom path) |
| **Fiat V2** | ✅ Special | Exact replay by default; verified known/imported key advances supported layouts; real FCA flags and Maserati are replay-only | ❌ (custom path) |
| **Renault V1** | ✅ Special | Exact replay, recovered-seed TX, or verified imported-key fresh-frame TX | ❌ (custom path) |
| **Hitag2 RKE** | ✅ Special | Two-capture UI key recovery; verified stored key generates the next 10-bit counter and keystream | ❌ (custom path) |
| **Microchip HCS361/HCS362** | ✅ Special | Identified KeeLoq manufacturer key generates the next counter in the captured chip-specific line mode | ❌ (custom path) |

> **¹ KeeLoq note:** The KeeLoq cipher is fully implemented in `Sub_Ghz/subghz_keeloq.c`
> (528-round NLFSR, Normal Learning, Simple Learning, counter-mode increment).
> Manufacturer keys are embedded directly into the firmware at build time via
> `scripts/gen_keeloq_mfkeys_builtin.py` and the `KEELOQ_KEY_VAULT` GitHub Actions secret
> (Flipper-compatible approach — keys never appear on the SD card).
> When no built-in keys are present (public/CI builds without the vault), the firmware
> falls back to `0:/SUBGHZ/keeloq_mfcodes.enc` (AES-256-CBC encrypted) or the legacy
> plaintext `0:/SUBGHZ/keeloq_mfcodes` (auto-migrated to encrypted on first load).
> Once keys are available, `.sub` files with the `Manufacture:` field are replayed
> automatically via counter-mode: decrypt → increment → re-encrypt → transmit.

### Implementation Rules

1. **When adding a new Dynamic protocol**, research its replay feasibility immediately.
   Set `SubGhzProtocolFlag_PwmKeyReplay` only if the protocol uses plain OOK PWM with
   no cipher (just a counter increment).  If it uses a known reversible cipher with a
   public or partially-published key, add it to the ⚠️ Possible list and open a task.

2. **KeeLoq counter mode is implemented** (`Sub_Ghz/subghz_keeloq*.c/h`) — see the
   KeeLoq note under the registry table above for the key-provisioning details.  The
   counter-mode encoder derives the device key (Normal or Simple Learning), decrypts
   the captured hop word using the full KeeLoq cipher, increments the 16-bit rolling
   counter, and re-encrypts for OOK PWM transmission.

3. **Security+ 1.0 brute-force counter mode** is already implemented in `m1_sub_ghz.c`.
   The dedicated ternary encoder lives in `Sub_Ghz/subghz_secplus_v1_encoder.c`.

4. **Never gate replay on name strings** — always use `SubGhzProtocolFlag_PwmKeyReplay`
   or a dedicated custom encoder path.  The fragile `strcasecmp(proto->name, ...)` guard
   has been replaced by the flag; do not reintroduce it.

5. **Manchester-encoded protocols** (FAAC SLH, Somfy Telis/Keytis, Revers_RB2) must
   NOT have `SubGhzProtocolFlag_PwmKeyReplay`.  A Manchester encoder would be needed
   before replay could be attempted, and the receiver algorithm must also be known.

6. **Research sources to check** when evaluating a new rolling code protocol:
   - **DarkFlippers/Unleashed SubGHzRemoteProg.md** — authoritative step-by-step binding
     procedures for all major rolling-code systems.  **Always consult this document before
     modifying or extending the Bind New Remote wizard:**
     `https://github.com/DarkFlippers/unleashed-firmware/raw/refs/heads/dev/documentation/SubGHzRemoteProg.md`
   - Flipper Zero firmware and Unleashed/DarkFlippers forks (Sub-GHz protocol handlers)
   - argilo/secplus (Security+ 1.0/2.0)
   - Academic papers: IEEE, USENIX, Black Hat EU proceedings on RFID/RF security
   - Hackaday, RTL-SDR Blog, forum.flipper.net
   - GitHub topics: `keeloq`, `rolling-code`, `subghz`, `rfhacking`
   - Signal identification wiki: sigidwiki.com
   - OpenSesame, RFCrack, GNU Radio out-of-tree modules

### New Protocol Checklist — Mandatory Before Merging Any Protocol Port

> **This checklist exists because of a real bug**: Magellan/GE/Interlogix North American
> security sensors operate at 319.5 MHz.  The M1 preset list skipped from 318.00 to
> 320.00, so the frequency could never be tuned to.  The Magellan protocol was also
> incorrectly flagged as 433-only despite having an NA variant at 319.5 MHz (315-band).
> The Flipper emulated .sub files correctly but M1 could never receive them — a bug that
> looks like a timing or decoder problem but is actually a missing frequency preset.
>
> **Run `ctest --test-dir tests/build-tests -R subghz_freq_presets` after every protocol
> addition.  The structural invariants will catch missing presets, sort errors, and
> count mismatches before the firmware is even built.**

When porting any Sub-GHz protocol from Flipper/Momentum/Unleashed:

1. **Frequency preset audit** — for every frequency at which the protocol operates
   (not just the most common one), check that the exact Hz value is present in
   `m1_csrc/subghz_freq_presets.c`.  Open the file and search for the value.
   - North American 315-band devices often use non-round frequencies: 302.757 MHz,
     303.875 MHz, 313.85 MHz, **319.5 MHz** (Magellan NA), 345 MHz, etc.
   - EU 433-band devices can use 433.075, 433.42, 433.92, 434.07, 434.42 MHz, etc.
   - If a required frequency is absent, insert it in sorted order, increment
     `SUBGHZ_FREQ_PRESET_COUNT`, update `SUBGHZ_FREQ_PRESET_CUSTOM` to match,
     and recheck `SUBGHZ_FREQ_DEFAULT_IDX` (must still point to 433.92 MHz).
   - Add the new protocol↔frequency pair to the `known_proto_freqs[]` table in
     `tests/test_subghz_registry.c` so it is checked in CI forever.

2. **Band flag audit** — set `SubGhzProtocolFlag_315`, `_433`, `_868`, and/or `_300`
   to cover every band where the protocol is *actually used in the real world*,
   not just the most common one.  A sensor that operates at 319.5 MHz belongs in
   the 315-band and must have `SubGhzProtocolFlag_315`.  A missing band flag means
   "Add Manually" will not show the protocol in that band's picker.
   - **Rule**: if the protocol has any variant below 400 MHz → needs `_315` (or `_300`).
   - **Rule**: if the protocol has any variant in 430–470 MHz → needs `_433`.
   - **Rule**: if the protocol has any variant in 860–870 MHz → needs `_868`.

3. **Flipper vs M1 clock speed** — Flipper's CC1101 and M1's SI4463 both synthesize
   RF frequency from a crystal oscillator, but they do so differently.  A .sub file
   records the frequency Flipper used.  If M1's preset list does not contain that
   exact frequency, M1 cannot retune to it, even if the decoder would otherwise work.
   **Clock speed does not affect decoding; frequency availability does.**  Always
   check the .sub file's `Frequency:` field against the preset table.

4. **Run the tests** after adding the frequency and registering the protocol:
   ```bash
   cmake -B tests/build-tests -S tests && cmake --build tests/build-tests
   ctest --test-dir tests/build-tests --output-on-failure -R "subghz_freq_presets|subghz_registry"
   ```
   The `test_subghz_freq_presets` suite enforces: count consistency, sort order,
   no duplicates, range validity, and specific frequency regression guards.
   The `test_subghz_registry` suite enforces: band flags, known protocol↔freq coverage.

---

## Bind New Remote Wizard — Agent Rules

The Bind New Remote wizard (`SubGhzSceneBindWizard`, `m1_subghz_scene_bind_wizard.c`) is a
guided step-by-step tool for creating and binding **brand-new** rolling-code remotes to
receivers.  It is distinct from the Add Manually scene (which handles static OOK protocols
with manually-entered hex keys) and from the Saved → Emulate path (which replays a
previously captured key).

### Primary reference — DarkFlippers SubGHzRemoteProg.md

> **MANDATORY: Every agent session that modifies, extends, or reviews the Bind New Remote
> wizard MUST consult this document before making any changes:**
>
> `https://github.com/DarkFlippers/unleashed-firmware/raw/refs/heads/dev/documentation/SubGHzRemoteProg.md`
>
> This document is the authoritative source for:
> - The exact receiver programming button sequences for each protocol
> - The timing windows and step ordering required for successful binding
> - Which protocols support new-remote creation vs. clone-only
> - Receiver board variant differences (especially Doorhan)
>
> Fetch the document at the start of any Bind New Remote work session.  Do **not** rely
> solely on the step text already embedded in the wizard source — the DarkFlippers document
> may have been updated with corrected sequences or new protocol variants since the last
> wizard edit.

### Architecture

| File | Role |
|------|------|
| `m1_csrc/m1_subghz_scene_bind_wizard.c` | Wizard scene — protocol picker, step engine, countdown bars, inline TX |
| `Sub_Ghz/subghz_new_remote_gen.c/h` | Pure key generator — splitmix64 PRNG seeded from HAL_GetTick + STM32H5 UID registers; hardware-independent and host-testable |
| `tests/test_subghz_new_remote_gen.c` | Unit tests for the key generator |

### Supported protocols (current implementation)

All five are OOK PWM with `SubGhzProtocolFlag_PwmKeyReplay` — the M1 can bind them
**and** replay them indefinitely from Saved without any cipher keys.

| Protocol | Bits | File prefix | Steps |
|----------|------|-------------|-------|
| CAME Atomo 433 | 62 | `CameAtomo` | 4 |
| Nice FloR-S 433 | 52 | `NiceFlors` | 5 |
| Alutech AT-4N 433 | 64 | `Alutech` | 6 |
| DITEC GOL4 433 | 54 | `DitecGol4` | 4 |
| KingGates Stylo4k 433 | 60 | `KingGates` | 4 |

Generated files are saved to `0:/SUBGHZ/NewRemote_<prefix>_<12-hex>.sub`.

### Rules for adding new protocols to the wizard

1. **Fetch SubGHzRemoteProg.md first** — transcribe step text directly from that document
   into the `BindStep` array.  Do not invent steps from memory.
2. **Verify PwmKeyReplay** — check `subghz_protocol_registry.c` for
   `SubGhzProtocolFlag_PwmKeyReplay`.  Protocols without it cannot be replayed from Saved
   after binding and must display a note on the done screen (see KeeLoq note pattern).
3. **Add to `subghz_new_remote_gen.h/c`** — add a new `BW_PROTO_*` enum value and fill in
   the `ProtoSpec` table entry (label, proto_name, freq_hz, bit_count, te, file_prefix).
4. **Add to `bind_protos[]`** in `m1_subghz_scene_bind_wizard.c` — reference the new step
   array and step count.
5. **Add unit tests** in `tests/test_subghz_new_remote_gen.c` — verify proto_name,
   freq_hz, bit_count, te, key masking, and file_base format.
6. **Do not add Somfy Telis/Keytis** — these have no feasible OTA replay method; the M1
   cannot use the remote after binding.  Document any request to add them as out-of-scope.

---

## Sub-GHz Menu Structure

The top-level Sub-GHz scene menu (`m1_subghz_scene_menu.c`) must contain **exactly 13 items**
in this order.  Do not remove items, reorder, or add "Back" entries.

| # | Label | Scene ID | Implementation |
|---|-------|----------|----------------|
| 1 | Read | SubGhzSceneRead | Scene-native (protocol decode) |
| 2 | Read Raw | SubGhzSceneReadRaw | Scene-native (raw capture) |
| 3 | Saved | SubGhzSceneSaved | Scene-native (file browser) |
| 4 | Playlist | SubGhzScenePlaylist | Blocking delegate |
| 5 | Analyzer | SubGhzSceneAnalyzerMenu | Scene-native sub-menu (see Analyzer table below) |
| 6 | POCSAG/FLEX | SubGhzScenePocsag | Scene-native pager receiver; Pager Config child selects dedicated modem profiles |
| 7 | Restaurant Pager | SubGhzSceneRestaurantPager | Scene-native restaurant pager receiver/editor |
| 8 | TPMS | SubGhzSceneTpms | Scene-native TPMS receiver and history |
| 9 | Weather Station | SubGhzSceneWeatherStation | Scene-native weather receiver and history |
| 10 | Brute Force | SubGhzSceneBruteForce | Blocking delegate → `sub_ghz_brute_force()` |
| 11 | Add Manually | SubGhzSceneSetType | Scene-native (protocol picker → SetKey hex editor → Transmitter) |
| 12 | Remote | SubGhzSceneRemote | Scene-native (multi-button .rem remote control) |
| 13 | Bind Remote | SubGhzSceneBindWizard | Scene-native (guided rolling-code binding wizard) |

### Analyzer sub-menu

The **Analyzer** entry (`m1_subghz_scene_analyzer_menu.c`, `SubGhzSceneAnalyzerMenu`) groups the
RF-analysis tools.  Most are passive (observe / measure / identify only — no TX, no save); Proto
Pirate additionally offers a protocol-aware receiver.  It must contain **exactly 6 items** in this
order.  Do not remove items, reorder, or add "Back" entries.

| # | Label | Scene ID | Implementation |
|---|-------|----------|----------------|
| 1 | Smart ID | SubGhzSceneSmartSignalId | Blocking delegate → `sub_ghz_smart_signal_id()` (Hapax pre-scan + Smart ID identifier) |
| 2 | Frequency Analyzer | SubGhzSceneFreqAnalyzer | Blocking delegate → `sub_ghz_frequency_reader()` |
| 3 | Spectrum Analyzer | SubGhzSceneSpectrumAnalyzer | Blocking delegate → `sub_ghz_spectrum_analyzer()` |
| 4 | RSSI Meter | SubGhzSceneRssiMeter | Blocking delegate → `sub_ghz_rssi_meter()` |
| 5 | Freq Scanner | SubGhzSceneFreqScanner | Blocking delegate → `sub_ghz_freq_scanner()` |
| 6 | Proto Pirate | SubGhzSceneProtoPirateMenu | Scene-native (rolling-code analysis toolkit — PR #579) |

**"Blocking delegate"** scenes call a legacy function that runs its own event loop and
drawing.  The thin scene wrapper (`m1_subghz_scene_<name>.c`) calls the function in
`on_enter`, then pops itself when the function returns.  This integrates legacy code with
the scene manager without rewriting each tool.

### Smart ID capture handoff and guided hopping

- Smart ID keeps up to eight identified sub-GHz frequency/modulation pairs in a
  heap-owned, session-lifetime `SubGhzGuidedPlan`. UP/DOWN selects a hit. A short
  OK press becomes pending and replaces the delegate with `SubGhzSceneRead` only
  after release; long-press OK cancels the pending handoff and clears the report.
  BACK from Read returns to the Analyzer menu. Off-preset frequencies use the
  Custom slot.
- Read Config → **Smart Scan** controls whether hopping uses this cache. It is
  persisted as `subghz_smart_scan=` and defaults ON, but has no effect until
  Smart ID has identified channels and Hopping is enabled. With no cache, Read
  and Proto Pirate Receiver use the normal regional hopper.
- Normal hopping uses the lightweight retune path. Guided hopping reloads the
  modem for each entry's measured OOK/FSK family, resets partial decoder state,
  and performs a bounded critical-section drain that discards only queued RX
  edges from the previous channel while requeueing keypad/TX/control events.
  Both paths apply the first channel before starting RX.
- `SUBGHZ_HOPPER_DWELL_MS` is 750 ms so slow automotive preambles and weather
  frames are not truncated by the old 200 ms dwell. Named presets honor the
  requested modulation: FSK on low bands and OOK on 915 use the custom
  modem-profile-plus-retune path in `sub_ghz_set_opmode()`.
- Smart ID's signature database adds Honda V5/V9, JLR V2, Elero, Somfy-IOHC,
  RojaFlex, Opel V0/V1, Volvo S40, Lexus UX/V0, LDV V0, and BMW FZV. Guided
  handoff selects MSK100K for Elero's 13 µs FSK and HondaFM for Honda V5's
  capture-validated Honda1 FSK; other FSK signatures retain FM476.
- Generic protocol decoding drains at most 64 queued pulses before returning to
  the scene loop. A full batch sleeps for one tick, while a sparse batch reaches
  the next queue receive without a fixed sleep. Decoded results and non-RX events
  remain dispatchable. The USB receive/RPC parser uses
  `TASK_PRIORITY_SYSTEM_TASK_HANDLER`, matching the real-time receiver so radio
  traffic cannot starve commands, framebuffer responses, or exit.
- Single-device HIL covers Read Raw Start/REC entry and re-entry
  (`subghz-read-raw-start`), FM238 Timing Tuner stability
  (`subghz-fsk-tuner-stability`), independent clean-boot Read checks for the
  other eight general modem profiles (`subghz-am270-rx`, `subghz-am650-rx`,
  `subghz-fm476-rx`, `subghz-fm12k-rx`, `subghz-msk100k-rx`,
  `subghz-gfsk10k-rx`, Ford's `subghz-fm24k-rx`, and `subghz-hondafm-rx`), all
  six pager profiles (`subghz-pager-profiles`), Config toggle/restore
  (`subghz-smart-scan-config`), and empty-cache hopper progression/re-entry
  (`subghz-read-hopper`). Opt-in `subghz-weather-station-rx` proves live Weather
  decode, RPC responsiveness, exit, and re-entry using the guaranteed local fixture;
  it runs only when explicitly selected. Each mode must observe empty history before
  two consecutive selected-list frames, so cached rows cannot prove reception. Config
  supplies the actual Hopping state for verified fixed-frequency fixture reception and
  unconditional restoration after the original value is read; bounded title/action-bar checks prove
  exit and re-entry. Each run requires captures with Hopping both disabled and
  enabled, then restores the original setting. All frames stay in memory and output contains only generic
  outcomes.
  `subghz-tpms-lifecycle` checks TPMS saved configuration, exit, and re-entry
  without claiming live RF decode. The recursive `subghz-menu-audit` covers destinations
  but defaults to only CAME Atomo and KeeLoq Add Manually representatives; all
  20 editors require the explicit `M1_SUBGHZ_FULL_ADD_MANUALLY=1` opt-in and are
  not appropriate for routine modem, pager, or localized automotive changes.
  Use `subghz-proto-pirate-recovery` for Fiat/HiTag2 scene lifecycle validation.
  Live Smart ID selection and Honda V1/Kia capture require external transmitters
  and therefore remain guided, bounded on-device validations.

---

## Protocol Filter (ignore protocol groups on capture)

Momentum parity: the user ignores whole **categories** of signals (not
individual protocols one-by-one) so the receiver skips them during
capture/decode.  In Momentum each protocol carries a category tag
(`SubGhzProtocol.filter`) and the receiver keeps an `ignore_filter` bitmask of
ignored categories; a decode is accepted only when
`(protocol->filter & ignore_filter) == 0`.  The M1 mirrors this with a small,
pure-logic ignore module plus a UI scene.

| File | Role |
|------|------|
| `Sub_Ghz/subghz_protocol_ignore.c/.h` | Category-group ignore filter: a bitmask of ignored **groups** (`SubGhzIgnoreGroup` — Weather, TPMS, Vehicles, Gates, Sensors, Pagers), group-membership resolution from the registry, hex serialize/deserialize for persistence, and the hot-path `subghz_ignore_is_ignored(index)` query.  Zero hardware deps, host-tested. |
| `m1_csrc/m1_subghz_scene_protocol_filter.c` | `SubGhzSceneProtocolFilter` — short On/Ignored toggle list of the groups.  Reached via the **Ignore** row in the Sub-GHz **Config** scene. |

### Group membership is data-driven

`subghz_ignore_group_mask_of(index)` maps a registry index to its group bitmask:

- **Weather** and **TPMS** are derived directly from the protocol `type`
  (`SubGhzProtocolTypeWeather` / `SubGhzProtocolTypeTPMS`).
- **Vehicles / Gates / Sensors / Pagers** come from a single name-keyed table
  (`k_group_map[]`) in `subghz_protocol_ignore.c`.

Add a protocol to a group by editing that one table (or, for weather/TPMS, by
setting its registry `type`).  Protocols with no group are **never** ignorable
— exactly like Momentum protocols whose `filter` is 0.

### The single gate — `subghz_ignore_is_ignored(index)`

Every decode loop consults this one function before running a protocol's
decoder, so the ignore filter is honoured **everywhere protocols are decoded**:

- **Live Read** — `subghz_pulse_handler()` in `Sub_Ghz/m1_sub_ghz_decenc.c`.
- **Read Raw / Decode Raw / Playlist / Smart ID** —
  `subghz_registry_decode_try_fn()` in `Sub_Ghz/subghz_decode_try_fn.c`
  (the shared `SubGhzRawDecodeTryFn` used by `subghz_decode_raw_offline()`).
- **Dedicated POCSAG/FLEX pager** — `pager_scene_message()` in
  `m1_subghz_scene_pocsag.c` checks `subghz_ignore_group_get(SubGhzIgnoreGroupPagers)`
  before admitting a decoded page to history. This direct decoder does not pass
  through the registry, so do not remove that gate or assume the registry checks
  cover it.

Because Smart ID's decode stage runs through `subghz_registry_decode_try_fn()`,
protocols in an ignored group never produce a "decoded" hit there either.

### Rules for new reading/decoding code

1. **Any new loop that iterates the registry to decode a capture MUST call
   `subghz_ignore_is_ignored(index)` and `continue` when it returns true.**
   Do not re-implement the skip inline with a different data source.
2. **Persistence is group-keyed** (hex bitmask `subghz_ignore=` in the settings
   file, written/parsed in `m1_settings.c`).  The mask is keyed by
   `SubGhzIgnoreGroup` id, so adding protocols to an existing group does **not**
   invalidate a saved setting — keep the group enum order stable and append new
   groups at the end.
3. **The Config scene shows the ignored-group count** ("All On" / "N off") and
   opens the filter on OK/RIGHT; keep that entry when editing
   `m1_subghz_scene_config.c`. It is Config row 12. The recursive HIL audit must
  navigate with 12 DOWN presses and verify the Ignore scene's title CRC before
  logging a pass (`scripts/m1_subghz_menu_audit.py::_audit_protocol_filter`).

---

## Flipper modulation profiles on SI4463

M1 exposes seven Flipper-compatible modulation presets plus the WDS-generated
Ford FM24K and HondaFM profiles. Indices 0–3 are frozen for settings, Smart ID,
and saved-state compatibility; Ford FM24K is index 7 and HondaFM is index 8.
`subghz_modem_profile.c`
is the single mapping used by radio setup and the Models DB. The FSK rates and
asynchronous capture model are checked against Momentum's
[`cc1101_configs.c`](https://github.com/Next-Flip/Momentum-Firmware/blob/dev/lib/subghz/devices/cc1101_configs.c).

| Index | Label | SI4463 mode | Deviation | RX bandwidth | Data rate |
|-------|-------|-------------|-----------|--------------|-----------|
| 0 | AM270 | OOK | — | 270.833 kHz | 3.794 ksps |
| 1 | AM650 | OOK | — | 650 kHz | 3.794 ksps |
| 2 | FM238 | 2FSK | 2.380 kHz | 270.833 kHz | 4.798 ksps |
| 3 | FM476 | 2FSK | 47.607 kHz | 270.833 kHz | 4.798 ksps |
| 4 | FM12K | 2FSK | 12.695 kHz | 270.833 kHz | 4.798 ksps |
| 5 | MSK100K | MSK | 47.607 kHz | 325 kHz | 99.97 ksps |
| 6 | GFSK10K | 2GFSK | 19.043 kHz | 101.563 kHz | 9.996 ksps |
| 7 | FM24K | 2FSK | 24.000 kHz | 219.870 kHz | 4.167 ksps |
| 8 | HondaFM | 2FSK | 15.874 kHz | 67.708 kHz nominal (73.29 kHz selected) | 15.362 ksps |

HondaFM replaces the Proto Pirate Models DB's former FM476 approximation for
its `FuriHalSubGhzPresetCustom` Honda entries. It remains in the general profile
array so Config, settings, Models DB → Read, guided Smart ID hops, raw
recording/replay, and registry FM masks all preserve the exact profile. Its M1
preset name is `M1SubGhzPresetHondaFMAsync`; do not change that serialized name.

`SI446x_Set_Modem_Profile()` streams the selected preset's complete constant
command table from `subghz_modem_profile_data.h`. Silicon Labs WDS 3.2.11.0 /
calculator 1.2.1.18 generated the modem, BCR/decimation, AGC, raw-data,
channel-filter, and synthesizer blocks for a 32 MHz Si4463 C2. WDS does not
expose MSK as a calculator input, so MSK100K uses its equivalent 2GFSK
timing/filter calculation with the SI4463 MSK selector (`0x06`) applied
explicitly. Frequency, PA power, GPIO, and M1's RSSI behavior remain under the
existing band/settings paths. Host tests verify every complete command stream
and its structure; do not replace these tables with calculated rate/deviation
or decimation approximations.

Every profile uses WDS `RAW_dout=1`. FSK/GFSK/MSK use `RX_DATA` (`0x14`)
on GPIO0, matching Silicon Labs' Direct RX example, with a 20 µs decode-mode
edge filter (80 µs remains the OOK RAW-recording threshold). FM238 also
selects direct asynchronous data sourcing (`MODEM_MOD_TYPE=0x0A`). Never restore the shared 200
kHz configuration for all FSK labels or drop the three newer presets from
Config, settings parsing (`subghz_mod_idx=0..8`), or the Models DB. Ford FM24K
is generated by `scripts/gen_subghz_wds_profiles.py` from
`Sub_Ghz/radio_config/wds/ford_fm24k.tsv`; its complete stream and FNV hash are
covered by `test_subghz_modem_profile`. Ford V3 FSK autosaves select it via
`M1SubGhzPresetFordFM24KAsync`, while imported files retain their declared preset. The
registry and Proto Pirate modulation masks must likewise enable every FSK-family
index (2–8) when a protocol has `SubGhzProtocolFlag_FM`.

The band-specific OOK and FSK/TX headers were also audited against fresh WDS
calculations. Their modem/filter/BCR/synthesizer/frequency/PA values match;
M1-specific RSSI threshold/averaging differences are intentional. The 345 MHz
header filename uses `bw200`, matching its actual 200 kHz input.

`subghz_scan_config.profile_idx` belongs to the active operation, not the Read
UI preset. `subghz_modem_profile_resolve()` preserves an exact matching profile
and otherwise selects an explicit family fallback (AM650 for OOK, FM476 for
generic FSK, GFSK10K for GFSK, or MSK100K for MSK). This prevents Weather,
Smart ID, and replay from inheriting an unrelated UI setting. After loading a
profile, named bands are retuned with `SI446x_Set_Frequency()` so
`MODEM_CLKGEN_BAND` and the carrier agree; channel-step registers are not
rewritten. Raw recording serializes `profile->flipper_name`, and replay parses
it back to the exact profile instead of collapsing GFSK/MSK to generic FSK.

Decode and raw-recording edge thresholds are profile/rate-aware. MSK100K accepts
single-symbol 10 µs transitions (5 µs cutoff), GFSK10K uses 50 µs for raw
capture, and slower FSK retains the 20/80 µs limits. Raw SD writes peek rather
than consume the capture ring, retry enqueue failure at most three times, and
advance the ring only after acceptance. Stop drains every pending 512-duration
chunk, stops on persistent failure, and increments the displayed total only for
accepted chunks.

## Weather Station modulation coverage — do not "optimise" FSK away

Weather protocols in this repo are **not** all OOK/AM.  `Bresser 5in1` (208-bit)
and `Bresser 6in1` (144-bit) in `Sub_Ghz/subghz_protocol_registry.c` are
FSK-PCM sensors with full-payload integrity checks. The `F_WEATHER` macro sets
`SubGhzProtocolFlag_AM` on *every* weather entry uniformly — it is authored
boilerplate, **not** a per-protocol modulation survey, so it must never be
cited as evidence that a protocol is AM-only.

Consequences for agents:

- The Weather Station scene **must keep alternating AM and 2FSK dwells**.
  Removing the FSK dwell silently deletes support for the FSK sensors above.
- The dwell must stay long enough to span a sensor's transmit interval
  (sensors re-transmit every 30-60 s, so a few seconds per modulation lands
  between bursts and hears nothing — `WX_SCAN_DWELL_MS` is 60 s for this
  reason, in `m1_csrc/m1_sub_ghz.c`).
- Switching modulation is **automatic**; do not add a user-facing AM/FSK
  selector to the scene. The modulation dwell runs on every scene tick,
  independently of RSSI and hopper readiness; continuous activity must not hold
  the receiver on one modulation. RSSI gates only frequency hopping.
- Weather Station and TPMS enable the regional six-channel frequency hopper by
  default and honor the persisted Config selection. `Sub_Ghz/subghz_receiver_hopper.c/.h`
  supplies the shared default, wraparound, and fixed-frequency fallback; both
  scenes advance through the same `SubGhzEventHopperTick` path as Read and select
  the initial hopper frequency before starting RX. Their Config scenes can disable
  hopping for fixed-frequency reception. TPMS entry also preserves the saved
  modulation rather than forcing AM650. Restaurant and network pager scenes keep
  their own channel-specific timing/manual tuning behavior and must not inherit
  this default.

---

## POCSAG/FLEX pager coverage

- POCSAG accepts at most two sync-word errors and represents uncorrectable
  message words as `?` erasures, preserving subsequent numeric/alphanumeric
  alignment and marking the message partial. Keep the first-batch and later-
  batch sync regression cases in `tests/test_pocsag_receiver.c`.
- Pager Config selects six receive profiles, isolated from the general Read
  modulation picker so FLEX4 cannot be selected for binary-only capture paths:

  | Pager profile | SI4463 mode | Data rate | Deviation | Nominal RX BW (WDS-selected) |
  |---------------|-------------|-----------|-----------|------------------------------|
  | FM95 | 2FSK async | 4.798 ksps | 9.521 kHz | 270.833 kHz (293.16 kHz) |
  | POCSAG | 2FSK async | 2.400 ksps | 31.738 kHz | 58.036 kHz (61.05 kHz) |
  | POCSAG-W | 2FSK async | 2.400 ksps | 31.738 kHz | 116.071 kHz (122.09 kHz) |
  | FLEX | 2FSK async | 4.798 ksps | 31.738 kHz | 58.036 kHz (61.05 kHz) |
  | FLEX4-3200 | 4FSK synchronous | 3.200 ksps | 25.391 kHz | 58.036 kHz (61.05 kHz) |
  | FLEX4-6400 | 4FSK synchronous | 6.400 ksps | 25.391 kHz | 58.036 kHz (61.05 kHz) |

  A separate PAGER-TX profile uses 2FSK, 38.4 ksps, 17.456 kHz deviation, and
  58.036 kHz nominal RX bandwidth (58.76 kHz selected) for POCSAG/FLEX2 binary
  replay. FLEX4 TX adds WDS-generated FLEX-SYNC 1600 (2FSK), FLEX4-TX32, and
  FLEX4-TX64 profiles with 25.391 kHz deviation and 58.036 kHz nominal RX
  bandwidth. Regenerate all twelve additional streams (Ford FM24K, HondaFM,
  six RX profiles, and four TX profiles) from the committed TSV inputs with
  `python scripts/gen_subghz_wds_profiles.py`; use `--check` for a no-write
  regeneration check. The script runs the installed WDS `modem_calc_tb.exe`,
  emits complete 180-byte/16-command streams, and keeps M1's RSSI threshold
  insertion. Host tests pin every stream hash and structure. These parameters
  come from the current app's actual CC1101 register pairs; several upstream
  comments describe older, narrower deviations. Do not generate profiles from
  those stale comments.
- FLEX4 routes SI4463 GPIO0=`RX_DATA` (`0x14`) and GPIO1=`RX_DATA_CLK` (`0x11`)
  with `MODEM_MOD_TYPE=0x04`. The EXTI ISR only packs clocked serial bits into
  a 256-byte heap-owned SPSC ring (1024 dibit symbols); the pager scene joins
  each pair into `subghz_flex4_symbol_from_bits()` and feeds
  `flex_receiver_feed_symbol()` every 10 ms. Ordinary POCSAG/FLEX modes retain
  TIM1 edge capture. Dropped complete bytes increment a bounded counter, set
  the on-screen overrun indication, and reset FLEX framing instead of decoding
  a misaligned stream. Start/stop and Pager Config transitions restore
  GPIO/EXTI/timer state without disabling the unrelated EXTI8 source.
- `flex_receiver_feed_symbol()` and the host wire-format suites cover FLEX
  3200/4 and 6400/4 framing, while `subghz_flex_sample_buffer` tests cover byte
  order, wraparound, full-ring drops, and reset behavior. The opt-in
  `subghz-flex4-tx-rx` case separately checks authorized RF TX completion and
  the ARM encoder→receiver digital loopback through `mtest 65 <baud>`. The
  Si4463 is time-division duplex, so one M1 cannot receive its own RF; neither
  check is independent off-air validation, which still needs an external FLEX
  receiver or transmitter. `subghz-pager-profiles` validates profile/lifecycle
  safety only.
- The pager message callback checks the Pagers ignore group explicitly because
  this dedicated decoder bypasses the registry. Keep that exclusion path in
  sync with Protocol Filter changes.
- The pager action menu contains Receive Messages, Send Message, and Pager
  Config. TX composition supports POCSAG 512/1200/2400 and FLEX 1600/2,
  3200/4, or 6400/4 short capcodes with function/baud/polarity selection,
  full-message scrolling review, and explicit Send confirmation. With no
  manual override, the latest received page supplies protocol, RIC/capcode, a
  matching channel preset, and supported baud/function via
  `pager_tx_config_from_message()`. Message text is never copied, and
  unsupported FLEX rates leave the current settings unchanged. Manual edits
  set `tx_config_customized`; a newly received page re-arms these automatic
  defaults. `pager_transmitter.c` selects the bounded encoder;
  `pager_tx_waveform.c` emits native unsigned NOISE durations through a
  callback so serialization and write failures are host-tested. All encoders
  round-trip through the existing receivers at every supported rate and
  polarity, including 80-character messages. POCSAG function 0 uses five
  reverse-nibble numeric digits per word, function 1 sends a tone-only page
  without payload words, and functions 2/3 use seven-bit text. Duration-line
  wrapping must terminate the old line before starting the next `Data:` line;
  the serializer regression compares every duration with the encoder stream.
- Binary TX stops active RX, writes `/SUBGHZ/_pager_tx.sgh`, and uses the
  existing async TIM1/DMA path with the PAGER-TX profile consumed once by the
  next TX opmode (`sub_ghz_replay_set_modem_profile_once_ext`). Do not route
  pager TX through generic FM238 or expose modem selection to the user.
  Regional TX checks remain in `sub_ghz_replay_start_async`; explicit Send is
  always required. Completion, BACK cancellation, start errors, and scene exit
  remove the temp file and restore or stop the selected RX profile as
  appropriate.
- FLEX4 TX instead sends the 1600-baud acquisition/header and the 4FSK body in
  two bounded phases. `subghz_flex4_tx_start_ext()` selects synchronous direct
  mode, configures GPIO1=`TX_DATA_CLK` and GPIO2 as data input, and advances a
  bounded bit cursor on the radio's falling clock edge. The 3200 body repeats
  each dibit for phases A/B; 6400 alternates A/B with C/D. Both expand Sync2 to
  25 ms and preserve the receiver's polarity and mapping. The encoder never
  routes through the binary waveform serializer. Completion, cancellation,
  errors, and scene exit share `subghz_flex4_tx_abort_ext()` and restore
  GPIO/charger/radio state before the selected RX profile resumes.
- Pager Config also filters display/history admission by exact RIC/capcode and
  kind (All, Alpha, Numeric, Tone, Binary). Filtering occurs before recent-page
  TX defaults or persistence. The latest ten unique pages persist in
  `/SUBGHZ/pager_history.dat` with bounded records, hexadecimal text, a synced
  temporary file, and backup/rollback replacement. Load is once per state
  allocation and malformed files never replace valid RAM history.
- FLEX clock sync defaults Off and offers MM:SS or Full. Valid FIW supplies
  cycle/frame/timestamp; BIW hour and zone fields are required only for Full.
  Partial mode adjusts minute/second with date carry, Full preserves the date,
  and stale/chased frames and adjustments under two seconds are ignored.

---

## KAT-derived protocol implementation notes

- PPA supports 28-bit static and 56-bit rolling captures at 433.92 MHz. The
  stateful receiver tracks SLOW/FAST words across capture gaps. The custom
  encoder sends eight static frames or four SLOW plus three FAST rolling frames,
  advances the 11-bit counter, and preserves unknown remote masks through the
  captured origin. Keep the exhaustive counter-inverse and live-gap tests in
  `tests/test_subghz_ppa.c`.
- JLR V2 accepts only the capture-backed open `D3 74 54 0E 27` and encrypted
  `D3 2C F4 0E 24` headers with a valid CRC-16/XMODEM, in either Manchester
  phase or polarity. Open frames persist their 64-bit payload plus six-byte
  type/flags/folded-ID/CRC auxiliary word. TX is limited to non-release open
  frames and advances the unmasked counter before sending flags 0x40 and 0x48.
  Encrypted frames replay exactly from the persisted 18-byte payload and CRC;
  only open frames use the next-counter path. See `Sub_Ghz/subghz_jlr_v2.c`.
- Chamberlain `Cham_Code` uses KAT's low-first 7/8/9-DIP codec and learns each
  frame's clock (750–1250 µs units) instead of using generic high-first PWM.
  `Cham_Tristate` stores ten base-3 digits in a 10-bit `Key` and supports exact
  TX. Binary masks take priority over tri-state interpretation. The real
  Security+ 1.0 decoder is registered only as `Security+ 1.0` under
  `SECURITY_PLUS_10`; the old M1 `Cham_Code` mislabel and generic LiftMaster
  placeholder were removed. See `tests/test_subghz_chamberlain_code.c`.
- Freezer requires a repeated 24-bit frame and uses split-based symbol windows;
  Faac TM reports measured Te and preserves it in the capture delay/TE field;
  Proteco validates its guard against the frame's measured clock and maps the
  low two bits through the TX3 button table. Their TX encoders live in
  `subghz_rogue_fixed.c`. Custom protocols obtain their in-file repetition count
  from `subghz_key_custom_default_repetitions()` (Proteco uses ten; existing
  protocols retain three). Doorbell32 and Proteco use ten, KeyFinder2 uses five;
  omitted Doorbell TE defaults to 515 µs while an explicit zero rejects TX.
  See `tests/test_subghz_rogue_fixed.c`.
- Doorbell32 requires a repeated 32-bit frame and reports measured Te;
  KeyFinder2 decodes three wide header bits plus eight narrow bits; HT680 checks
  its 41-symbol sync/fixed-open bits and replays the validated fixed frame.
  Prastel unscrambles
  its 42-bit payload, exposes serial/button/counter, and its custom TX scrambles
  the next 16-bit counter with the reference button mapping. Their suites are
  `subghz_home_fixed` and `subghz_prastel`.
- Telcoma/Cardin EDGE decodes 32/33-half-bit frames with the 0xFF gate and
  transmits the appropriate channel form six times. Cardin S508 uses the
  per-level FSK timing bands and validates both 12-bit sync polarities before
  preserving its opaque 128-bit payload. Exact replay uses the high 64-bit
  `Data` alongside the low 64-bit `Key`. See `subghz_edge_s508.c` and
  `tests/test_subghz_edge_s508.c`.
- BelKorn receives the 118-bit alternating-level frame only with sync 0x801 and
  a one-hot button. Its TX path solves the per-remote origin from either counter
  format, advances the 16-bit press counter, and emits nine frames with the
  documented timing. `Data` preserves the second 54-bit payload word. The suite
  exhaustively checks all 65,536 counter values (`tests/test_subghz_belkorn.c`).
- Urmet validates its wake/PPM structure and inverted-USART bytes, including
  merged HIGH runs on the SI4463 capture path. Key files preserve Raw/Gaps for
  five-frame TX reconstruction through the bounded scratch-sample extension;
  no permanent frame buffer is added. See `tests/test_subghz_urmet.c`.
- Elero receives its variable-length 13 µs FSK PCM frames under MSK100K,
  including either initial tone and 12/13/14 µs captures. The batch decoder
  validates the 31-bit sync, IBM PN9 de-whitening, destination bounds and CRC,
  then recovers source/counter/command plus the first/last eight frame bytes.
  High-rate live and offline capture uses a 5 µs cutoff only for profiles at or
  above 50 ksps; other profiles retain 50 µs. Complete de-whitened 29–40-byte
  `Raw` frames drive exact replay with regenerated whitening; older valid-width
  files without Raw remain receive-only. Elero has an exact 869.4 MHz preset.
  See `tests/test_subghz_elero.c`.
- Somfy-IOHC shares Elero's `subghz_pcm.c` sync extractor and decodes 25/26/27
  µs FSK UART 8N1 messages. It enforces the 0x57FD99 pattern, message-length
  bounds, stop bits, and reflected KERMIT CRC residue before exposing source,
  command, optional one-way counter, and first/last eight bytes. Complete
  11–34-byte `Raw` messages preserve AES-MAC and drive exact replay with
  regenerated UART framing; older files without Raw remain receive-only.
  See `tests/test_subghz_somfy_iohc.c`.
- RojaFlex reuses `subghz_pcm.c` for 96/100/104 µs FSK frames. The decoder
  accepts only CRC-valid 88-bit frames or Token-II-valid 72-bit bridge frames,
  recovers up to 32 trailing carrier-off zero bits, and classifies Remote,
  Shutter, Bridge, and Other from the command and frame width. M1 replays both
  variants exactly from Key/Key_2, which already preserve every payload bit.
  See `tests/test_subghz_rojaflex.c`.
- Microchip-HCS361 handles all six Sync/No-Sync PWM and PIWM rates, while
  Microchip-HCS362 handles PWM and merged-run Manchester coding. Both validate
  their chip-specific CRC, reject near-constant KeeLoq hops and erased serials,
  and persist the opaque first 64 bits plus VLOW/CRC/queue status and line
  variant. HCS361 also accepts the documented battery-low CRC variant. A key
  that identifies the captured hop enables next-counter TX in all six HCS361
  modes and both HCS362 modes, with chip-specific CRC regeneration. Unknown or
  mismatched keys reject TX. See `tests/test_subghz_hcs.c`.
- Nice FloR-S now accepts 52- and 72-bit frames. Nice One validates and regenerates
  its CRC/tail, while O-Code preserves the installer code and applies per-parcel
  masks and counter permutation. The custom encoder sends all 16 parcels once;
  `Key`+decimal `Data` and `IC`/`CounterMode` round-trip in both file formats.
  Numeric modes implement KAT's increment, `0xFFFE`↔`1`, and nonzero↔zero
  transitions; the existing `Static` keyword retains exact-counter replay.
  The built-in rainbow-table requirement is unchanged. See
  `tests/test_subghz_nice_variants.c`.

## Automotive protocol implementation notes

- Renault 1-Button and Isuzu Static use the bounded whole-burst Manchester
  reader in `subghz_burst.c`. Renault enforces its XOR/header/lead gates and
  persists the check byte as one-byte `Key_2`; Isuzu requires an identical
  nearby copy and exact 64+2-bit framing. M1 replays both complete frames
  exactly. Kia Mobis searches both tone polarities for its `0x6AC2` sync;
  Denso requires two identical 112-bit frames and uses 1,280 half bits of
  bounded storage; Forte requires a matching nearby 88-bit frame. Their
  1/6/3-byte prefixes persist as `Key_2` and drive decoder-derived exact replay.
  GM RFA uses the reader's skew-correcting mode for asymmetric AM pulse
  distortion, persists its 20-bit head/ID prefix, and replays exactly.
  Subaru V1 validates its
  XOR+1 byte and transmits three Manchester copies with a 20-bit counter
  increment and native button mapping; one custom repetition includes all
  three copies. Subaru V2 uses a bounded 2,560-half-bit differential-
  Manchester burst decoder, requiring twin sync runs 128 bits apart and
  preserving both 64-bit frame words. M1 replays the complete frame exactly.
  Isuzu Rolling uses skew-corrected differential cells, exact 105-cell
  framing, and a matching nearby copy before emission; its 9-bit trailer is
  saved as one `Key_2` byte and replayed exactly.
  Mitsubishi V0 decodes the 96-bit PWM variant, rejects uniform preambles,
  preserves the four tail bytes, and replays five raw copies. Its 61-bit
  namesake delegates to Kia V0 with `Type` preserved.
  Opel V0 decodes 62–66-bit burst-width frames and left-aligns short frames;
  Chevrolet V0 uses skew-corrected whole bursts with `0xAAAAAAAB`, 96 data
  bits plus a 3-bit tail, and rejects nearly alternating preambles. Opel V0
  preserves all 62–66 bits and replays them with nominal reference timing;
  Chevrolet V0 replays the complete frame exactly.
  Porsche Cayenne recovers the full 16-bit
  rotating-register counter and sends First/Cont/Final/Final frames; its
  adapter accepts `Porsche AG`, `Counter`, and `Cnt` file conventions.
  BMW validates its 128-bit sync/button/`0x89` structure and preserves the
  full 17-bit counter and 47-bit hop in `Key_2`; TX restamps only the button
  and emits three copies without advancing encrypted state.
  Mazda Siemens uses the pair-based receiver and KAT's corrected 79-bit
  completion threshold, reverses the parity-dependent XOR/deinterleave layer,
  and regenerates the checksum for next-counter/button TX. `MazdaSiemens`
  aliases to the same custom encoder. Sheriff CFM validates both model-specific
  KeeLoq transforms using the existing lazy-loaded key store, then transmits
  three next-counter copies. Its registry descriptor precedes generic KeeLoq;
  missing key entries disable only the affected model.
  Honda V5 precedes Honda Static and validates both the 135-bit standard
  CRC-8/`0x2F` and 168-bit reflected CRC-8/`0x4D` layouts on AM/FM. Exact
  135-bit replay regenerates CRC. Exact 168-bit replay requires both 64-bit
  words plus raw[16..21]; older tail-less 168-bit files remain receive-only.
  Honda-KR5V2X1X uses a bounded rtl_433 FSK zero-bit slicer, accepts only one
  150–184-bit row containing EC0F62 and a valid CRC-8/0x2F, and persists its
  120-bit frame as Key plus seven-byte Key_2. Honda V5 retains registry priority.
  M1 replays the complete frame exactly; independent off-air validation is outstanding.
  MIC6SC2-CarRemote uses the OOK zero-bit slicer at 250 µs, validates its 55 54
  preamble and XOR over 48–88-bit rows, and recovers reflected button/sequence
  fields. Key plus bit-length-aware Key_2 retains every captured row bit. Repeated
  frames and decoder-derived exact replay are supported.
  Opel-Mokka uses a 100 µs FSK zero-bit slicer and requires exactly 268 bits,
  88 leading zeros, and equal nonzero key IDs in both packets. It exposes the
  event and first 82-bit packet, preserving the final 18 bits as Key_2. M1
  replays the complete encrypted payload exactly; off-air validation is outstanding.
  Siemens-5WY72XX is separate from Mazda Siemens. Its 220 µs OOK zero-bit receiver
  requires at least 113 row bits, 6001 within the first 25 positions, a complete
  96-bit payload, and XOR/non-degenerate checks. A bounded 136-bit prefix is enough
  for every accepted frame; trailing bits are ignored. ID/button/sequence and four
  trailing payload bytes persist, and M1 replays the frame exactly.
  Alps-FWB1U545 accepts only a 76-bit FSK zero-bit message with 55 preamble,
  matching button bytes, and nonzero/non-FFFFFFFF ID. The recording's long preamble
  is handled as a separate message. FoxFW-compatible keys use Key without 55,
  Data, and ten-byte Raw to retain the unknown nibble; M1 replays the complete
  frame exactly, while legacy no-Raw import remains supported.
  CodeAlarm-FRDPC2002 decodes exact 60-bit OOK zero-bit rows at 550 µs with
  100 µs tolerance. It preserves row 0 across tolerance-driven row closures,
  rejects nonzero prefixes and degenerate data, and recovers the folded 24-bit ID
  and four-bit button. Ordinary keys persist, and M1 replays the complete frame exactly.
  Astrostart-2000 receives exact 52-bit PPM rows at 326/526 µs with 80 µs
  tolerance, validates the inverse button byte and ID-nibble checksum, and
  preserves the fixed code. FoxFW alias keys load with the same gates. Custom TX
  emits three 53-pair uploads with 2 ms gaps. The 372.4 MHz preset is selectable.
  Chrysler-CarRemote is distinct from Chrysler V0. It reads 48-bit rows, or drops
  the trailing delimiter from rows of 49+ bits, then inverts/reverses each byte.
  Checksum and multi-button consistency are required. Both packets of a press
  report independently; ordinary keys persist. Exact TX reproduces the reference
  sync, 25-bit preamble, delimiter, both packets, gaps, and closing gap.
  Compustar-1WG3R validates 35-bit rows with 111 marker, usable ID, and inverse
  button, rejects bit 39 on longer rows, and suppresses within-message duplicates.
  Five-bit separators reset secondary-mode batches. FoxFW's 36-bit key retains the
  extra bit; TX sends three mark-width uploads. Valid inverted Compustar frames
  are deliberately withheld from Scher-Khan so this decoder can identify them.
  Audiovox-PROOE3B requires one exact 25-bit OOK PWM row, valid wire-bit masks,
  and nondegenerate inverted ID/button fields. Packed Lock/Unlock/Option/Trunk
  flags persist through FoxFW Audiovox PRO keys. TX sends a 1368 µs sync and three
  25-bit mark-width uploads. Actual rtl_433 recording pulses are host-tested.
  Mercedes V0 replays 112 bits with command-only restamping and adds the
  Unlock Follow-up burst. Opel V1 slides a 93-bit Manchester window, validates
  standard XTEA with tail `0x05`, and replays the complete frame exactly.
  GM keeps a rolling 112-bit PPM window and validates both additive checks;
  replay preserves all 14 bytes and inserts a closing HIGH before the 12 ms
  guard so the last bit is delimited. Mercedes V1 normalizes 122-bit polarity,
  validates field/check bits, waits for a non-chip to prove exact length, and
  rejects constant-run preambles. Four-copy TX restamps only the button and
  preserves counter/hop state. Tesla Charge sends five TE-aware copies of its
  fixed 50-bit code. Nidec RKE accepts 56–64 mark-width bits with zero-padded
  truncation and sanity-gates the ID/sequence/security/button fields; M1 replays
  the complete frame exactly. Renault V2 collects up to 200 Manchester-like bits,
  accepts 82–86 bits from its first `0x71EA` sync, and persists the first 64 bits
  plus the 18-bit tail through decimal `Data2` or `Key_2`. Its encrypted frame
  replays exactly without inventing clear serial/button/counter fields. Hyundai/Kia RIO
  validates its 64-bit serial/mask/checksum frame and sends three copies; TX
  rebuilds the mask and checksum from Serial/Btn, with packed-key fallback.
  Both formats persist Serial/Btn. SantaFe 13-16 receives its 80-bit PWM frame
  under AM/FM, validates CRC-8/`0x31`, and sends three copies with a rebuilt CRC.
  `Rolling`, `Serial`, `Cnt`, and `Btn` override packed-key fields; `Key_2`
  retains button/CRC. See `tests/test_subghz_auto_burst.c`.
  MARELLI is deliberately file-only: KAT documents the legacy decoder's
  two-bit-early misidentification of Fiat V1/Ford V3 frames. Saved keys replay
  three Manchester copies with `Extra`/`TE`, reference long-frame zero filling,
  and CRC regeneration. The registry has no live callback. See
  `tests/test_subghz_marelli.c`.
  VAG Polo accepts 80-bit frames behind `0x3F91` after at least 32 preamble
  ones. KAT's Atlas extension accepts `0x3FCD` and adds trunk/remote-start
  button nibbles. The complete header/payload persists as `Hdr`, `ButtonRaw`,
  and ten-byte `Data`; M1 replays the complete frame exactly. See
  `tests/test_subghz_auto_burst.c`.
  Fiat Ducato V0 receives 71 bits after 120 short preamble pulses and an 800 µs
  sync. It rejects degenerate serials but reports CRC mismatches with invalid
  status, matching KAT. `CRC`, `Hop`, and left-aligned nine-byte `Data` retain
  the complete frame, and M1 replays it exactly.
  Honda V6 decodes its encrypted 64-bit block only after two identical Miller
  copies and supports 313.85/433.92 MHz FSK. TX sends one OEM-shaped frame
  without advancing encrypted state. FoxFW variant-2 files pack transition
  widths into `Key`/`DataHi`; save/load convert them to the captured block.
  Honda V4 decodes 51 low-width PWM bits after three preamble cycles, checks
  button versus inverse byte, and permits the reference's 48-bit early end.
  Serial/Btn/Cnt persist, and M1 replays the complete frame exactly.
  Honda V7 receives 88 LSB-first PWM bits, reverses each byte, and gates on
  button/serial/XOR checksum. `Mode`, `CRC`, `Tail`, and eleven-byte `Data`
  preserve the frame, and M1 replays it exactly.
  Honda V9 collects up to 512 half-bit samples and accepts 134–136-bit frames
  in either polarity, validating the available CRC bits and serial/fingerprint.
  Seventeen-byte `Data`, `Fingerprint`, `CRC`, `TailHi`, and `TailLo` preserve
  the frame; M1 regenerates CRC for exact replay and rejects zero/max serials
  and fingerprints.
  HondaV2&V3 selects V2/V3 timing from the first pulse and collects up to 200
  Manchester bits. V2 validates sync/button pairs and replays from packed fields.
  Fixed/hopping V3 frames retain their complete 15-byte `Raw` and folded CRC for
  exact replay; older V3 files without Raw remain receive-only.
  Continental-KR5V2X scans bounded half-bit bursts for `0xF0F06` and validates
  112-bit ID/button/sequence/encrypted frames by sanity and XOR checksum.
  Complete frames persist as FoxFW `Continental RKE` 64-bit keys plus 14-byte
  `Raw` and replay exactly; the scanner is shared with Honda V10 suppression.
  Honda V10 uses a sliding 96-bit Manchester scan with flags/button/serial
  gates, inverted-counter recovery, and checksum-backed Continental suppression.
  `Flags`, `Status`, `Tail`, and twelve-byte `Data` persist, and M1 replays the
  complete frame exactly.
  Mitsubishi V1 accepts any `0001`-prefixed fob ID with fix `0xE0` and a closing
  one after at least seven equal preamble bits. Its bounded 200-bit buffer drops
  old noise at gaps. Four-copy TX repeats the captured frame unchanged; six-byte
  `Key_2`, `HopHi`/`HopLo`, and twelve-byte `Data` retain all 42 encrypted hop bits.
  Mazda V2 validates the complete normal/inverted sync behind at least 100 equal
  preamble samples. Its table-driven TX advances the eight-bit index, restamps
  native/alt Lock/Unlock/Trunk buttons, and sends three copies. The 63-bit key is
  authoritative on load; `Hdr` and `Disp` are derived on save. All 160 KAT golden
  next-key vectors and TX→RX are covered in `tests/test_subghz_auto_burst.c`.
  Mazda V1 scans bounded 400-bit bursts in either polarity for 71-bit `0xEC`
  frames, accepts button `0x26`, and delegates its three alternate buttons to
  Mazda V2. One-byte `Key_2` preserves the seven-bit tail; exact replay sends
  three copies without advancing encrypted state. See
  `tests/test_subghz_auto_burst.c`.
  Renault V1 (ARF) is the separate 82-bit type-table codec on the Renault V0
  Manchester wire, at 315/433.92/868.35 MHz AM/FM. Typed frames validate their
  type-specific preamble; Dynamic frames require two identical bursts. Replay
  preserves data/key2/preamble and emits ten three-burst uploads without advancing
  state. Legacy `Renault V1` bit-82 keys route to ARF; the HiTag2 88/104-bit path
  remains unchanged. `Key2`, `Preamble`, and `Recovered: 00` persist.
  Datsun Lada receives 88-bit FSK frames with XOR and HiTag2-family state checks.
  Fewer than 64 preamble shorts additionally require state verification, rejecting
  the Fiat-shaped false positive while accepting damaged genuine preambles. TX
  requires a learnable anchor, advances the 14-bit counter, maps four buttons,
  and emits two main frames plus counter tails. Complete eleven-byte `Raw` frames
  use reference byte order; malformed or unverifiable files cannot transmit.
  Renault/xHorse V4 uses its own four-state Manchester receiver, accepts 88–92
  bits after preamble/start, and requires XOR `0xFF`, an allowed button, and pad
  one. Identical frames are suppressed until reset. Decimal 24-bit `Data2` and
  eleven-byte `Data` preserve captures, and M1 replays the complete frame exactly.
  Opel Rolling decodes 60-bit presses and 32-bit held frames from 150 µs units,
  with nibble checks and skew tolerance. Press TX advances the 12-bit counter and
  per-press nibble, maps Lock/Unlock, and sends three copies. Held frames remain
  receive-only. Existing Opel V0/V1 decoders are independent.
  Volvo S40 receives strict 64-bit AM frames with 16+ preamble pairs, 12–20 ms
  start and >8 ms closing gaps. It recovers the down-counter and ID through the
  sum-parity forward/backward transform, rejecting zero/erased IDs and 80-bit
  Chrysler frames. Ordinary key persistence drives decoder-derived exact replay.
  Lexus UX uses the skew-correcting burst reader for 256-bit differential-
  Manchester FSK at 348 µs half bits. It handles either polarity, checks the
  header, byte markers, closing bits, and CRC-16, and recovers code/ID/button.
  Buffers are bounded at 2,560 samples and 2,048 pulses. Exact four-copy replay
  reconstructs the frame and regenerates CRC-16 from the saved fields.
  PSA 2-Button reads 76-bit skew-tolerant AM Manchester bursts. Its built-in
  table deciphers and validates the counter; TX generates counter + 1 when that
  succeeds and replays the captured code otherwise. Three press copies retain
  the header/button. KAT has no Flipper key layout, so none is synthesized.
  VW-1 receives 60 LSB-first PWM bits with strict pairs and stop/gap checks. It
  recovers the UID and 24-bit LFSR state, advances 23 ticks per TX, maps Lock/
  Unlock, and emits three copies. The complete frame persists in ordinary keys;
  no linear counter is inferred.
  LDV V0 receives the complete 128-bit Manchester frame with a 48-bit preamble,
  131–369/381–619 µs timing, fixed-field checks, and a duplicated-button gate.
  It recovers the LDV serial, two-bit button, 11-bit counter, and 40-bit hop.
  Complete Key/Key_2 persistence drives decoder-derived exact replay.
  Lexus V0 reads 224-bit AM frames with 16+ preamble pulses and custom long/short
  cells. Degenerate serials are rejected; the previous serial survives reset so
  the next complement verifies. Complete 28-byte `Raw` frames replay exactly;
  older files without Raw remain receive-only.
  BMW FZV receives 64-bit AM differential-Manchester frames at 315/433.92 MHz,
  requires two identical bursts, suppresses remaining copies, and recovers the
  cleartext ID byte. Ordinary keys persist and M1 emits four exact copies.
  See `tests/test_subghz_auto_burst.c`.
  Nissan V0 receives 64-bit AM differential-Manchester frames with its reference
  six-bit sync/marker and same-frame suppression. BMW FZV precedes this deliberately
  weak structural match. Ordinary keys persist and M1 replays the frame exactly.
  Toyota (FoxFW) selects Tundra's 67-bit NRZ or Prius/Corolla's 66–68-bit PWM
  from the preamble, applies variant-specific button/plausibility checks, and
  preserves sync/end-of-frame restarts across registry resets. Its `Toyota` key
  files persist the trailing bits as decimal `Tail`; M1 replays both B and C
  variants exactly. See `tests/test_subghz_auto_burst.c`.
  BMW V2 receives 56-bit AM frames with `0xCF`/`0x3A` framing, rejects degenerate
  carved serials, and handles the reference's short/long accumulator and trailing-bit
  alignment. Keys persist Serial/Cnt/Hdr/Trl, and M1 replays the complete frame
  exactly. See `tests/test_subghz_auto_burst.c`.
  BMW/Mini V3 receives 64-bit AM/FM Manchester payloads behind `0xCC`, validates
  the CAS3 XOR with seven or eight check bits, and permits checked release/type
  frames that FoxFW's unchecked whitelist rejects. Serial/Btn/Cnt persist; the
  HITAG2 authenticator and full-counter recovery primitives use the existing
  byte-oriented cipher. Saved keys can supply `Hitag2 Key`, `Hitag2 UID`, and
  `Hitag2 Counter`; TX verifies the captured authenticator, recovers a stale full
  counter within the CAS3 window, and sends four next-code copies. Missing or
  mismatched credentials reject TX.
  Audi V3 accepts its 96-bit FoxFW layout and the 97-bit sum-checked BCM2 layout
  on AM/FM, including inverted captures and a final bit supplied by the closing
  gap. Five auxiliary bytes preserve the 24-bit counter, check, and layout flag;
  files carry Btn/full Cnt/Chk/Data. Saved captures may add `Audi Key` (16-byte
  AES-128 key), `Audi Car` (four-byte car value), and `Audi Key ID` (four-byte ID).
  TX verifies the captured MAC, then emits counter + 3 with a selected button,
  fresh MAC, and sum. The full counter is recovered from Key and Key_2.
  BMW CAS3 (the distinct FOBworks PPM format) receives 64–128-bit AM frames and
  replays them unchanged three times. Eight-byte Data preserves all bits past Key;
  the post-callback reset retains the tail pulse for the next copy's sync. See
  `tests/test_subghz_auto_burst.c`.
  Suzuki TS002 receives 72-bit AM frames, recovers the nine-bit counter and rotated
  ID/mask, and preserves fixed bits. TX emits four next-press copies with Lock/
  Unlock selection and held-flag removal; malformed masks and degenerate IDs reject.
  See `tests/test_subghz_auto_burst.c`.

- Frequency presets use `SubGhzFreqMask`, a two-word bitset supporting up to
  128 indices. Do not reintroduce a `uint64_t` mask: 434.25 MHz pushed the real
  preset count to 64 plus Custom at index 64.
- Ford V3 US and EU validation is independent. US accepts the real Escape
  `0x08` flag and Lock/Unlock/Trunk/Panic buttons, while EU handles LDV-shaped
  frames and inverted counters. A US signature with trailing data must veto
  the unchecked EU fallback. Preserve 13-byte `Raw` and `Variant` fields.
- Scher-Khan Magic Code is distinct from the older 64-bit Magicar/Logicar
  decoders. The appended `SCHER_KHAN_MAGIC_CODE` registry entry handles
  35/51/57/63/64-bit frames and decodes 81/82-bit responses, with PRO1/PRO2
  field recovery and AM/FM coverage. TX uses the custom Magic Code waveform
  for typed files, advances 51/57-bit counters, and leaves untyped 64-bit
  Magicar/Logicar files on their legacy encoder. Apply KAT's corrected 51-bit
  serial mask, not Flipper-ARF's truncated mask. `LEGACY_PROTOCOL_MAX` and
  `SUBGHZ_IGNORE_MAX_PROTOCOLS` provide
  capacity for 224 to cover the in-flight KAT union without repeated resizing.
  The Magic Code decoder starts with an implicit zero MSB, so the custom
  encoder emits only the remaining `bit_count - 1` data bits and reserves the
  corresponding pair count. Keep the 51/57-bit encoder→decoder round trips.
  Settings files marked `subghz_freq_presets_v4=1` use current indices. Older
  files migrate once through the 434.25 MHz insertion (44–63), Elero 869.4 MHz
  insertion (60–64), and Astrostart 372.4 MHz insertion (28–65), preserving
  legacy, v2, and v3 saved indices. The registry currently has 218 entries. `SubGhzProtocolDef` is 20 bytes on ARM:
  flags (11 bits), type (3 bits), and filter (2 bits) share one `uint16_t` after the
  timing block. Keep new flag/type/filter values within those widths and preserve the
  layout regression in `test_subghz_registry`.
  HiTag2 key-store replacement also checks `f_error()` after reading so a
  truncated temporary file can never replace the original database.
- Fiat V2 preserves all 14 bytes in `Raw` and replays the documented
  `(!bit, bit)` Manchester waveform: a 256-cell wake burst followed by five
  frames in 125 ms slots. The receiver accepts one trailing stop/boundary cell;
  do not shrink its window to exactly 224 cells without checking the alternate
  224-cell prefix. Known-key forward TX advances the counter and recomputes
  the hop using the four Fiat V1 IV combinations. Real FCA button-flag frames
  and checked Maserati frames are replay-only: never synthesize their hops.
  See KAT `docs/fiat_v2.md` and `Sub_Ghz/subghz_fiat_v2.c`.
- `0:/SUBGHZ/assets/hitag2_keys.txt` uses Flipper/doctor-firmware records:
  `UID KEY EPOCH SEED`. Fiat keys use cipher order (standard rotated left two
  bytes); Renault keys use standard order. Parsing and both-order verification
  live in `subghz_hitag2_keys.c`; FatFs lookup/upsert lives in
  `m1_csrc/subghz_hitag2_key_store.c`. Never use an imported key until it
  reproduces the captured hop. Renault/Hitag2 RKE verification tries the
  recorded epoch and the next seven; Fiat V1/V2 use the recorded epoch.
- Hitag2 RKE receives adaptive 90–240 µs AM Manchester frames and persists the
  complete keystream and FoxFW `Data`. The recovery UI accepts two same-UID,
  different-keystream captures. A verified stored key generates the next
  counter/keystream and check byte for TX; TX stops at the 10-bit wrap because
  a recovered equivalent key must then be re-fit from fresh captures.
- Proto Pirate Brute Force keeps PSA and Renault seed searches and adds
  two-capture Fiat V1/V2/Hitag2 RKE HiTag2 recovery. The second capture must have the same
  UID and a different hop. `subghz_hitag2_hell.c` streams all 2^19 layer-0
  candidates through the public qDoctor 32-lane CPU kernel, verifies states
  immediately against the second hop, and supports all four Fiat V2 IV readings
  without large candidate/state arrays. It runs on the existing low-priority
  worker with cancellation and saves the recovered standard key through the
  verified key store. Renault V1 keeps its much faster seed-recovery path.
  `hitag2hell_f.inc` and `hitag2hell_kernel.inc` are qDoctor's GPL-3.0 kernel;
  preserve their provenance and the public vectors in `test_hitag2_hell.c`.
  Full on-device recovery is intentionally long; do not replace it with a
  reduced candidate range or run it as a routine HIL case. For scene lifecycle
  validation select only `subghz-proto-pirate-recovery`; do not run the full
  recursive Add Manually matrix for localized automotive changes.

## CLI receive and replay

- `subghz rx [frequency_Hz [0]]` listens for one second with AM650 and the live registry decoder, reports at most three full-width results, honors Protocol Filter, yields after each 64-edge batch, preserves non-RX events, and tears down/isolate the radio on every exit. The `subghz-cli-rx` HIL case covers argument rejection, two bounded no-fixture invocations, and subsequent RPC; it does not claim live protocol reception without an external transmitter.
- `subghz rx_raw [frequency_Hz]` shares the bounded listener but reports up to 24 signed mark/space durations (`+` ends at a falling edge, `-` at a rising edge). The `subghz-cli-rx-raw` case checks two bounded invocations and subsequent RPC without logging ambient samples or claiming fixture-based RF reception.
- `subghz tx [key_hex frequency_Hz te_us repeat [0]]` uses Momentum's Princeton defaults and the existing replay engine. The internal SI4463 is device `0`; M1 has no external CC1101 device. Parsed `Repeat:` values of 1–255 flow through Flipper/native key loading into generic, custom, and KeeLoq encoders. Omitted values retain protocol defaults.
- The CLI owns `0:/SUBGHZ/_cli_tx.sub` only for one command and removes it on every result. The focused `subghz-cli-tx` HIL case checks malformed-input rejection, authorized TX, cleanup, and subsequent CLI RPC.
- `subghz tx_from_file [path [repeat [0]]]` uses Momentum's `test.sub`/repeat-10/internal-device defaults. `sub_ghz_replay_file_once()` probes once, uses canonical native-NOISE direct dispatch, overrides parsed-key `Repeat:` without modifying the source, and repeats complete RAW waveforms. One-shot BACK cancellation returns status 8 so remaining repetitions do not restart. The `subghz-cli-tx-file` HIL case covers key, Flipper RAW, and native NOISE files and removes all fixtures/temp files.
- Native application RPC uses `0x90` load, `0x91` press, and `0x92` release. `m1_rpc.c` defers these operations to the RPC task; `m1_menu.c` services their main-queue TX completions while no Sub-GHz scene is active. Load validates native NOISE sample content, and release/USB reset must abort TX, remove `_flipper_tmp.sgh`, and free the saved path. Use `subghz-rpc-tx` for the two-cycle load/press/release, NACK, malformed-file, and cleanup check.
- `subghz decode_raw [path]` loads Flipper/native RAW captures and runs the shared offline decoder across the real registry. Initialize `subghz_decenc_init()` before `subghz_pulse_handler_reset()` so decoder callbacks and legacy timing tables are valid outside the Sub-GHz scene. Keep the pulse workspace heap-backed. The focused `subghz-decode-raw` HIL case uses two synthetic Princeton frames, temporarily enables Gates when that group is ignored, and restores the original Protocol Filter and removes its fixture in all outcomes.
- `subghz tx_carrier [frequency_Hz]` and `subghz rx_carrier [frequency_Hz]` provide bounded one-second CW TX and carrier/RSSI RX sessions. TX enforces regional authorization; both directions support BACK cancellation and complete radio teardown. The opt-in `subghz-cli-carrier` HIL case checks malformed-input rejection, one authorized 433.92 MHz TX and one RX session, cleanup, and subsequent RPC without claiming off-air reception.

## Sub-GHz Protocol Coverage Status

Saved→Emulate uses `flipper_subghz_load_key_file()` to preserve the tested
loader's complete auxiliary fields and raw-frame presence flags. Live Elero,
Somfy-IOHC, Lexus V0, and HondaV2&V3 captures forward their complete Raw frames
through `subghz_decenc_read()`; LDV V0 and PSA 2-Button save 8-byte and 2-byte
auxiliary words. Keep `subghz_capture_integration` and both file-format replay
suites in the validation set for changes to this path.

The Momentum decoder registry is covered, including Allstar Firefly. Phoenix V2
counter/button editing is `SUPPORTED` by `subghz_signal_fields_counter_edit_status`.
Info renderers are wired for KeeLoq, Nice FloR-S, CAME Atomo, Alutech AT-4N,
and Phoenix V2. Registry names follow Flipper spelling; legacy punctuation and
older M1 names remain accepted through the registry lookup aliases. The custom
waveform suite covers preambles, guards, polarity, integrity fields, multi-word
payloads, and multi-packet state; run `subghz_custom_waveforms` together with the
registry, signal-fields, signal-format, weather-parser, and affected automotive
waveform tests before declaring coverage complete. Live RF validation for every
protocol remains a separate external-fixture task.

**Not open work — do not re-open:** three "list-shaped" UIs are intentionally
excluded from the `subghz_submenu_model` + `m1_submenu_draw` widget migration
because they do not fit the simple-label-list shape the widget targets:
`SubGhzSceneConfig` (LEFT/RIGHT value columns with `<` `>` arrows),
the saved-file browser (delegates to the generic `storage_browse()` helper),
and the former Add Manually picker (already retired — now `SubGhzSceneSetType`,
which uses the widget).

---
