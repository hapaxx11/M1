# Phase Checklist — Sub-GHz automotive parity

## PR Metadata
- **PR Title**: Stabilize and extend automotive Sub-GHz protocols
- **PR Description**: Correct Ford V3 reception and automotive channel metadata, preserve complete captures, add the full Scher-Khan family, and enable validated Fiat V2 and HiTag2 keyed transmission paths.

## Phases

### Phase 1 — Ford V3 and receive metadata
- **Description**: Fix US/EU Ford V3 validation, add corroborated frequency/modulation/band coverage, preserve complete Ford V3 captures, and add regression tests.
- **Status**: ✅ Complete
- **Commit**: `Stabilize Ford V3 reception and automotive metadata`

### Phase 2 — Scher-Khan family
- **Description**: Add Magic Code/PRO receive support, validated 51/57-bit transmission, complete registry integrations, and waveform tests.
- **Status**: 🔲 Not started
- **Commit**: `Add full Scher-Khan Magic Code support`

### Phase 3 — Fiat V2 reception and transmission
- **Description**: Preserve complete Fiat V2 captures, add real-world FCA/Maserati decode handling, and implement replay plus known-key forward transmission.
- **Status**: 🔲 Not started
- **Commit**: `Add Fiat V2 capture and keyed TX support`

### Phase 4 — Imported HiTag2 keys
- **Description**: Verify imported UID keys and enable keyed fresh-frame TX for Fiat V1 and Renault V1, sharing Fiat V2 key handling where applicable.
- **Status**: 🔲 Not started
- **Commit**: `Support imported HiTag2 keys for automotive TX`

### Phase 5 — Documentation and final verification
- **Description**: Update protocol skills, fork research, changelog fragments and deferred-work records; run focused host tests, firmware build/RAM check and focused HIL; remove this checklist before PR creation.
- **Status**: 🔲 Not started
- **Commit**: `Document automotive protocol coverage and verification`

## Deferred work
- Ford V3 fresh-code TX remains deferred: no working reference encoder and its rolling code is not HiTag2.
- HiTag2 Hell key recovery remains off-device: the public two-capture attack is desktop/GPU-scale, not suitable for the STM32.
- A Ford V3 FM24K WDS profile is conditional on capture-based evidence that existing FM476 reception is insufficient; do not invent a profile solely from the documented deviation.
