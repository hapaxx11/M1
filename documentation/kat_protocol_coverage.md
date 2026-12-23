# KAT protocol coverage

## Scope and method

This inventory tracks KAT at revision `a201c557` against the M1 registry. KAT's
`ProtocolRegistry::decoders()` contains 172 registered decoders after comments
and intentionally unregistered reference modules are excluded. The initial M1
comparison found 87 direct normalized-name counterparts and the 85 gaps listed
below. The PPA, JLR V2, and Chamberlain work on this branch is already included
in the M1 side of that comparison. Freezer, Faac TM, Proteco, Doorbell32,
KeyFinder2, HT680, Prastel, Telcoma/Cardin EDGE, Cardin S508, BelKorn, Urmet,
Elero, Somfy-IOHC, RojaFlex, Microchip-HCS361, and Microchip-HCS362 have since
been ported. Every listed gap is now closed by an integrated implementation;
Cardin-S466 is closed by its documented 27.195 MHz hardware exception.

A name match is a coverage lead, not a waiver of module review. Before closing
each entry, inspect its KAT module for display variants, alternate wire layouts,
key-file fields, counter modes, and encoder behavior. This includes variants
that share a registered decoder, such as Nice One, Kia V0's vehicle types,
Scher-Khan responses, and JLR V2's encrypted form. KAT modules that upstream
explicitly leaves unregistered are outside the 172-entry target and are reviewed
separately for false-positive or algorithm evidence before any optional import.

No hardware exception is assigned during inventory. Each final exception needs
source-backed evidence about SI4463 modulation/timing support, capture or TX
architecture, required key material, or an algorithm that cannot be implemented
safely on the target.

## Outstanding registry decoders

### Automotive and alarm decoders

