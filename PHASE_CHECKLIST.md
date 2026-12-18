# Phase Checklist — Remaining protocol contract audit

## PR Metadata
- **PR Title**: Fix remaining protocol decoder contracts
- **PR Description**: Audit and correct LF-RFID, NFC, IR, and other protocol implementations with synthetic waveform and malformed-input regression coverage.

## Phases

### Phase 1 — Inventory and baseline
- **Description**: Inventory implementations, references, existing tests, and coverage gaps.
- **Status**: ✅ Complete
- **Commit**: `Track remaining protocol audit phases`

### Phase 2 — LF-RFID contracts
- **Description**: Compare decoder/encoder contracts and fix failures with waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Fix LF-RFID waveform and framing contracts`

### Phase 3 — NFC contracts
- **Description**: Audit card/protocol parsers, integrity checks, and file round trips.
- **Status**: ✅ Complete
- **Commit**: `Fix NDEF input cursor bounds`

### Phase 4 — IR contracts
- **Description**: Audit IRMP integration and malformed-frame classification.
- **Status**: ✅ Complete
- **Commit**: `Cover IR protocol integrity classification`

### Phase 5 — Remaining protocols
- **Description**: Audit BLE, NTP, ESP-NOW RPC, BadUSB, Meshtastic, and file-format handlers.
- **Status**: ✅ Complete
- **Commit**: `Validate NTP calendar fields`

### Phase 6 — Validation and handoff
- **Description**: 285 C tests and 240 Python tests pass; firmware uses 87.59% RAM and
  97.72% flash. RFID and NFC audits pass after checkpoint resume; all IR destinations pass.
  The unrelated miscellaneous audit stops at USB-UART bridge RPC timeout.
- **Status**: ✅ Complete
- **Commit**: `Record protocol audit validation`
