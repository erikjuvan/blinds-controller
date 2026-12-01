# io-homecontrol Toolkit

An ESP32-based RF diagnostic toolkit and experimental controller for Somfy io-homecontrol devices, with an initial focus on external Venetian blinds.

## Objectives

The project is divided into two main stages:

**Stage 1 — RF diagnostics**

- Receive and capture io-homecontrol radio transmissions.
- Decode and analyze protocol frames.
- Compare working and malfunctioning remote controllers.
- Investigate communication between controllers and motors.
- Preserve RF captures for offline analysis and debugging.

**Stage 2 — Blind controller**

- Implement an independent io-homecontrol controller.
- Support legitimate device pairing.
- Control blind movement, position and slat angle.
- Support individual and grouped motor control.
- Receive motor status and position feedback where supported.

## Hardware

| Component | Description |
|---|---|
| MCU | ESP32-C3 SuperMini |
| RF transceiver | CC1101, 868 MHz |
| Host interface | USB serial |
| Target motor | Somfy J406 io Protect (1210686B) |
| Reference remote | Somfy Situo 5 Variation A/M io (presumed model) |

## Architecture

The system consists of three main layers:

- **Embedded firmware:** Radio configuration, RF capture, transmission and host communication.
- **Host application:** Python-based capture, logging, decoding, analysis and control tools.
- **Protocol implementation:** Hardware-independent io-homecontrol protocol functionality.

Existing open-source implementations should be reused wherever practical.

## Project status

**Early development — research and hardware bring-up.**

No hardware or protocol functionality has been validated yet. The initial implementation will operate exclusively in receive-only mode.

See [Current Status](docs/STATUS.md) for the latest development progress.

## Repository structure

| Directory | Purpose |
|---|---|
| `firmware/` | ESP32 embedded firmware |
| `host/` | Python host application |
| `docs/` | Technical documentation and accumulated knowledge |
| `captures/` | Recorded RF traffic and experimental data |
| `tests/` | Automated tests and protocol test vectors |
| `third_party/` | External code and dependencies |
| `scripts/` | Development and automation utilities |

## Documentation

### Project management

- [Project Specification](PROJECT_SPEC.md) — Complete project requirements and objectives.
- [Current Status](docs/STATUS.md) — Progress, blockers and next steps.
- [Development Plan](docs/DEVELOPMENT_PLAN.md) — Milestones and acceptance criteria.
- [Agent Instructions](AGENTS.md) — Development and documentation rules.

### Technical knowledge

- [Resources](docs/RESOURCES.md) — External documentation, repositories and source references.
- [Protocol](docs/PROTOCOL.md) — io-homecontrol protocol knowledge.
- [Hardware](docs/HARDWARE.md) — Wiring, radio configuration and hardware details.
- [Architecture](docs/ARCHITECTURE.md) — Software design and component responsibilities.
- [Engineering Decisions](docs/DECISIONS.md) — Technical decisions and their rationale.

### Testing and investigation

- [Diagnostics](docs/DIAGNOSTICS.md) — Diagnostic procedures and investigation strategy.
- [Experiments](docs/EXPERIMENTS.md) — Experimental results and measurements.
- [Test Plan](docs/TEST_PLAN.md) — Validation procedures.
- [Known Issues](docs/KNOWN_ISSUES.md) — Bugs, limitations and workarounds.
- [Open Questions](docs/OPEN_QUESTIONS.md) — Unresolved technical questions.

## Getting started

Build, flashing, wiring and host application instructions will be added as the initial implementation becomes available.

## Development principles

- Reuse proven implementations rather than reinventing them.
- Separate hardware-dependent and hardware-independent functionality.
- Preserve original experimental data.
- Distinguish verified facts from hypotheses.
- Document unsuccessful approaches as well as successful ones.
- Maintain reproducible builds and automated tests.
- Keep documentation synchronized with implementation.
- Ensure development can continue without access to previous agent conversations.

## Safety and authorization

This project is intended for research, diagnostics and control of owned or explicitly authorized equipment.

Active RF transmission and pairing must be explicitly enabled. Existing motor safety mechanisms and mechanical limits must be preserved.

## License

To be determined following the evaluation of upstream dependencies and their licensing requirements.

This is an independent project and is not affiliated with Somfy or the io-homecontrol organization.
