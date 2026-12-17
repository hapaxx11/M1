**Sub-GHz: protocol decoding and replay** — Repair reference framing, timing, polarity,
  integrity checks, field extraction, and auxiliary-payload handling across custom weather,
  alarm, gate, pager, and automotive decoders. Add full synthetic waveform regressions for
  previously uncovered decoders. Fix KeeLoq-family replay field reversal, PWM framing, and
  plaintext button synchronization; align Star Line TX and CAME Atomo creation metadata.
  Preserve weather/TPMS hopping, ignore filtering, and receiver state across retunes.
