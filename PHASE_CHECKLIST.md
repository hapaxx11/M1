# Phase Checklist — Sub-GHz automotive parity

## PR Metadata
- **PR Title**: Stabilize and extend automotive Sub-GHz protocols
- **PR Description**: Correct Ford V3 reception and automotive channel metadata, preserve complete captures, add the full Scher-Khan family and Ford FM24K profile, and enable validated Fiat V2 and HiTag2 keyed transmission and recovery paths.

## Phases

### Phase 1 — Ford V3 and receive metadata
- **Description**: Fix US/EU Ford V3 validation, add corroborated frequency/modulation/band coverage, preserve complete Ford V3 captures, and add regression tests.
- **Status**: ✅ Complete
- **Commit**: `Stabilize Ford V3 reception and automotive metadata`

### Phase 2 — Scher-Khan family
- **Description**: Add Magic Code/PRO receive support, validated 51/57-bit transmission, complete registry integrations, and waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add full Scher-Khan Magic Code support`

### Phase 3 — Ford FM24K profile
- **Description**: Generate an exact WDS FM24K profile for Ford V3, integrate all modem/save/config paths, and validate with focused HIL.
- **Status**: ✅ Complete
- **Commit**: `Add WDS Ford FM24K modem profile`

### Phase 4 — Fiat V2 reception and transmission
- **Description**: Preserve complete Fiat V2 captures, add real-world FCA/Maserati decode handling, and implement replay plus known-key forward transmission.
- **Status**: ✅ Complete
- **Commit**: `Add Fiat V2 capture and keyed TX support`

### Phase 5 — Imported HiTag2 keys and on-device recovery
- **Description**: Verify imported UID keys, enable keyed fresh-frame TX for Fiat V1 and Renault V1, and implement cancellable incremental on-device recovery.
- **Status**: ✅ Complete
- **Commit**: `Add HiTag2 key import and on-device recovery`

### Phase 6 — Documentation and final verification
- **Description**: Update protocol skills, fork research, changelog fragments and deferred-work records; run focused host tests, firmware build/RAM check and focused HIL; remove this checklist before PR creation.
- **Status**: 🔄 In progress
- **Commit**: `Document automotive protocol coverage and verification`

## Deferred work
- Ford V3 fresh-code TX remains deferred: no working reference encoder and its rolling code is not HiTag2. Raw replay remains available.
- No deferred WDS or key-recovery work remains in this branch. FM24K is implemented and on-device HiTag2 recovery is incremental and cancellable.
- Maserati fresh-frame TX remains deferred pending a validated hop layout for its longer checked frame. Complete checked-frame replay is implemented; no hop is invented.
