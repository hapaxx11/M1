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
- **Status**: 🔄 In progress
- **Commit**: `Cover custom remote label animation in HIL`

### Phase 3 — Build and on-device validation
- **Description**: Run full host suites, build/flash firmware, run ESP32 OTA and affected recursive UX audits, update screenshots and PR results, then remove this checklist.
- **Status**: 🔲 Not started
- **Commit**: `Remove phase checklist before PR update`
