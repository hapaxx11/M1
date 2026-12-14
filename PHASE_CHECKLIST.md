# Phase Checklist — Web Updater SD Data Installer

## PR Metadata
- **PR Title**: Add optional SD data installs to the Web Updater
- **PR Description**: Add opt-in installation of repository-provided IR and Sub-GHz data plus the release-matched Meshtastic app through the existing M1 RPC file API. Preserve firmware-only updates and allow selected data installs without flashing firmware.

## Phases

### Phase 1 — Publishing installable data
- **Description**: Generate integrity-checked IR and Sub-GHz data bundles for Pages and publish release-matched Meshtastic app assets in the firmware manifest.
- **Status**: ✅ Complete
- **Commit**: `Publish Web Updater content assets`

### Phase 2 — Web Updater install flow
- **Description**: Add optional data checkboxes, safe bundle validation, progress reporting, and RPC file writes that run before any firmware reboot.
- **Status**: ✅ Complete
- **Commit**: `Add Web Updater data install flow`

### Phase 3 — Documentation and verification
- **Description**: Document package contents and overwrite behavior, add a changelog fragment, run focused publisher and Web Updater tests, and update the draft PR.
- **Status**: ✅ Complete
- **Commit**: `Document Web Updater content install options`
