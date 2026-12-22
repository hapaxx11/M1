# Phase Checklist — KAT protocol parity

## PR Metadata
- **PR Title**: Port KAT protocol coverage to M1
- **PR Description**: Adapt KAT's registered protocol and codec coverage to the M1 registry, SI4463 capture paths, persistence, filtering, and applicable transmission, with host-tested implementations and documented hardware-specific exceptions.

## Phases

### Phase 1 — PPA protocol
- **Description**: Add the stateful 28/56-bit PPA receiver, static/next-counter TX encoder, registry integration, and host waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add PPA static and rolling-code support`

### Phase 2 — JLR V2 protocol
- **Description**: Add open/encrypted 144-bit JLR V2 reception and open-key next-press Manchester TX with persistence and host tests.
- **Status**: ✅ Complete
- **Commit**: `Add JLR V2 decode and cleartext TX support`

### Phase 3 — Chamberlain codecs
- **Description**: Replace the placeholder DIP decoders with KAT's clock-tolerant codec, add tri-state reception/TX, and cover both with host tests.
- **Status**: ✅ Complete
- **Commit**: `Add clock-tolerant Chamberlain tri-state codec`

### Phase 3A — Registry identity correction
- **Description**: Keep the real Security+ 1.0 decoder under its upstream name, remove the generic placeholder, and reserve Cham_Code for the actual DIP codec.
- **Status**: ✅ Complete
- **Commit**: `Correct Security+ and Chamberlain registry identities`

### Phase 4 — Verification and documentation
- **Description**: Run targeted/full host tests and firmware build, inspect RAM headroom, update protocol documentation and the KAT tracker, and add a changelog fragment.
- **Status**: ✅ Complete
- **Commit**: `Document KAT protocol parity`

### Phase 5 — Complete KAT coverage
- **Description**: Inventory all 172 registered KAT decoders and their variants, then implement every remaining compatible RX/TX codec in shared, flash-conscious phases.
- **Status**: ✅ Complete
- **Commit**: `Add complete KAT coverage inventory`

### Phase 5A — RogueMaster fixed-code family
- **Description**: Implement Freezer, Faac TM, and Proteco RX/TX, including repeat, measured-clock, guard, button, and persistence behavior.
- **Status**: ✅ Complete
- **Commit**: `Add Freezer Faac TM and Proteco codecs`

### Phase 5B — Gate and home fixed-code family
- **Description**: Implement Doorbell32, KeyFinder2, HT680, and Prastel with exact receive gates, applicable TX, persistence, and host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Doorbell32 KeyFinder2 HT680 and Prastel`

### Phase 5C — EDGE and S508
- **Description**: Implement Telcoma/Cardin EDGE RX/TX and Cardin S508's 128-bit receive-only decoder with wide-field persistence and host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Telcoma EDGE and Cardin S508 codecs`

### Phase 5D — BelKorn wide rolling codec
- **Description**: Implement BelKorn 118-bit RX, origin recovery, next-counter/button TX, Data persistence, and exhaustive counter tests.
- **Status**: ✅ Complete
- **Commit**: `Add BelKorn rolling-code codec`

### Phase 5E — Urmet PPM-USART codec
- **Description**: Implement Urmet wake/PPM reception, inverted-USART validation, Raw/Gaps TX reconstruction, and host tests without permanent frame buffers.
- **Status**: ✅ Complete
- **Commit**: `Add Urmet PPM-USART codec`

### Phase 5F — Elero FSK PCM codec
- **Description**: Implement Elero's 13 µs FSK PCM receiver, PN9 de-whitening, CRC and command recovery, persistence, and host waveform tests; retain receive-only behavior.
- **Status**: ✅ Complete
- **Commit**: `Add Elero FSK PCM codec`

### Phase 5G — Somfy IOHC codec
- **Description**: Review and port Somfy-IOHC reception and any applicable transmission behavior, with integrity checks, persistence, filtering, and host waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Somfy IOHC codec`

### Phase 5H — RojaFlex FSK codec
- **Description**: Implement RojaFlex remote, shutter, and bridge reception with CRC/Token-II validation, wide-field persistence, and host waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add RojaFlex FSK codec`

### Phase 5I — Microchip HCS361/HCS362 codecs
- **Description**: Implement all six HCS361 OOK variants and both HCS362 PWM/Manchester variants with CRC/noise gates, capture persistence, and host waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Microchip HCS361 and HCS362 codecs`

### Phase 5J — Flash headroom recovery
- **Description**: Recover enough firmware flash for the remaining KAT codec families without removing existing behavior, then verify the complete host suite and ARM memory summaries.
- **Status**: ✅ Complete
- **Commit**: `Recover flash headroom for protocol coverage`

### Phase 5K — Nice One and O-Code variants
- **Description**: Extend Nice FloR-S with Nice One 72-bit CRC/tail handling and O-Code installer-mask/counter behavior, applicable TX, persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Nice One and O-Code variants`

