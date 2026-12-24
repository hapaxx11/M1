# Phase Checklist — Release flash recovery

## PR Metadata
- **PR Title**: Recover release flash headroom
- **PR Description**: Reduce firmware FLASH usage enough for keyed release builds without changing compiler/tooling behavior or dropping verified functionality.

## Phases

### Phase 1 — Baseline and largest consumers
- **Description**: Build merged main and inspect map/symbols for duplicated code and compressible data.
- **Status**: ✅ Complete
- **Commit**: `Measure release flash baseline`

### Phase 2 — FLASH reductions
- **Description**: Compress ESP32 ROM-stub payloads with a bounded decoder, temporary heap allocation, host regression tests, and an on-device known-answer HIL case.
- **Status**: ✅ Complete
- **Commit**: `Compress ESP32 stub payloads to recover flash`

### Phase 3 — Verification and draft PR
- **Description**: Run host tests, measure RAM/FLASH, validate affected hardware behavior, and prepare the PR.
- **Status**: 🔄 In progress
- **Commit**: _(pending)_
