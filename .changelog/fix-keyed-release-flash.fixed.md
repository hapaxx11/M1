**Release build:** Restored keyed firmware releases by retaining only the ESP32-C6
  flasher-stub payloads used by M1, reclaiming about 56 KiB of STM32 flash. Release
  and PR builds now use the same ARM toolchain, and PR CI exercises synthetic
  release-shaped key data so flash regressions are caught before merge.