### Phase 5L — Initial automotive burst codecs
- **Description**: Add a bounded Manchester burst reader, Renault 1-Button and Isuzu Static receive gates, capture persistence, and synthetic waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Renault 1-Button and Isuzu Static decoders`

### Phase 5M — Kia burst codecs
- **Description**: Add Kia Mobis, Denso, and Forte polarity-tolerant Manchester RX with exact sync/repeat gates, auxiliary persistence, and multi-copy waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Kia Mobis Denso and Forte decoders`

### Phase 5N — GM RFA and Subaru V1
- **Description**: Add skew-corrected GM RFA RX and Subaru V1 checksum RX/three-copy next-counter TX, with persistence and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add GM RFA and Subaru V1 codecs`

### Phase 5O — Subaru V2
- **Description**: Add bounded differential-Manchester RX with twin-sync framing, key-ID recovery, complete 128-bit persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Subaru V2 differential Manchester decoder`

### Phase 5P — Isuzu Rolling
- **Description**: Add skew-corrected differential-Manchester RX with 105-cell and matching-copy gates, trailer persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Isuzu Rolling decoder`

### Phase 5Q — Mitsubishi V0
- **Description**: Add the 96-bit PWM decoder, raw five-copy replay, auxiliary persistence, and 61-bit Kia V0 delegation with host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Mitsubishi V0 codec`

### Phase 5R — Opel V0 and Chevrolet V0
- **Description**: Add Opel burst-width RX and Chevrolet skew-corrected whole-burst Manchester RX with framing gates, persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Opel V0 and Chevrolet V0 decoders`

### Phase 5S — Porsche Cayenne
- **Description**: Add PWM RX, full counter recovery, four-frame VAG TX, and Porsche AG/Counter persistence compatibility with host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Porsche Cayenne codec`

### Phase 5T — BMW
- **Description**: Add 128-bit Manchester RX, structural gates, button-only three-copy TX, auxiliary persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add BMW 128-bit codec`

### Phase 5U — Mazda Siemens
- **Description**: Add pair-based Manchester RX, Siemens XOR/checksum recovery, four-copy next-counter TX, aliases, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Mazda Siemens codec`

### Phase 5V — Sheriff CFM
- **Description**: Add model-specific validated KeeLoq RX/rolling TX using the existing key store, priority over generic KeeLoq, and synthetic-key host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Sheriff CFM codec`

### Phase 5W — Honda V5
- **Description**: Add both CRC-gated Honda V5 variants with AM/FM RX, priority over Honda Static, persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Honda V5 decoder`

### Phase 5X — Mercedes V0 and Opel V1
- **Description**: Add Mercedes command replay with Unlock follow-up and Opel XTEA-validated RX, with persistence and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Mercedes V0 and Opel V1 codecs`

### Phase 5Y — GM PPM codec
- **Description**: Add rolling 112-bit PPM RX, additive integrity gates, exact raw replay, auxiliary persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add GM PPM codec`

### Phase 5Z — Mercedes V1
- **Description**: Add 122-bit polarity-normalizing RX, exact-length/field gates, button-only four-copy TX, persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Mercedes V1 codec`

### Phase 5AA — Tesla Charge and Nidec RKE
- **Description**: Add Tesla fixed-code five-copy RX/TX and Nidec sanity-gated FSK RX with truncation/persistence, with host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Tesla Charge and Nidec RKE codecs`

### Phase 5AB — Renault V2
- **Description**: Add the 82-bit sync-gated Manchester-like decoder, Data2/Key_2 persistence, and host waveform/interop tests without key-file TX.
- **Status**: ✅ Complete
- **Commit**: `Add Renault V2 decoder`

### Phase 5AC — Hyundai/Kia RIO
- **Description**: Add checksum-gated 64-bit RX, three-copy fixed-code TX with Serial/Btn rebuilding, persistence, and oracle waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Hyundai Kia RIO codec`

### Phase 5AD — SantaFe 13-16
- **Description**: Add CRC-gated 80-bit AM/FM RX, three-copy TX with Rolling/Serial/Cnt/Btn rebuilding, tail persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add SantaFe 13-16 codec`

### Phase 5AE — MARELLI saved-key replay
- **Description**: Add MARELLI key loading and three-copy Manchester replay with Extra/TE persistence and reference long-frame rebuilding, while retaining the intentional no-live-decode behavior.
- **Status**: ✅ Complete
- **Commit**: `Add MARELLI saved-key replay`

