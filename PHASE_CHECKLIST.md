# Phase Checklist — WiFi time sync and startup reconnect

## PR Metadata
- **PR Title**: Fix WiFi time sync and startup reconnect
- **PR Description**: Restore RTC synchronization after native ESP32 WiFi joins and ensure the saved primary network reconnects under the foreground ESP32 lease at startup.

## Phases

### Phase 1 — Correct native WiFi connection lifecycle
- **Description**: Mark successful native RPC joins as connected before optional NTP sync, run startup reconnect under the ESP32 foreground lease, and cover both paths with host regression tests.
- **Status**: ✅ Complete
- **Commit**: _Pending — local signing environment rejected the commit._
