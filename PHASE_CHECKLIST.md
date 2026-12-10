# Phase Checklist — Direct USB Web Updater

## PR Metadata
- **PR Title**: Fix web updater with same-origin firmware downloads
- **PR Description**: Repair updater startup and publish release images alongside the GitHub Pages site, eliminating third-party CORS proxies while retaining direct Web Serial flashing on desktop and Android.

## Phases

### Phase 1 — Same-origin release publishing and updater repair
- **Description**: Add a tested release-manifest publisher, deploy firmware with Pages, remove browser CORS proxy fallbacks, fix updater startup, and verify release image integrity.
- **Status**: ✅ Complete
- **Commit**: `Fix web updater firmware downloads`

### Phase 2 — Documentation and validation
- **Description**: Update user/developer documentation and changelog fragment; run host tests, JavaScript tests, a local publishing rehearsal, and desktop/mobile browser checks.
- **Status**: 🔄 In progress
- **Commit**: `Document and validate web updater`
