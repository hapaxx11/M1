**Sub-GHz: Momentum-compatible Princeton CLI TX** — added `subghz tx` with Momentum defaults, bounded repeat/frequency/timing validation, internal-device selection, temporary-key cleanup, and focused `subghz-cli-tx` hardware coverage.

**Sub-GHz: file-based CLI transmission** — added Momentum-compatible `subghz tx_from_file` defaults and validation, key-file repeat overrides, complete Flipper/native RAW repetition, cancellation, direct native NOISE streaming, and `subghz-cli-tx-file` hardware coverage.

**Sub-GHz: live CLI receiving** — added Momentum-style `subghz rx [frequency_Hz [0]]` with AM650 decoding, a one-second bounded listen window, up to three full-width results, Protocol Filter support, non-radio event preservation, complete radio cleanup, and focused repeated-invocation HIL coverage.

**Sub-GHz: live RAW CLI capture** — added `subghz rx_raw [frequency_Hz]` with a one-second/24-sample bound, signed mark/space output, shared radio cleanup, and repeated no-fixture HIL coverage that never logs ambient samples.

**Sub-GHz: offline RAW CLI decoding** — added `subghz decode_raw <path>` using the full protocol registry, with decoded key/protocol/repeat output, bounded result storage, heap-backed pulse workspace, and focused `subghz-decode-raw` hardware coverage that preserves Protocol Filter settings.

**Sub-GHz: key Repeat persistence** — Flipper and native key files now retain and honor `Repeat: 1..255` through generic, custom, and KeeLoq replay paths; omitted fields retain protocol defaults.

**Documentation:** added a source-audited Momentum Sub-GHz parity matrix covering protocol registries, file formats, workflows, CLI, RPC, and validation.
