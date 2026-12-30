# Momentum RFID capability parity

This matrix tracks M1 125 kHz RFID against Momentum Firmware `dev` commit
`d3f89dfe2ef6b01839201598e9be1590cba80322` (2026-08-18). Reference sources are
`lib/lfrfid/protocols/` and `applications/main/lfrfid/scenes/`.

## Protocols, emulation, and T5577 writing

M1 registers every protocol in the Momentum baseline:

- AWID, Electra, EM4100, FDX-A, FDX-B, Gallagher, GProxII, H10301,
  HID Ex Generic, HID Generic, Idteck, Indala224, Indala26, InstaFob,
  IoProx XSF, Jablotron, Keri, Nexwatch, Noralsy, PAC/Stanley, Paradox,
  Pyramid, Securakey, and Viking.
- M1 additionally exposes EM4100 32-bit and 16-bit variants.

The protocol registry includes decoder, encoder, and T5577 writer callbacks.
`tests/test_lfrfid_remaining.c` checks every remaining protocol has encoder and
writer implementations and covers repeated encoder round trips and T5577 block
layouts. Other LF-RFID suites cover framing, parity, credential extraction,
Manchester decoding, file compatibility, and write timing.

Protocol presence is not a substitute for physical-card validation. Continue to
record unavailable card fixtures as skips.

## Workflows

| Capability | M1 status | Remaining work |
|---|---|---|
| Automatic Read, saved keys, emulation, write, info, rename, delete | Implemented | Preserve host tests and applicable card validation |
| Add Manually across registered protocols | Implemented | Preserve per-protocol field and save/load coverage |
| Read ASK only / Read PSK only | Implemented | Utilities offers ASK-only 125/128/134.2 kHz and PSK-only 62.5 kHz reads; automatic mode is restored on exit |
| RAW RFID read, save, info, and selection | Implemented | Five-second ASK/PSK capture saves bounded Momentum-compatible files at fixed 125/62.5 kHz; Saved validates complete files and displays their full 32-bit pulse count; incremental parsing preserves partial varints across arbitrary chunk splits and counts beyond 7,200 pulses |
| RAW RFID emulation | Implemented | Saved RAW actions stream files through two 3,600-pulse banks carved from the existing 7,200-entry allocation, including retained chunks resumed by pair offset; ISR notifications trigger task-only SD refills and stop/deinit cleanup; receiver-based RF validation remains a fixture skip |
| Write saved data to T5577 | Implemented | Preserve all registered writer callbacks |
| Write and set T5577 password | Implemented | Saved Write + Password supports unprotected tags with password confirmation, data/password/config-last ordering, and protocol read-back; validate on a writable fixture when available |
| Clear T5577 password | Implemented | Preserve bounded write/read-back behavior |
| RFID RPC application control | Implemented | RPC `0x93` load, `0x94` emulate start, `0x95` stop, `0x96` typed T5577 write, and `0x97` read are implemented with strict paths/state, bounded startup/write/read completion, synchronous teardown, USB-reset cleanup, and HIL. Saved typed and RAW ASK/PSK files share the same emulation commands. Read responses contain found status, protocol ID, and bounded credential bytes, with optional automatic/ASK/PSK/125 kHz modes. Physical tag writing/read-back and RF reception need writable-tag/receiver fixtures |
| `.rfid` import and Flipper protocol names | Implemented | Keep all Momentum names interoperable |
| Pet Scanner | M1 extension | Retain |
| RFID Fuzzer and Brute Force FC | M1 extensions | Retain bounded cancellation and cleanup |
| T5577 Info, Erase Tag, diagnostics | M1 extensions | Retain |

## CLI session behavior

All six Momentum commands are present. CLI reads, typed/RAW emulation, and RAW
capture run until completion or Ctrl+C/BACK with watchdog service and synchronous
worker cleanup. Ctrl+C retains a new RAW capture; the interactive five-second UI
retains its existing delete-on-cancel behavior. RPC reads and writes preserve
bounded completion semantics.

## Remaining implementation order

1. Validate RPC and local write/read-back on writable tags and protocol reception on matching fixtures.

The `rfid-rpc-emulate` case passes two typed and one RAW saved-key load/start/stop session, duplicate-operation rejection, malformed-file handling, fixture cleanup, and re-entry. Automatic and PSK-only RPC reads also return bounded results. The corresponding build uses 1,047,512 bytes of FLASH (40 bytes free) and 638,992 bytes of RAM; the full IR-library archive contains 1,565 files and 1,453,303 bytes, while essentials contains 127 files and 519,261 bytes. All 332 host tests and 385 Python lifecycle/fixture tests pass on this source.

Carrier-specific reads and password-protected T5577 writing are implemented.

RAW capabilities should be visible user features. Do not hide them behind a
debug-only lock when the implementation is bounded and tested.
