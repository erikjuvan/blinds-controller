# Capture data

Save original session files under the ignored `captures/local/` directory and back them up before sharing or analysis. Use a new filename for each session. Store decode and export files alongside the source with a distinct suffix. Device IDs, annotations and authenticated payload bytes can identify an installation. Review recordings before publication.

Capture files contain demodulated digital levels and durations. See the [schema](../docs/ARCHITECTURE.md#capture-and-wire-format). [Public fixtures](examples/upstream/README.md) contain already-unframed bytes with provenance. The synthetic example uses the firmware schema and can be passed directly to the CLI.
