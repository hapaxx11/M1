# Phase Checklist — KAT protocol parity

## PR Metadata
- **PR Title**: Add KAT-derived PPA, JLR V2, and Chamberlain tri-state codecs
- **PR Description**: Adapt KAT's capture-validated PPA and JLR V2 protocols and its Chamberlain tri-state extension to the M1 registry, with host-tested decode/encode paths and no changes to existing protocol ordering.

## Phases

### Phase 1 — PPA protocol
- **Description**: Add the stateful 28/56-bit PPA receiver, static/next-counter TX encoder, registry integration, and host waveform tests.
- **Status**: ✅ Complete
- **Commit**: `Add PPA static and rolling-code support`

### Phase 2 — JLR V2 protocol
- **Description**: Add open/encrypted 144-bit JLR V2 reception and open-key next-press Manchester TX with persistence and host tests.
- **Status**: ✅ Complete
- **Commit**: `Add JLR V2 decode and cleartext TX support`

### Phase 3 — Chamberlain codecs
- **Description**: Replace the placeholder DIP decoders with KAT's clock-tolerant codec, add tri-state reception/TX, and cover both with host tests.
- **Status**: ✅ Complete
- **Commit**: `Add clock-tolerant Chamberlain tri-state codec`

### Phase 3A — Registry identity correction
- **Description**: Keep the real Security+ 1.0 decoder under its upstream name, remove the generic placeholder, and reserve Cham_Code for the actual DIP codec.
- **Status**: ✅ Complete
- **Commit**: `Correct Security+ and Chamberlain registry identities`

### Phase 4 — Verification and documentation
- **Description**: Run targeted/full host tests and firmware build, inspect RAM headroom, update protocol documentation and the KAT tracker, and add a changelog fragment.
- **Status**: ✅ Complete
- **Commit**: `Document KAT protocol parity`

### Phase 5 — Complete KAT coverage
- **Description**: Inventory all 172 registered KAT decoders and their variants, then implement every remaining compatible RX/TX codec in shared, flash-conscious phases.
- **Status**: 🔄 In progress
- **Commit**: `Add complete KAT coverage inventory`

### Phase 5A — RogueMaster fixed-code family
- **Description**: Implement Freezer, Faac TM, and Proteco RX/TX, including repeat, measured-clock, guard, button, and persistence behavior.
- **Status**: ✅ Complete
- **Commit**: `Add Freezer Faac TM and Proteco codecs`

### Phase 5B — Gate and home fixed-code family
- **Description**: Implement Doorbell32, KeyFinder2, HT680, and Prastel with exact receive gates, applicable TX, persistence, and host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Doorbell32 KeyFinder2 HT680 and Prastel`

### Phase 5C — EDGE and S508
- **Description**: Implement Telcoma/Cardin EDGE RX/TX and Cardin S508's 128-bit receive-only decoder with wide-field persistence and host tests.
- **Status**: ✅ Complete
- **Commit**: `Add Telcoma EDGE and Cardin S508 codecs`

### Phase 5D — BelKorn wide rolling codec
- **Description**: Implement BelKorn 118-bit RX, origin recovery, next-counter/button TX, Data persistence, and exhaustive counter tests.
- **Status**: ✅ Complete
- **Commit**: `Add BelKorn rolling-code codec`
