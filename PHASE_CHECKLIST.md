# Phase Checklist — Web updater asset bundle

## PR Metadata
- **PR Title**: Bundle SD-card assets for the web updater
- **PR Description**: Publish a compressed release ZIP with current SD-card databases, external apps, and upstream notices; add one verified Web Updater copy option with explicit all-or-none overwrite confirmation.

## Phases

### Phase 1 — Bundle publishing and release integration
- **Description**: Build a reproducible ZIP and manifest from the current asset sources, include it in releases, and cover packaging behavior.
- **Status**: ✅ Complete
- **Commit**: `Bundle SD-card assets in releases`

### Phase 2 — Unified web-updater installation
- **Description**: Replace individual database/app checkboxes with one option that installs all package contents safely.
- **Status**: ✅ Complete
- **Commit**: `Add unified SD-card asset copying`

### Phase 3 — Documentation and final verification
- **Description**: Update relevant docs and changelog, validate tests/build, and prepare the draft PR.
- **Status**: ✅ Complete
- **Commit**: `Document web updater asset bundle`
