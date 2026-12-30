# Sub-GHz Momentum parity

Reference: Momentum-Firmware `dev` commit
`d3f89dfe2ef6b01839201598e9be1590cba80322`, particularly
`applications/main/subghz/` and `lib/subghz/`.
The audit distinguishes the main application's active registry from protocols
registered by Momentum's separate weather, TPMS, and pager applications.

## Protocols, files, and radio

| Capability | M1 status |
|---|---|
| Momentum main-registry decoders | Covered by M1's registry, including the later Allstar Firefly entry. M1 also includes the separately hosted weather, TPMS, pager, automotive, and community protocol families. |
| Flipper Key and RAW `.sub` import/export | Present in `flipper_subghz.c`, including protocol-specific auxiliary fields and wide RAW payload preservation. |
| Native NOISE and PACKET `.sgh` | Present with direct native NOISE streaming and PACKET conversion. |
| `Repeat:` on key files | Parsed and retained in Flipper and native formats; generic, custom, and KeeLoq encoders honor a valid value of 1–255, while omitted/zero values retain protocol defaults. |
| Flipper-compatible modulation families | AM270, AM650, FM238, FM476, FM12K, MSK100K, and GFSK10K are present, plus capture-derived FM24K and HondaFM profiles. |
| Frequency hopping and protocol-group filtering | Present, including guided Smart ID hopping and persisted ignore groups. |
| External CC1101 module selection | Not applicable to M1's built-in SI4463 hardware. CLI device argument `0` denotes the internal radio; external-device requests are rejected. |

## On-device workflows

| Capability | M1 status |
|---|---|
| Read, Read Raw, Saved, and decoded TX | Present with scene-native lifecycle, waveform display, save, and hold-to-repeat. |
| Playlist, multi-button Remote, and Bind Remote | Present. |
| Add Manually and counter/button editing | Present for the registered editable protocols; M1 does not load Momentum's FAP plugin directly. |
| Frequency/spectrum/RSSI scanners and Smart ID | Present under Analyzer. |
| Weather, TPMS, network and restaurant pagers | Present as dedicated scenes with persistence and applicable TX flows. |
| Protocol filtering, regional TX checks, and raw decode | Present. |
| GPS display and Momentum chat workflow | Not present in M1's Sub-GHz application. |

## CLI and application RPC

| Momentum capability | M1 status |
|---|---|
| `subghz tx [key frequency te repeat [device]]` | Implemented for Princeton 24-bit keys using the internal radio. Defaults match Momentum; explicit arguments require all four values, repeat is bounded to 1–255, and only device `0` is accepted. |
| `subghz tx_from_file <path> <repeat> [device]` | Implemented for Flipper Key/RAW and native PACKET/NOISE files. Defaults are `0:/SUBGHZ/test.sub`, repeat 10, and internal device 0. Key files override their saved `Repeat:` value; RAW captures repeat the complete waveform. BACK stops remaining repetitions. |
| `subghz rx [frequency] [device]` | Implemented as a continuous AM650 listener using the full registry and Protocol Filter. It reports up to three protocol/key/bit results plus a total count, stops on Ctrl+C/BACK, preserves non-radio events, and restores the radio on every exit. Only device `0` is accepted. |
| `subghz rx_raw [frequency]` | Implemented as a continuous AM650 listener. It reports up to 24 signed mark/space durations plus a total count, stops on Ctrl+C/BACK, then restores the radio. |
| `subghz decode_raw <path>` | Implemented with the shared offline registry decoder. Results include protocol, full-width key, bit count, and repeat confidence; the persisted Protocol Filter remains authoritative. |
| `subghz chat [frequency] [device] [message]` | Implemented with the Momentum GFSK10K data rate/deviation, sync `0x464C`, variable-length 1–60-byte packets, payload CRC, interactive line editing, and Enter-to-send. The optional trailing message provides one-shot automation. Ctrl+C/BACK stops the session; only device `0` is accepted. |
| Debug `tx_carrier [frequency]` and `rx_carrier [frequency]` | Implemented as continuous CW TX and carrier/RSSI RX sessions with regional TX enforcement, Ctrl+C/BACK cancellation, watchdog service, and complete radio cleanup. |
| Debug `encrypt_keeloq <source> <destination> <IV>` and `encrypt_raw ...` | Implemented with M1's AES-256-CBC `M1KL` container, existing product key, and caller-supplied 16-byte IV. These produce M1-encrypted containers, not Flipper secure-enclave files. |
| App RPC load-file and button press/release | Implemented as native RPC `0x90` load, `0x91` press, and `0x92` release. Load validates and prepares Flipper/native files; press starts repeating TX; release or USB session reset stops TX and removes temporary state. Invalid paths/files and state transitions return specific NACKs. |

## Validation

The `subghz_cli_parse` suite covers RX/TX defaults and decode paths, explicit
arguments, malformed input, bounds, and trailing text/whitespace after optional
internal-device arguments without uninitialized reads. Existing registry, file-format, replay,
protocol, and lifecycle suites remain mandatory for changes to shared encoding.
The focused `subghz-cli-rx` case exercises invalid-input rejection, two continuous
no-fixture listeners with Ctrl+C, and subsequent RPC; it does not claim live protocol decode.
`subghz-cli-rx-raw` similarly checks continuous RAW listening, Ctrl+C, and RPC without logging
ambient samples. The focused `subghz-cli-tx` case exercises malformed-input rejection, authorized
TX, early Ctrl+C cancellation, temporary-file cleanup, and subsequent RPC without claiming independent
off-air reception; it passes on the connected M1. `subghz-decode-raw` passes with
a two-frame Princeton fixture, including repeat count 2, fixture cleanup, and
restoration of an initially ignored Gates group. `subghz-cli-tx-file` passes for
a key-file repeat override, two complete Flipper RAW repetitions, and direct
native NOISE TX, with fixture/temp cleanup; none claims independent off-air
reception. `subghz-rpc-tx` passes two load/press/release cycles, invalid-state
and malformed-native-file NACKs, temp-file cleanup, and subsequent RPC. The
opt-in `subghz-cli-carrier` case passes argument rejection, continuous carrier RX
and authorized 433.92 MHz CW TX with Ctrl+C, cleanup, and subsequent RPC without
claiming off-air reception. `subghz-cli-chat` passes one-shot and interactive
packet TX, continuous RX, Ctrl+C, and RPC recovery; no peer reception is claimed.
`subghz-cli-encrypt` passes both M1 container commands, caller-IV verification,
invalid/missing input, cleanup, and subsequent CLI RPC. The current build uses
1,047,512 bytes of FLASH (40 bytes free) and 638,992 bytes of RAM.

Live RF validation for every protocol requires corresponding external
transmitters or receivers and is not inferred from host fixtures.
