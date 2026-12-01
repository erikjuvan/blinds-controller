## ADR-001: Perform protocol decoding on the PC initially

**Status:** Proposed

**Context:** The io-homecontrol physical framing and protocol details have not yet been experimentally validated on the target hardware.

**Alternatives:**
- Decode packets entirely on the ESP32.
- Capture demodulated data on the ESP32 and decode on the PC.
- Implement both immediately.

**Decision:** Initially perform protocol decoding on the PC.

**Rationale:**
- Faster iteration without reflashing firmware.
- Easier offline analysis.
- Ability to reprocess existing captures.
- Easier automated testing.
- Reduced embedded firmware complexity.

**Consequences:** Increased USB data throughput and greater dependence on the host application.

**Revisit when:** Reliable packet reception and decoding have been established.
