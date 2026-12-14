# Development plan

Effort estimates are engineering time. Hardware availability, regulator review and permission for active tests are external dependencies.

| Milestone | Dependencies and work | Deliverable and acceptance | Risks and open questions | Estimate |
| --- | --- | --- | --- | --- |
| M0 · Research and architecture | Review primary manuals and pinned source, compare PHYs and separate dependencies. | Bibliography, protocol evidence, framework and capture design decisions. Software milestone complete. | Device variants and unpublished timing still require measurements. | 1–2 days |
| M1 · Build and boot | M0. Pin ESP-IDF and dependencies. Cross-compile and flash via native USB. | Reproducible image. Bare board enumerates and `info` responds with radio unready. | Board revision, flash geometry and USB driver behavior. | 0.5 day |
| M2 · CC1101 readback | M1. Wire pins, check reset, SPI ID, register writes and tuning. | Identify PARTNUM/VERSION, read expected register values and MARCSTATE after power-up and reset. | Module frequency band, crystal and clone behavior. | 0.5 day |
| M3 · RSSI and activity | M2. Check GDO2 and signed RSSI. Establish background baselines on each channel. | Correlated GDO2/RSSI or GDO0 response to ordinary presses from the working remote, with capture settings recorded. | Broadband interference, aged cell, AGC dynamics and uncalibrated RSSI. | 0.5–1 day |
| M4 · Reliable raw capture | M3. Compare RMT runs to a logic-analyzer trace. Exercise continuous noise, restart and USB load. | Saved raw pulse data, explicit drops, one-minute reference trials with no unexplained loss, measured rearm gaps. | Async jitter, idle timeout, preamble, hardware capture loss and USB backpressure. | 1–3 days |
| M5 · Host CLI | M1 wire contract and M4 for attached-device acceptance. Implement serial commands, annotated logs, hex preview and immutable offline exports. | Offline and mock serial tests pass. On hardware, start and stop a session and recover its source data and statistics. | Sustained host write speed, disconnect behavior and platform port differences. | 1 day |
| M6 · Validated decoder | M4/M5 plus captures from known working equipment. Verify boundary, headers, CRC, variants and unknown data. | Byte-exact upstream tests and independent agreement on reference air captures. Preserve unknown/corrupt data. | Alternate sync/layout, short final runs, control flags and uncertain payload meanings. | 1–3 days |
| M7 · Comparative diagnostics | M6. Run matched background, local/reference remote and motor trials with permission. | Session files, observations and comparison of occupancy, frames, timing, power-on and response behavior. | Multi-channel blind spots, installation variation and mechanical/mains causes. | 1–2 days |
| M8 · Independent controller | M7, explicit consent, regulator check and one isolated test motor. Evaluate permissively reusable controller and adapter against measured turnaround. | Own persistent identity and supported enrollment. Active operation requires explicit activation, and normal startup stays passive. | Credential provisioning, turnaround, channel behavior and motor/device-class support. | 3–8 days |
| M9 · Blind control | M8 and successful isolated safety tests. Implement individual and group controls, movement, stop, tilt, position, feedback, status and logs. | Matched trials preserve limits and safety functions, position/tilt are repeatable, and status is accurate where exposed. | Travel/tilt scaling, mixed device behavior and group coordination. | 3–8 days |

Current state and next actions are tracked in [STATUS.md](STATUS.md). Exact validation procedures are in [TEST_PLAN.md](TEST_PLAN.md) and [DIAGNOSTICS.md](DIAGNOSTICS.md).

## Working controller milestone

M8 verified separate C3 identities on CH1 and CH5 with all five drives powered. The existing blind 5 identity and counter survived the app upgrade and reboot. CH1 was unpaired, re-enrolled with its saved identity, and verified again after reboot. Start any expansion with the verified channel-aware bench build. [Working baseline](STATUS.md#verified-baseline) · [One-way architecture](ARCHITECTURE.md#one-way-controller)

M9 has verified ordinary UP and STOP for all five individual channels with all drives powered. CH3 used a fresh identity after the same-location Situo comparison. The prior identity is archived. Confirm only the intended blind enters programming before sending any enrollment gesture. The desktop target selector covers CH1–CH5 and CH6 All blinds. Bench tests measured group RF timing and found intermittent group STOP on blinds 1 and 3. Investigate STOP reliability as separate work. A one-way controller can report that it sent a command. Motor-reported position, tilt and status require separate verification before an integration exposes them as measured state.

## First active trial upstairs

Historical plan for the original discovery and commissioning work. Use the [working controller milestone](#working-controller-milestone) for the next implementation and bench checks.

Select one upstairs J406 io Protect. Have an installer verify its supply and confirm which isolators control each motor. For initial enrollment and motion testing, arrange for the selected motor to be the only blind motor powered within radio range, including the downstairs installation. Somfy calls for powering only one drive at a time when identifying existing settings. If downstairs must stay operational or individual isolation cannot be confirmed, keep the on-site work passive. [Somfy J4 io Protect guide, §§1.1 and 5.1](https://manuals.plus/m/4d41c8c9b6a8a4d67d110869c2b4c610e5207e25cad78eabd552669ae9b2a316)

An installer should establish the selected motor's state and the supported enrollment route, preserving its existing limits and associations. Use the new controller's own identity and target only that motor. Confirm a short DOWN movement and STOP with the motor in view. End the test and disable transmission before restoring power to the other motors. Keep the downstairs remotes out of programming and verify their usual operation after power is restored. A factory reset requires a separate decision because it can change the stored lower limit. [Somfy J4 io Protect reset procedure, §7.1](https://www.manualslib.com/manual/3681945/Somfy-J4-Io-Protect.html?page=43)
