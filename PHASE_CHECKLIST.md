# Phase Checklist — Safe Web Updater asset installation

## PR Metadata
- **PR Title**: Prevent Web Updater overwrites of hidden SD-card files
- **PR Description**: Add a firmware RPC listing mode that includes hidden and system files. Require compatible firmware before installing assets and cover the behavior with host-side regression tests.

## Phases

### Phase 1 — Firmware RPC support
- **Description**: Add a distinct file-list RPC operation that includes hidden/system files, with host-side policy tests.
- **Status**: ✅ Complete
- **Commit**: `Add hidden-aware file listing RPC`

### Phase 2 — Updater integration
- **Description**: Use the new RPC, fail safely with an update-first message on older firmware, and test preservation and compatibility handling.
- **Status**: ✅ Complete
- **Commit**: `Require safe file listings for asset installs`

### Phase 3 — Compatibility preflight
- **Description**: Check firmware support before creating asset directories or issuing file writes.
- **Status**: ✅ Complete
- **Commit**: `Preflight safe listing support before installation`

### Phase 4 — Final validation
- **Description**: Run relevant tests, verify the changelog fragment, and remove this temporary checklist.
- **Status**: 🔲 Not started
- **Commit**: _(pending)_