| KAT module | Registered name | Status |
|------------|-----------------|--------|
| `honda_v5` | Honda V5 | Ported: 135/168-bit CRC-gated RX ahead of Honda Static; exact 135-bit TX with regenerated CRC and exact 168-bit TX from both 64-bit words plus raw[16..21]; older tail-less 168-bit files remain receive-only |
| `subaru_v1` | Subaru V1 | Ported: Manchester RX, checksum, 20-bit next-counter/button TX, three native copies |
| `subaru_v2` | Subaru V2 | Ported: differential-Manchester RX, twin-sync gate, full 128-bit Key/Key_2 persistence, and exact replay derived from the decoder |
| `fiat_marelli` | MARELLI | Ported: saved-key Extra/TE loading and three-copy Manchester replay; intentionally no live decoder, matching KAT/FoxFW misframing evidence |
| `sheriff_cfm` | Sheriff CFM | Ported: validated KeeLoq RX/rolling TX for both models, ahead of generic KeeLoq; uses existing SD/backing key store |
| `mazda_siemens` | Mazda Siemens | Ported: pair-based RX, XOR/deinterleave/checksum recovery, next-counter/button TX, MazdaSiemens alias |
| `mitsubishi_v0` | Mitsubishi V0 | Ported: 96-bit RX/raw five-copy TX, 4-byte tail persistence, and 61-bit Kia V0 TX delegation |
| `porsche_cayenne` | Porsche Cayenne | Ported: PWM RX, full 16-bit counter recovery, four-frame VAG TX, Porsche AG/Counter compatibility |
| `bmw` | BMW | Ported: 128-bit Manchester RX, structural gates, button-only restamping, three-copy TX, Key_2 persistence |
| `mazda_v2` | Mazda V2 | Ported: strict normal/inverted AM/FM RX, table-driven next-counter/button TX, three-copy waveform, Hdr/Disp persistence; 160 oracle vectors |
| `mercedes_v0` | Mercedes V0 | Ported: 112-bit FM Manchester RX, command-only replay, Unlock follow-up, 48-bit tail persistence |
| `mercedes_v1` | Mercedes V1 | Ported: 122-bit FM Manchester RX, polarity/field/exact-length gates, button-only four-copy TX, Key_2 persistence |
| `opel_v1` | Opel V1 | Ported: sliding 93-bit Manchester RX, XTEA/tail validation, field and frame persistence, and exact replay derived from the decoder |
| `renault_v1_arf` | Renault V1 (ARF) | Ported: 82-bit AM/FM typed/Dynamic RX, two-burst Dynamic confirmation, exact ten-upload replay, Key2/Preamble/Recovered persistence; existing HiTag2 Renault V1 retained |
| `gm` | GM | Ported: rolling 112-bit PPM RX, both additive checks, exact raw replay, 6-byte tail persistence |
| `datsun_lada` | Datsun Lada | Ported: 88-bit FSK RX with XOR/learn gates, short-preamble Fiat suppression, next-counter/button TX with counter tails, Raw persistence |
| `vag_polo` | VAG Polo | Ported: 80-bit Polo/Atlas Manchester RX, sync/button gates, Hdr/ButtonRaw/Data persistence, and exact replay derived from the decoder |
| `chevrolet_v0` | Chevrolet V0 | Ported: skew-corrected whole-burst Manchester RX, preamble/tail/anti-preamble gates, seed persistence, and exact replay |
| `tesla_charge` | Tesla Charge | Ported: fixed 50-bit Manchester RX and five-copy TE-aware TX |
| `hyundai_kia_rio` | Hyundai/Kia RIO | Ported: 64-bit checksum-gated RX, three-copy TX, Serial/Btn rebuilding and persistence |
| `santa_fe` | SantaFe 13-16 | Ported: 80-bit CRC-gated AM/FM RX, three-copy TX, Rolling/Serial/Cnt/Btn rebuilding, Key_2 tail persistence |
| `hitag2_rke` | Hitag2 | Ported: adaptive 90–240 µs AM Manchester RX, Ks/Data persistence, two-capture UI Hell recovery, standard key-store records, and verified-key next-counter TX; counter-wrap TX requires a fresh capture |
| `nidec_rke` | Nidec RKE | Ported: FSK mark-width RX, 56–64-bit padding, sanity gates, security persistence, and exact replay derived from the decoder |
| `renault_v4` | Renault/xHorse V4 | Ported: custom 88–92-bit AM Manchester RX, XOR/button/pad gates, duplicate suppression, Data2/Data persistence, and exact replay derived from the decoder |
| `ducato_v0` | Fiat Ducato V0 | Ported: 71-bit Manchester RX, preamble/serial gates, CRC-status reporting, CRC/Hop/Data persistence, and exact replay derived from the decoder |
| `renault_v2` | Renault V2 | Ported: 82-bit Manchester-like RX, 0x71EA sync/length gates, Data2/Key_2 tail persistence, and exact replay derived from the decoder |
| `opel_v0` | Opel V0 | Ported: burst-width RX, 62–66-bit alignment and degenerate-frame gates, trailing-seed persistence, and exact replay with nominal reference timing |
| `honda_v6` | Honda V6 | Ported: matched-copy Miller RX, same-block TX, FoxFW variant-2 Key/DataHi packing and persistence |
| `honda_v4` | Honda V4 | Ported: 51-bit low-width PWM RX, inverse-byte gate, 48-bit early completion, field persistence, and exact replay derived from the decoder |
| `honda_v7` | Honda V7 | Ported: 88-bit LSB-first PWM RX, byte reversal and integrity gates, Mode/CRC/Tail/Data persistence, and exact replay derived from the decoder |
| `honda_v9` | Honda V9 | Ported: 134–136-bit burst Manchester AM/FM RX, serial/fingerprint and CRC gates, 17-byte Data/FoxFW metadata persistence, and exact replay with regenerated CRC |
| `honda_v2_v3` | HondaV2&V3 | Ported: runtime V2/V3 Manchester RX; exact V2 replay from packed fields and exact fixed/hopping V3 replay from the persisted 15-byte frame; older V3 files without Raw remain receive-only |
| `honda_v10` | Honda V10 | Ported: sliding 96-bit AM/FM Manchester RX, structural gates, Continental suppression, Flags/Status/Tail/Data persistence, and exact replay derived from the decoder |
| `mitsubishi_v1` | Mitsubishi V1 | Ported: generalized 96-bit AM/FM Manchester-like RX, four-copy same-frame TX, 42-bit HopHi/HopLo and Data persistence |
| `kia_mobis` | Kia Mobis | Ported: polarity-tolerant FSK Manchester RX, sync/counter/button recovery, Key_2 persistence, and exact replay derived from the decoder |
| `kia_denso` | Kia Denso | Ported: FSK Manchester RX, dual-copy/lead gates, 6-byte prefix persistence, and exact replay derived from the decoder |
| `kia_forte` | Kia Forte | Ported: FSK Manchester RX, framing/twin-copy timing gates, 3-byte prefix persistence, and exact replay derived from the decoder |
| `gm_rfa` | GM RFA | Ported: skew-corrected Manchester RX, lead/header gates, 3-byte prefix persistence, and exact replay derived from the decoder |
| `isuzu_rolling` | Isuzu Rolling | Ported: skew-corrected differential-Manchester RX, 105-cell/repeat gates, trailer persistence, and exact replay derived from the decoder |
| `isuzu_static` | Isuzu Static | Ported: Manchester RX, exact-frame/twin-copy gates, and exact replay derived from the decoder |
| `suzuki_ts002` | Suzuki TS002 | Ported: 72-bit AM RX, counter/ID/mask recovery, fixed-bit status, skew tolerance, four-copy next-counter/button TX and key persistence |
| `opel_rolling` | Opel Rolling | Ported: 60-bit press and 32-bit held AM RX, integrity/skew gates, next-counter/button three-copy TX, key persistence |
| `renault_one_button` | Renault 1-Button | Ported: Manchester RX, XOR/lead/header gates, Key_2 persistence, and exact replay derived from the decoder |
| `volvo_s40` | Volvo S40 | Ported: strict 64-bit AM RX, counter/sum parity transform, preamble/gap/ID gates, ordinary key persistence, and exact replay derived from the decoder |
| `lexus_ux` | Lexus UX | Ported: 256-bit differential-Manchester FSK burst RX, skew/polarity recovery, CRC-16 and structural gates, code/ID recovery, and exact four-copy replay with regenerated CRC |
| `psa_two_button` | PSA 2-Button | Ported: 76-bit skew-tolerant AM RX, built-in cipher table/checks, next-counter TX and raw replay fallback; no Flipper key format |
| `vw_1` | VW-1 | Ported: strict 60-bit LSB-first AM PWM RX, UID/LFSR recovery, next-state/button three-copy TX, ordinary key persistence |
| `ldv_v0` | LDV V0 | Ported: 128-bit AM Manchester RX, wide timing tolerance, fixed-field/button-copy gates, serial/counter/hop recovery, Key_2 persistence, and exact replay derived from the decoder |
| `lexus_v0` | Lexus V0 | Ported: 224-bit AM pulse/Manchester RX, serial recovery, complement verification across resets, complete 28-byte Raw persistence, and exact replay; older files without Raw remain receive-only |
| `mazda_v1` | Mazda V1 | Ported: 71-bit half-bit-toggle AM/FM RX, polarity/marker gates, Mazda V2 delegation, seven-bit Key_2 tail persistence, exact three-copy replay |
| `bmw_fzv` | BMW FZV | Ported: 64-bit differential-Manchester AM RX, sync/two-copy confirmation, duplicate suppression and ID recovery, ordinary key persistence, and exact four-copy replay |
| `nissan_v0` | Nissan V0 | Ported: 64-bit differential-Manchester AM RX, sync/marker gates and duplicate suppression; BMW FZV priority is pinned; exact replay derived from the decoder |
| `toyota_foxfw` | Toyota (FoxFW) | Ported: 67-bit Tundra NRZ and 66–68-bit Prius/Corolla PWM RX, variant/button/plausibility gates, post-callback restarts, Toyota/Tail key persistence, and exact B/C-variant replay derived from the decoders |
| `bmw_v2` | BMW V2 | Ported: 56-bit AM Manchester RX, header/trailer/degenerate-serial gates, trailing-bit alignment, Serial/Cnt/Hdr/Trl persistence, and exact replay derived from the decoder |
| `bmw_v3` | BMW/Mini V3 | Ported: AM/FM Manchester RX, XOR/type/release gates, flush, Serial/Btn/Cnt; verified owner-key counter recovery and four-copy next-code TX through Hitag2 Key/UID/Counter fields |
| `audi_v3` | Audi V3 | Ported: FoxFW/BCM2 AM/FM RX and key persistence; verified owner-key AES-MAC, counter + 3/button-selectable TX through Audi Key/Car/Key ID fields |
| `bmw_cas3` | BMW CAS3 | Ported: 64–128-bit PPM AM RX, bad-mark/space recovery, tail-aware sync, exact three-copy TX, Key/eight-byte Data persistence |

