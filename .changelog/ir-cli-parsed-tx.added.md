**Infrared: Momentum-compatible parsed CLI TX** — added `ir tx <protocol> <address> <command>` with strict named-protocol and hexadecimal-argument validation, plus focused `ir-cli-tx` on-device coverage.

**Infrared: bounded CLI TX cleanup** — the new command and legacy `mtest 40` now share a three-second bounded TX path that handles cancellation, releases encoder buffers once, and always deinitializes the timers.
