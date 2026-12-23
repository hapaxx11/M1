# Phase Checklist — PR 869 review integration fixes

## PR Metadata
- **PR Title**: Port KAT protocol coverage and external apps to M1
- **PR Description**: Address live Sub-GHz save/replay integration, legacy external-app compatibility, picker controls, and HIL/documentation findings from review.

## Phases

### Phase 1 — Sub-GHz integration fixes
- **Description**: Fix the real replay parser, live raw-frame forwarding, and LDV/PSA auxiliary persistence with end-to-end tests.
- **Status**: ✅ Complete
- **Commit**: `Fix Sub-GHz capture and replay integration`

### Phase 2 — External-app fixes
- **Description**: Restore root-installed legacy apps and correct shared picker LEFT/RIGHT labeling with regression coverage.
- **Status**: ✅ Complete
- **Commit**: `Restore legacy apps and picker navigation`

### Phase 3 — Coverage, documentation, and validation
- **Description**: Extend HIL for legacy apps and in-app Meshtastic RPC, correct documentation, run full validation, and remove this checklist before the final push.
- **Status**: 🔲 Not started
- **Commit**: _(pending)_

### Phase 4 — GPIO apps and CAN extraction
- **Description**: Move Meshtastic to GPIO and convert CAN Bus into an external GPIO app while removing the built-in implementation.
- **Status**: ✅ Complete
- **Commit**: `Move CAN and Meshtastic to GPIO apps`
