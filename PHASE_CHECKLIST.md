# Phase Checklist — Background WiFi Boot Connect

## PR Metadata
- **PR Title**: Run WiFi boot auto-connect in the background
- **PR Description**: Start the configured primary WiFi connection without blocking the main menu. Show a temporary hourglass indicator, then the WiFi icon on success or no icon on failure; add a large static hourglass to WiFi progress screens.

## Phases

### Phase 1 — Background connection and menu indicator
- **Description**: Move boot auto-connect into a background task, report state changes to the menu, add hourglass progress rendering, and update tests and documentation.
- **Status**: ✅ Complete
- **Commit**: `Run WiFi boot auto-connect in background`
