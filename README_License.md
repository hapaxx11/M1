# Firmware Project

This repository contains firmware developed by Monstatek.

---

## Open Source License Notice

This project includes portions of code derived from third-party open source software.
The applicable components, licenses, and original sources are listed below.

---

## 1. LF RFID Implementation (GPLv3)

The LF RFID decoding and T5577 tag handling modules include structures and architectural
concepts developed with reference to the Flipper Zero firmware project.

### Related Files

- lfrfid_protocol.c / lfrfid_protocol.h
- lfrfid_protocol_em4100.c / lfrfid_protocol_em4100.h
- lfrfid_protocol_h10301.c / lfrfid_protocol_h10301.h
- t5577.c / t5577.h

### Original Project

https://github.com/flipperdevices/flipperzero-firmware

Copyright (C) Flipper Devices Inc.

### License

GNU General Public License v3.0 (GPLv3)

### Modifications

Hardware adaptation, platform integration, and functional implementation were independently
developed by Monstatek.

In accordance with GPLv3 requirements, the complete corresponding source code for the derived
portions is provided in this repository.

---

## 2. BQ25896 Charger Driver (LGPL-3.0)

This project includes a battery charger driver developed with reference to the mbed-BQ25896 project.

### Related Files

- m1_bq25896.c / m1_bq25896.h

### Reference Project

https://github.com/VRaktion/mbed-BQ25896

### License

GNU Lesser General Public License v3.0 (LGPL-3.0)

### Modifications

Hardware adaptation and integration were performed by Monstatek.

Source code for the LGPL-covered portions is available in this repository.

---

## 3. BQ27421 Fuel Gauge Driver (LGPL-3.0)

This project includes a fuel gauge driver based on the lib-BQ27421 project.

### Related Files

- m1_bq27421.c / m1_bq27421.h

### Original Project

https://github.com/svcguy/lib-BQ27421

### License

GNU Lesser General Public License v3.0 (LGPL-3.0)

### Modifications

Hardware adaptation and integration were performed by Monstatek.

Source code for the LGPL-covered portions is available in this repository.

---

## 4. OpenLogos / LogOSMaTrans Derived Component (GPL)

This project includes components derived from OpenLogos / LogOSMaTrans.

### Related Files

- privateprofilestring.c / privateprofilestring.h

### License

GNU General Public License (GPL)

---

## 5. LP5814 RGB LED Driver (MIT)

The LP5814 RGB LED driver implementation was partially developed with reference to the
LP5562 RGB LED driver library.

### Related Files

- m1_lp5814.c / m1_lp5814.h

### Reference Project

https://github.com/rickkas7/LP5562-RK

### License

MIT License

### Modifications

The implementation was adapted and modified for LP5814 hardware and system integration by Monstatek.

---

## 6. NFC Driver (STMicroelectronics Library)

This project includes NFC-related components implemented using
STMicroelectronics software libraries.

### Related Files

- nfc driver and interface modules

### Original Provider

STMicroelectronics

### License

STMicroelectronics Software License Agreement (SLA0048 or equivalent
permissive license provided with STM32 firmware packages).

### Modifications

Integration and platform adaptation for the target hardware were
performed by Monstatek.

The ST-provided library components remain under their original license terms.

---

## 7. Amiibo Master-Key Re-Signing (MIT / Public Domain)

This project includes third-party components used to re-sign NTAG215 Amiibo
figure dumps against a user-supplied `key_retail.bin`, so dumps whose HMACs
don't match their UID still validate on a real console.

### Related Files

- NFC/amiibo/nfc3d/amiibo.c, .h — Amiibo pack/unpack and key-derivation glue
- NFC/amiibo/drbg.c, nfc3d/drbg.h — deterministic random bit generator
- NFC/amiibo/keygen.c, nfc3d/keygen.h — derived-key generation
- NFC/amiibo/util.h
- NFC/amiibo/sha256.c / sha256.h
- NFC/amiibo/tiny_aes.c / tiny_aes.h
- NFC/amiibo/mbedtls_shim.c, mbedtls/aes.h, mbedtls/md.h — original glue
  implementing the small mbedTLS-compatible subset used by the files above
- NFC/amiibo/portable_endian.h — original glue
- NFC/amiibo/m1_amiibo.c / m1_amiibo.h — original glue

### Original Projects

- https://github.com/socram8888/amiibo_dump (nfc3d amiibo/drbg/keygen, util.h) —
  (c) 2015-2017 Marcos Del Sol Vives, (c) 2016 javiMaD
- https://github.com/kokke/tiny-AES-c (tiny_aes.c / tiny_aes.h)
- Brad Conte's public-domain SHA-256 implementation (sha256.c / sha256.h)

### License

- nfc3d/{amiibo,drbg,keygen}.c/h and util.h: MIT License
- tiny_aes.c/h and sha256.c/h: Public Domain

