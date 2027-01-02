# Phase Checklist — MIDI Player Review Fixes

## PR Metadata
- **PR Title**: Add MIDI playback to Music Player
- **PR Description**: Extend the external Music Player with safe multi-track SMF playback, transport controls, bounded memory, reliable cleanup, and host-tested parsing/timing logic alongside existing FMF support.

## Phases

### Phase 1 — Parser correctness
- **Description**: Preserve equal-tick source order, clear running status after meta/SysEx, require End of Track, and repair tempo validation tests.
- **Status**: ✅ Complete
- **Commit**: `Fix MIDI event ordering and track validation`

### Phase 2 — Playback correctness and memory
- **Description**: Reduce peak allocation, correct pitch/channel voice tracking, and schedule against the monotonic clock.
- **Status**: 🔄 In progress
- **Commit**: `Fix MIDI playback timing and memory use`

### Phase 3 — Forced-exit cleanup
- **Description**: Add an external-app cleanup callback for app-owned audio and allocated resources and cover forced exit.
- **Status**: 🔲 Not started
- **Commit**: `Clean up external app resources on forced exit`

### Phase 4 — HIL safety
- **Description**: Use exclusive fixture creation, robust cleanup, and verified app/file selection without depending on hidden entries.
- **Status**: 🔲 Not started
- **Commit**: `Harden MIDI HIL fixture handling`

### Phase 5 — Verification and PR update
- **Description**: Run focused and complete host tests, rebuild firmware/apps, inspect RAM and symbols, and push the review fixes to PR #884.
- **Status**: 🔲 Not started
- **Commit**: `Update MIDI review validation`
