# Momentum CLI capability parity

Reference: Momentum `dev` commit `d3f89dfe2ef6b01839201598e9be1590cba80322`.
This matrix covers the CLI families in the extended NFC/LF-RFID/IR/Sub-GHz parity
scope. Protocol implementation and physical RF validation are tracked separately
in the module parity matrices.

| Family | Momentum commands | M1 status | Remaining work |
|---|---|---|---|
| NFC | `field`, `scanner`, `emulate`, `dump`, `mfu info/rdbl/wrbl`, `raw`, `apdu` | Implemented | Preserve exact options and bounded lifecycle; physical card/reader checks remain fixture-dependent |
| LF-RFID | `read`, `write`, `emulate`, `raw_read`, `raw_emulate`, `raw_analyze` | Implemented | All six commands use bounded parsers and existing worker/file paths; synthetic HIL covers typed/RAW emulation, RAW analysis, overwrite protection, and cleanup; physical tag validation remains fixture-dependent |
| Infrared | `rx [raw]`, parsed/RAW `tx`, `decode`, `universal list`, universal signal TX | Implemented | Decoded/RAW listeners support Ctrl+C/BACK with watchdog-safe cleanup; all command forms are implemented; live signal validation remains fixture-dependent |
| Sub-GHz | `chat`, `tx`, `rx`, `rx_raw`, `decode_raw`, `tx_from_file`, debug `tx_carrier/rx_carrier`, `encrypt_keeloq`, `encrypt_raw` | Implemented | Interactive chat, continuous listeners, early replay cancellation, and encrypted M1 containers are covered. External CC1101 selection is not applicable to M1's SI4463; live RF fixtures remain separate |

All new parsers use bounded token/hex helpers and synthetic regression fixtures.
Device tests must not claim live RF reception or transmission without an observed
fixture result.
