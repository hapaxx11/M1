# Phase Checklist — PR 873 review fixes

## PR Metadata
- **PR Title**: Recover flash headroom for keyed releases
- **PR Description**: Preserve compressed ESP32 stub payloads with complete regeneration checks and real on-device upload coverage.

## Phases

### Phase 1 — Review fixes
- **Description**: Reject skipped segment pairs and add a non-writing stub upload/flash-size HIL case.
- **Status**: ✅ Complete
- **Commit**: `Address ESP32 stub regeneration and upload review`

### Phase 2 — Verify and update PR
- **Description**: Run focused and full tests, rebuild firmware, reply to both review threads, and remove this checklist.
- **Status**: 🔄 In progress
- **Commit**: _(pending)_
