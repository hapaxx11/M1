# Phase Checklist — Complete pager transmission and history

## PR Metadata
- **PR**: #850, `Add WDS pager and automotive Sub-GHz parity` (existing draft)
- **PR Description**: Complete the pager app with WDS-generated FLEX4 3200/6400 transmission, address/kind filtering, bounded persistent history, and optional FLEX clock synchronization. Validate host encode/decode round trips and authorized single-device FLEX4 RF loopback without claiming independent off-air reception.

## Phases

### Phase 1 — FLEX4 WDS profiles and four-level TX
- **Description**: Generate direct synchronous 4FSK TX profiles, add rate-aware FLEX4 symbol encoding, implement bounded synchronous timer/DMA transmission with complete cleanup, and add host receiver round trips for 3200/6400.
- **Status**: ✅ Complete
- **Commit**: `Add FLEX4 synchronous pager transmission`

### Phase 2 — Pager filtering and persistent history
- **Description**: Add exact-address and message-kind display filters plus bounded, atomic SD history load/save with malformed-input and round-trip tests.
- **Status**: 🔄 In progress
- **Commit**: `Add pager display filters and persistent history`

### Phase 3 — Optional FLEX time synchronization
- **Description**: Extract valid FLEX clock metadata and add opt-in partial/full RTC synchronization with pure time-conversion tests and safe defaults.
- **Status**: 🔲 Not started
- **Commit**: `Add optional FLEX clock synchronization`

### Phase 4 — Focused validation and documentation
- **Description**: Add opt-in FLEX4 loopback HIL and menu coverage, update pager/Sub-GHz documentation and changelog fragments, run affected host tests and firmware build, and execute only new or directly affected hardware cases.
- **Status**: 🔲 Not started
- **Commit**: `Validate and document complete pager support`

### Phase 5 — Finalize existing draft PR
- **Description**: Remove this checklist, push the existing PR head branch, update the PR summary/validation/remaining-work sections, and address any new review feedback.
- **Status**: 🔲 Not started
- **Commit**: `Remove phase checklist before PR update`