### Gate, home, and sensor decoders

| KAT module | Registered name | Status |
|------------|-----------------|--------|
| `urmet` | Urmet | Ported: RX/Raw-Gaps TX |
| `telcoma_edge` | Telcoma/Cardin EDGE | Ported: RX/TX |
| `cardin_s508` | Cardin S508 | Ported: validated 128-bit RX, Key/Data persistence, and exact replay derived from the decoder |
| `prastel` | Prastel | Ported: RX/next-counter TX |
| `freezer` | Freezer | Ported: RX/TX |
| `faac_tm` | Faac TM | Ported: RX/TX |
| `proteco` | Proteco | Ported: RX/TX |
| `belkorn` | BelKorn | Ported: RX/next-counter TX |
| `doorbell32` | Doorbell32 | Ported: RX/TX |
| `keyfinder2` | KeyFinder2 | Ported: RX/TX |
| `ht680` | HT680 | Ported: validated fixed-code RX and 41-symbol sync+data TX |
| `elero` | Elero | Ported: variable-length 13 µs FSK PCM RX, complete de-whitened 29–40-byte Raw persistence, and exact replay with regenerated whitening; older valid-width files without Raw remain receive-only |
| `somfy_iohc` | Somfy-IOHC | Ported: FSK UART 8N1 RX, complete 11–34-byte Raw persistence including AES-MAC, and exact replay with regenerated framing; older files without Raw remain receive-only |
| `rojaflex` | RojaFlex-Remote | Ported: remote/shutter/bridge/other RX and exact replay of CRC-valid 88-bit and Token-II-valid 72-bit frames from Key/Key_2 |
| `microchip_hcs362` | Microchip-HCS362 | Ported: PWM/MC RX, variant/status persistence, and verified-key next-counter TX with CRC regeneration |
| `microchip_hcs361` | Microchip-HCS361 | Ported: all six PWM/PIWM variants with variant/status persistence and verified-key next-counter TX with CRC regeneration |
| `cardin_s466` | Cardin-S466 | Hardware exception: KAT `cardin_s466.rs` specifies 27.195 MHz; SI4463 support starts at 300 MHz (`subghz_freq_presets.h`), so M1 cannot receive the real remote |