### Phase 5AF — VAG Polo
- **Description**: Add 80-bit Polo/Atlas Manchester RX, structural/button gates, Hdr/ButtonRaw/Data persistence, and waveform/file tests without key-file TX.
- **Status**: ✅ Complete
- **Commit**: `Add VAG Polo and Atlas decoder`

### Phase 5AG — Fiat Ducato V0
- **Description**: Add 71-bit preamble/sync-gated Manchester RX, CRC-status reporting, CRC/Hop/Data persistence, and waveform/file tests without key-file TX.
- **Status**: ✅ Complete
- **Commit**: `Add Fiat Ducato V0 decoder`

### Phase 5AH — Honda V6
- **Description**: Add matched-copy Miller RX, same-block TX, FoxFW variant-2 Key/DataHi packing, persistence, and waveform/damage/conversion tests.
- **Status**: ✅ Complete
- **Commit**: `Add Honda V6 Miller codec`

### Phase 5AI — Honda V4
- **Description**: Add 51-bit low-width PWM RX with preamble/inverse-byte gates, early completion, field persistence, and host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Honda V4 decoder`

### Phase 5AJ — Honda V7
- **Description**: Add 88-bit LSB-first PWM RX with byte reversal and integrity gates, Mode/CRC/Tail/Data persistence, and host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Honda V7 decoder`

### Phase 5AK — Honda V9
- **Description**: Add 134–136-bit burst Manchester RX with CRC gates and 17-byte persistence, including FoxFW metadata and host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Honda V9 decoder`

### Phase 5AL — HondaV2&V3
- **Description**: Add runtime V2/V3 timing selection, Manchester burst RX, V2 button framing, V3 folded CRC, and host tests; no upstream key format.
- **Status**: ✅ Complete
- **Commit**: `Add Honda V2 V3 decoder`

### Phase 5AM — Continental KR5V2X
- **Description**: Add 112-bit FSK Manchester RX with checksum/sanity gates, Raw persistence, FoxFW key compatibility, and a reusable half-bit scanner for Honda V10.
- **Status**: ✅ Complete
- **Commit**: `Add Continental KR5V2X decoder`

### Phase 5AN — Honda V10
- **Description**: Add sliding 96-bit Manchester RX with structural gates, Continental suppression, Flags/Status/Tail/Data persistence, and host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Honda V10 decoder`

### Phase 5AO — Mitsubishi V1
- **Description**: Add generalized 96-bit FSK/AM RX, four-copy same-frame TX, 42-bit Hop and FoxFW metadata persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Mitsubishi V1 codec`

### Phase 5AP — Mazda V2
- **Description**: Port KAT's Mazda V2 receive behavior and any applicable TX/persistence with oracle and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add Mazda V2 codec`

### Phase 5AQ — Renault V1 ARF
- **Description**: Port the ARF Renault V1 variant and applicable TX/persistence while retaining the existing HiTag2 implementation.
- **Status**: ✅ Complete
- **Commit**: `Add Renault V1 ARF variant`

### Phase 5AR — Datsun Lada
- **Description**: Port KAT's Datsun Lada codec with applicable replay, persistence, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add Datsun Lada codec`

### Phase 5AS — Renault/xHorse V4
- **Description**: Port Renault/xHorse V4 receive, applicable TX, and complete frame persistence with reference tests.
- **Status**: ✅ Complete
- **Commit**: `Add Renault xHorse V4 codec`

### Phase 5AT — Opel Rolling
- **Description**: Port KAT's Opel Rolling decoder, any applicable TX, persistence, and integrity tests.
- **Status**: ✅ Complete
- **Commit**: `Add Opel Rolling codec`

### Phase 5AU — Volvo S40
- **Description**: Port Volvo S40 receive and any applicable TX/persistence with KAT reference tests.
- **Status**: ✅ Complete
- **Commit**: `Add Volvo S40 codec`

### Phase 5AV — Lexus UX
- **Description**: Port Lexus UX receive and any applicable TX/persistence with oracle and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add Lexus UX codec`

### Phase 5AW — PSA 2-Button
- **Description**: Port KAT's PSA two-button codec with integrity, replay, persistence, and waveform tests as applicable.
- **Status**: ✅ Complete
- **Commit**: `Add PSA 2-Button codec`

### Phase 5AX — VW-1
- **Description**: Port VW-1 receive and applicable TX/persistence with KAT oracle and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add VW-1 codec`

### Phase 5AY — LDV V0
- **Description**: Port LDV V0 receive and applicable TX/persistence with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add LDV V0 codec`

### Phase 5AZ — Lexus V0
- **Description**: Port Lexus V0 receive and applicable TX/persistence with reference tests and Ford/LDV overlap review.
- **Status**: ✅ Complete
- **Commit**: `Add Lexus V0 codec`

### Phase 5BA — Mazda V1
- **Description**: Port Mazda V1 receive and applicable replay/persistence, including its Mazda V2 delegation behavior.
- **Status**: ✅ Complete
- **Commit**: `Add Mazda V1 codec`

### Phase 5BB — BMW FZV
- **Description**: Port BMW FZV receive and applicable TX/persistence with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add BMW FZV codec`