### Modifications

`mbedtls_shim.c`, `mbedtls/aes.h`, `mbedtls/md.h`, `portable_endian.h` and
`m1_amiibo.c/h` are original glue code written to bridge the vendored,
byte-for-byte unmodified upstream sources above to the M1's FatFs storage and
NTAG215 emulation path, without requiring a full mbedTLS dependency.

### Notes

Re-signing requires the user to place their own legally-obtained
`key_retail.bin` on the SD card; no proprietary Nintendo key material is
included in or distributed with this repository.

---

## 8. FLEX Pager Decoder (GPLv3-or-later)

The FLEX receiver is adapted from Geofferey's Flipper Pager and the multimon-ng
FLEX decoder. The M1 implementation uses bounded protocol state and an
SI4463-specific scene/radio integration.

### Related Files

- Sub_Ghz/flex_receiver.c / flex_receiver.h

### Original Projects

- https://github.com/Geofferey/Flipper-Momentum-Apps/tree/flex/pocsag_pager
- https://github.com/EliasOenal/multimon-ng

multimon-ng framing and page parsing: Copyright 2004, 2006, 2010 Free Software
Foundation, Inc. and contributors.

### License

GNU General Public License v3.0 or later (GPLv3-or-later)

### Modifications

Flipper/Furi dependencies and the CC1101 sampler were replaced with bounded M1
protocol state, host-testable callbacks, shared POCSAG/FLEX history, and the
SI4463 receive lifecycle. FLEX4 reception uses WDS-generated synchronous modem
profiles and an ISR-fed dibit ring. POCSAG and FLEX 1600/2 transmission uses
bounded host-tested encoders and the existing binary async DMA path with an
explicit review/confirmation step. FLEX4 transmission, display filters,
persistent SD history, and FLEX time synchronization are not included.

---

## 9. Evil-M5Project Derived Radio Tools (MIT)

The native WPS-PIN parser, CSI filtering/calibration pipeline, Find My payload
layout, ARP/TCP scanning behavior, and PMKID KDE parsing were adapted from
Evil-M5Project.

### Original Project

https://github.com/7h30th3r0n3/Evil-M5Project

Copyright (c) 2023 7h30th3r0n3

### Related Files

- `m1_csrc/ble_findmy.c`
- `m1_csrc/wifi_pmkid_capture.c`
- `m1_csrc/m1_wifi_scene_radio.c`
- `m1_csrc/m1_wifi.c`

The corresponding ESP32 implementations live in the `m1-esp32-brain` repository
under `components/radio_tools/`, `components/net_scan/`, and
`components/wifi_attack/wifi_pmkid.c`.

### License

MIT License

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

---

## 10. PicoPass / iCLASS Cipher (GPLv3)

The PicoPass key-diversification, authentication-MAC, and loclass offline-recovery
implementations are adapted from the maintained Flipper PicoPass application and
the Proxmark3 loclass code.

### Related Files

- `NFC/NFC_drv/legacy/picopass/picopass_cipher.c`
- `NFC/NFC_drv/legacy/picopass/picopass_cipher.h`
- `NFC/NFC_drv/legacy/picopass/picopass_des.c` — FIPS-46-3 DES from PolarSSL
- `NFC/NFC_drv/legacy/picopass/picopass_des.h`
- `NFC/NFC_drv/legacy/picopass/picopass_loclass.c`
- `NFC/NFC_drv/legacy/picopass/picopass_loclass.h`

### Original Projects

- https://github.com/bettse/picopass
- https://github.com/RfidResearchGroup/proxmark3
- https://github.com/holiman/loclass

Copyright (C) 2014 Martin Holst Swende and the Proxmark3 contributors.
DES: Copyright (C) 2006-2014 Brainspark B.V. (PolarSSL).

### License

GNU General Public License v3.0 (GPLv3)

### Modifications

The mbedTLS and Furi dependencies were replaced with a small local DES
implementation, bounded stack state, and the existing M1 PicoPass API. Loclass
recovery uses caller-owned incremental state, bounded capture records, and
all-record key verification without pthread or client-file dependencies.

---

## 11. Automotive Sub-GHz protocol codecs (GPLv3)

The Scher-Khan Magic Code and Magicar PRO decoder/encoder and the Fiat V2
decoder/encoder are independently implemented from protocol behavior and
validation notes in ProtoPirate, Flipper-ARF, KAT, and doctor-firmware.

### Related Files

- Sub_Ghz/protocols/m1_scher_khan_magic_code_decode.c
- Sub_Ghz/protocols/m1_fiat_v2_decode.c
- Sub_Ghz/subghz_scher_khan.c / subghz_scher_khan.h
- Sub_Ghz/subghz_fiat_v2.c / subghz_fiat_v2.h

### Reference Projects

