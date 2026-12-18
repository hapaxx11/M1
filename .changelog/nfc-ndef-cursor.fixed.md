**NFC: NDEF parser bounds** — Reject oversized type and ID fields before advancing the
  input cursor, preventing malformed records from wrapping the cursor and reading unrelated
  message bytes.