### Phase 5BC — Nissan V0
- **Description**: Port Nissan V0 receive and applicable TX/persistence, preserving BMW FZV priority.
- **Status**: ✅ Complete
- **Commit**: `Add Nissan V0 codec`

### Phase 5BD — Toyota FoxFW
- **Description**: Port Toyota FoxFW receive and applicable TX/persistence with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add Toyota FoxFW codec`

### Phase 5BE — BMW V2
- **Description**: Port BMW V2 receive and applicable TX/persistence with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add BMW V2 codec`

### Phase 5BF — BMW/Mini V3
- **Description**: Port BMW/Mini V3 receive and applicable TX/persistence with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add BMW and Mini V3 codec`

### Phase 5BG — BMW V3 keyed TX
- **Description**: Integrate owner-supplied CAS3 ID/UID/key/full-counter state with verified recovery and next-code TX.
- **Status**: ✅ Complete
- **Commit**: `Add BMW V3 keyed TX`

### Phase 5BH — Audi V3
- **Description**: Port Audi V3 receive and applicable TX/persistence with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add Audi V3 codec`

### Phase 5BI — Audi V3 keyed TX
- **Description**: Integrate owner-supplied BCM2 car/key IDs and AES key with verified next-counter TX.
- **Status**: ✅ Complete
- **Commit**: `Add Audi V3 keyed TX`

### Phase 5BJ — BMW CAS3
- **Description**: Port the distinct BMW CAS3 PPM decoder and applicable TX/persistence with reference tests.
- **Status**: ✅ Complete
- **Commit**: `Add BMW CAS3 PPM codec`

### Phase 5BK — Suzuki TS002
- **Description**: Port Suzuki TS002 receive and applicable TX/persistence with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add Suzuki TS002 codec`

### Phase 6A — Honda-KR5V2X1X
- **Description**: Port the Honda-KR5V2X1X rtl_433 receive-chain codec with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add Honda KR5V2X1X codec`

### Phase 6B — MIC6SC2-CarRemote
- **Description**: Port the MIC6SC2-CarRemote rtl_433 receive-chain codec with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add MIC6SC2 car remote codec`

### Phase 6C — Opel-Mokka
- **Description**: Port the Opel-Mokka rtl_433 receive-chain codec with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add Opel Mokka codec`

### Phase 6D — Siemens-5WY72XX
- **Description**: Port the Siemens-5WY72XX rtl_433 receive-chain codec with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add Siemens 5WY72XX codec`

### Phase 6E — Alps-FWB1U545
- **Description**: Port the Alps-FWB1U545 rtl_433 receive-chain codec with reference, FoxFW persistence, and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add Alps FWB1U545 codec`

### Phase 6F — CodeAlarm-FRDPC2002
- **Description**: Port the CodeAlarm-FRDPC2002 rtl_433 receive-chain codec with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add CodeAlarm FRDPC2002 codec`

### Phase 6G — Astrostart-2000
- **Description**: Port Astrostart-2000 PPM RX, FoxFW persistence, three-copy TX, and the 372.4 MHz preset migration.
- **Status**: ✅ Complete
- **Commit**: `Add Astrostart 2000 codec`

### Phase 6H — Chrysler-CarRemote
- **Description**: Port the Chrysler-CarRemote rtl_433 receive-chain codec with reference and damage tests.
- **Status**: ✅ Complete
- **Commit**: `Add Chrysler car remote codec`

### Phase 6I — Compustar-1WG3R
- **Description**: Port Compustar-1WG3R row-wise RX, FoxFW persistence, Scher-Khan suppression, and three-copy TX.
- **Status**: ✅ Complete
- **Commit**: `Add Compustar 1WG3R codec`

### Phase 6J — Audiovox-PROOE3B
- **Description**: Port Audiovox-PROOE3B RX, FoxFW persistence, and three-copy sync-aware TX.
- **Status**: ✅ Complete
- **Commit**: `Add Audiovox PROOE3B codec`

### Phase 7 — Final KAT registry audit
- **Description**: Close Hitag2 RKE and remaining wide-field persistence, add UI recovery and applicable keyed/fixed-code TX, verify complete host/firmware validation, and finalize coverage documentation.
- **Status**: ✅ Complete
- **Commit**: `Complete KAT protocol coverage audit`

### Phase 5BI-H — Recover registry flash headroom
- **Description**: Replace per-protocol renderer pointers with an indexed lookup and exclude non-Queens games from the firmware target/menu while retaining their sources.
- **Status**: ✅ Complete
- **Commit**: `Recover flash headroom for codec ports`
