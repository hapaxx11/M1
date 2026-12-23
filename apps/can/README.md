# CAN Bus external app

Install `can_bus.m1app` under `apps/GPIO/` on the SD card and launch it from
Apps → GPIO. The app provides the existing sniffer, frame sender, and Saved
placeholder screens without a built-in GPIO/CAN menu.

The app uses FDCAN1 on J7 (X10), PD0 (RX) and PD1 (TX), at 125 kbit/s,
250 kbit/s, 500 kbit/s, or 1 Mbit/s. An external 3.3 V CAN transceiver is
required; see `HARDWARE.md` in the firmware repository for wiring. Classic CAN
with standard 11-bit identifiers is supported.

The firmware exports the existing FDCAN HAL entry points and `hfdcan1`; no
second CAN driver is linked into the app. Build with the normal firmware CMake
build, which also includes the app in `m1-assets.zip`.
