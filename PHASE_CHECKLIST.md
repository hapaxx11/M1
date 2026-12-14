# Phase Checklist — Web updater asset bundle

## PR Metadata
- **PR Title**: Bundle SD-card assets for the web updater
- **PR Description**: Publish a single release ZIP containing the latest SD-card databases, apps, and source notices, and replace the web updater's individual asset options with one verified install action.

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
- **Status**: 🔄 In progress
- **Commit**: _(pending)_
