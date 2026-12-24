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
Keys entry/cancel/re-entry. It does not prove iClass transport, result rendering,
reader capture, or offline recovery without compatible physical hardware. Record
those functional paths as skips unless they were exercised; never convert safe
menu responsiveness into an iClass read or recovery pass. Actual validation must
use synthetic/redacted reporting and bounded cleanup.