### rtl_433 receive-chain decoders

| KAT module | Registered name | Status |
|------------|-----------------|--------|
| `honda_kr5v2x1x` | Honda-KR5V2X1X | Ported: bounded 150–184-bit FSK zero-bit Manchester RX, EC0F62/length/CRC-8 gates, event/ID/counter recovery, seven-byte Key_2 persistence, Honda V5 priority, and exact replay derived from the decoder |
| `continental_kr5v2x` | Continental-KR5V2X | Ported: 112-bit FSK Manchester RX, checksum/sanity gates, Raw persistence, FoxFW Continental RKE key compatibility, and exact replay |
| `mic6sc2` | MIC6SC2-CarRemote | Ported: bounded 48–88-bit OOK zero-bit Manchester RX, 55 54/XOR gates, reflected button/sequence recovery, bit-length-aware 0–3-byte Key_2 persistence, repeated frames, and exact replay |
| `opel_mokka` | Opel-Mokka | Ported: exact 268-bit FSK zero-bit Manchester RX, zero-preamble/twin-ID/nonzero-ID gates, event recovery, first 82-bit packet plus 18-bit Key_2 persistence, and exact replay; independent off-air validation remains outstanding |
| `siemens_5wy72xx` | Siemens-5WY72XX | Ported: OOK zero-bit Manchester RX with bounded 136-bit prefix, ≥113-bit/6001-position/full-payload/XOR/degenerate gates, little-endian ID and button/sequence recovery, four-byte Key_2 persistence, and exact replay |
| `alps_fwb1u545` | Alps-FWB1U545 | Ported: exact 76-bit FSK zero-bit Manchester RX with separate-preamble handling, 55/button-copy/ID gates and timing tolerance; FoxFW Key/Data plus ten-byte Raw round trips and exact replay, with legacy no-Raw import retained |
| `code_alarm_frdpc2002` | CodeAlarm-FRDPC2002 | Ported: exact 60-bit OOK zero-bit Manchester RX, 100 µs tolerance and row-0 closure semantics, zero-prefix/non-degenerate data gates, folded 24-bit ID and button recovery, ordinary key persistence, and exact replay |
| `astrostart_2000` | Astrostart-2000 | Ported: exact 52-bit PPM RX with exclusive tolerance windows/row gates, inverse+ID checksum, button/ID recovery, 372.4 MHz preset and v4 migration; FoxFW alias keys and three-copy inverted-PWM TX |
| `chrysler_car_remote` | Chrysler-CarRemote | Ported: row-wise OOK PWM RX with 48/49-bit delimiter handling, inversion/reflection, checksum and multi-button gates, two-packet presses and gap recovery; ID/button persistence and exact sync/preamble/two-packet TX |
| `compustar_1wg3r` | Compustar-1WG3R | Ported: 35/36-bit row-wise OOK PWM RX, marker/ID/inverse and bit-39 gates, duplicate/secondary-batch handling, Scher-Khan suppression; FoxFW 36-bit keys preserve extra bit; three-copy mark-width TX |
| `audiovox_pro_oe3b` | Audiovox-PROOE3B | Ported: exact 25-bit OOK PWM RX with sync/row and inverted ID/button gates, recorded rtl_433 pulse coverage, packed flags, FoxFW alias keys, and three-copy sync+mark-width TX |

## Matched-module variant audit

| KAT module | M1 status | Remaining behavior |
|------------|-----------|--------------------|
| `nice_flor_s` | Complete | 52/72-bit RX/TX, Nice One CRC/tails, O-Code IC masks/counter permutation, and both file formats covered |
| `x10` | Complete | X10 and FireCracker RX plus exact constant-short-HIGH TX derived from the decoders |
| `jlr_v2` | Complete | Open-frame next-counter TX retained; locked/encrypted frames replay exactly from the persisted 18-byte payload and CRC |

## Completion audit

The port is complete only when every row above has an integrated M1 decoder and
applicable TX/persistence behavior, or a specific evidence-backed exception.
The same audit applies to variants inside otherwise-matched modules. Final
verification includes the affected waveform suites, the full host suite, a
firmware link with RAM/flash summaries, and synchronization of the README,
Sub-GHz and Flipper-import skills, fork tracker, and changelog fragments.
Synthetic encoder/decoder tests and production-adapter fixtures are not
independent off-air validation; real-remote recovery and RF transmission remain
unverified without the corresponding external hardware fixtures.
