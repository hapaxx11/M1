**Sub-GHz: protocol decoding and replay** — Repair reference framing, timing, polarity,
  integrity checks, field extraction, and auxiliary-payload handling across custom weather,
  alarm, gate, pager, and automotive decoders. Add full synthetic waveform regressions for
  previously uncovered decoders. Fix KeeLoq-family wire-key creation/editing, serial extraction,
  and counter increments; validate Oregon measurements and preserve multi-word captures from
  live and offline saves. Preserve weather/TPMS hopping, ignore filtering, and receiver state
  across retunes.
