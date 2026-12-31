# Phase Checklist — Address PR #882 review

## PR Metadata
- **PR Title**: Fix OTA catalogs and improve menu readability
- **PR Description**: Address Medium descender bounds and custom-remote slot-action animation, extend visual HIL coverage, and record ESP32 OTA plus recursive UX validation.

## Phases

### Phase 1 — Review correctness fixes
- **Description**: Restore the Medium font's vertical bounds, retain Large optical alignment, add the custom-remote bounded-wait/redraw path, and prove both with regression tests.
- **Status**: ✅ Complete
- **Commit**: `Fix review font bounds and slot scrolling`

### Phase 2 — Custom-remote visual coverage
- **Description**: Extend misc-menu-audit through template and slot-action selection with Medium animation and glyph-bound checks; add Python regression tests and documentation.
- **Status**: ✅ Complete
- **Commit**: `Cover custom remote label animation in HIL`

### Phase 3 — Build and on-device validation
- **Description**: Run full host suites, build/flash firmware, run ESP32 OTA and affected recursive UX audits, update screenshots and PR results, then remove this checklist.
- **Status**: 🔄 In progress
- **Commit**: `Remove phase checklist before PR update`

### Phase 4 — HIL failure fixes
- **Description**: Diagnose and fix WiFi capture preconditions, Saved Networks navigation, Settings reboot recovery, Sub-GHz Protocol Filter, and any further defects with regression coverage.
- **Status**: ✅ Complete
- **Commit**: `Fix recursive HIL failures`

### Phase 5 — Stock-installation HEX failure
- **Description**: Generate DFU HEX from the CRC-enabled image, clarify the stock binary-update path, add focused artifact coverage, and update the same PR.
- **Status**: ✅ Complete
- **Commit**: `Fix first-install HEX metadata and stock update guidance`