- https://github.com/RocketGod-git/ProtoPirate
- https://github.com/D4C1-Labs/Flipper-ARF
- https://github.com/KaraZajac/KAT
- https://github.com/D4C1-Labs/doctor-firmware

### License

GNU General Public License v3.0 (GPLv3)

### Modifications

M1 registry, capture, filtering, and TIM1/DMA transmit integration are local.
The 51-bit serial mask and inverted-button handling follow KAT's documented
corrections rather than copying the older Flipper-ARF behavior.

---

## 12. HiTag2 Hell recovery kernel (GPLv3)

The 32-lane bitsliced recovery kernel in `Sub_Ghz/hitag2hell_kernel.inc` and
`Sub_Ghz/hitag2hell_f.inc` comes from qDoctor and the factoritbv Hitag2 Hell
implementation referenced by the WOOT 2018 paper. `subghz_hitag2_hell.c` adapts
qDoctor's cipher, candidate generation, state recovery, and verification into a
streaming, cancellable search that does not allocate candidate or match arrays.

### Reference Projects

- https://github.com/thedoctorz/qDoctor
- https://github.com/factoritbv/hitag2hell
- https://github.com/KaraZajac/KAT

### License

GNU General Public License v3.0 (GPLv3)

### Modifications

The M1 driver verifies candidates immediately against a second capture, supports
four Fiat V2 IV interpretations, reports progress through the existing worker
lifecycle, and stores verified keys in Flipper/doctor-firmware format.

---

## 13. KAT-derived protocol codecs (BSD-3-Clause)

The KAT-derived protocol codecs are local C adaptations of KAT's protocol
behavior and validation suites. M1 registry, capture, and TIM1/DMA transmit
integration are local.

### Related Files

- `Sub_Ghz/subghz_ppa.c` / `subghz_ppa.h`
- `Sub_Ghz/subghz_jlr_v2.c` / `subghz_jlr_v2.h`
- `Sub_Ghz/subghz_chamberlain_code.c` / `subghz_chamberlain_code.h`
- `Sub_Ghz/subghz_rogue_fixed.c` / `subghz_rogue_fixed.h`
- `Sub_Ghz/subghz_home_fixed.c` / `subghz_home_fixed.h`
- `Sub_Ghz/subghz_prastel.c` / `subghz_prastel.h`
- `Sub_Ghz/subghz_edge_s508.c` / `subghz_edge_s508.h`
- `Sub_Ghz/subghz_belkorn.c` / `subghz_belkorn.h`
- `Sub_Ghz/subghz_urmet.c` / `subghz_urmet.h`
- `Sub_Ghz/subghz_elero.c` / `subghz_elero.h`
- `Sub_Ghz/subghz_somfy_iohc.c` / `subghz_somfy_iohc.h`
- `Sub_Ghz/subghz_rojaflex.c` / `subghz_rojaflex.h`
- `Sub_Ghz/subghz_hcs.c` / `subghz_hcs.h`
- `Sub_Ghz/subghz_nice_variants.c` / `subghz_nice_variants.h`
- Their registry adapters under `Sub_Ghz/protocols/` and tests under `tests/`

### Reference Project

- https://github.com/KaraZajac/KAT

### License

BSD 3-Clause License

Copyright (c) 2026, .kara

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.
3. Neither the name of the copyright holder nor the names of its contributors
   may be used to endorse or promote products derived from this software without
   specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

---

## 14. MIFARE Ultralight C public dictionary (GPLv3)

The release SD-card asset archive includes public Ultralight C research/default
keys from Momentum Firmware.

### Related Files

- `NFC/assets/mf_ultralight_c_dict.nfc`
- `NFC/assets/SOURCES.md`

### Original Project

https://github.com/Next-Flip/Momentum-Firmware

Source commit: `d3f89dfe2ef6b01839201598e9be1590cba80322`.

### License

GNU General Public License v3.0 (GPLv3). The source dictionary and provenance
are included in this repository and the release asset archive.

---

## License Copies

Copies of applicable open source licenses are provided in the `LICENSES/` directory:

- GPL-3.0
- LGPL-3.0
- MIT

---

## License Scope Clarification

The LF RFID module (decoder and T5577-related implementation), OpenLogos-derived
component, FLEX receiver, PicoPass cipher, and loclass recovery contain portions covered under GPL licenses.

The BQ25896 and BQ27421 drivers are licensed under LGPL-3.0 and apply only to their respective
driver implementations.

The LP5814 driver is based in part on an MIT-licensed reference project and applies only to the
LP5814 driver implementation.

The Amiibo master-key re-signing feature includes MIT-licensed and public-domain third-party
components and applies only to the files listed in that section.

Other firmware components not covered by the third-party notices in this document were
independently developed.

---

## Source Code Availability

In accordance with applicable open source license requirements, complete corresponding source code
for GPL and LGPL covered portions is available within this repository.

---

## Contact

For questions regarding open source software usage:

Monstatek  

