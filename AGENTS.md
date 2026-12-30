# AGENTS.md

Instructions for AI coding agents and contributors working on `opendraft-esp32`.

## Project Overview

`opendraft-esp32` is an ESP32-based sister project to [`opendraft`](https://github.com/bfarka/opendraft) — an open-source, poor man's Wahoo Headwind alternative that dynamically adjusts indoor cycling fan speed from live heart rate (BPM) with zero cloud dependencies.

See [`docs/USER_GUIDE.md`](docs/USER_GUIDE.md) for the human-readable end-to-end guide (initial wiring, development, flashing, setup, and usage) and [`docs/opendraft-features.md`](docs/opendraft-features.md) for a consolidated summary of all features in the Go `opendraft` project.

## AI-First Feature Workflow

All features are documented as Markdown specifications in `docs/features/` **before** or **alongside** implementation:

1. **Create or update a feature spec first:** Copy `docs/features/_template.md` to `docs/features/NNN-short-name.md` (e.g. `001-ant-plus-hr-receiver.md`), fill out the problem, user story, acceptance criteria, design notes, and out-of-scope items, and register it in `docs/features/README.md`.
2. **Keep specs as the source of truth:** When requirements or design decisions change during implementation, update the corresponding `docs/features/*.md` file and its status (`Draft` -> `Approved` -> `In Progress` -> `Implemented`).
3. **Small, verifiable increments:** Implement one feature (or well-defined slice) at a time with unit tests.
4. **Keep the User Guide up to date on every change:** Whenever you add or modify hardware, wiring, build/flash workflows, configuration, APIs, or user-facing behavior, update `docs/USER_GUIDE.md` in the same change/PR (and flip sections from *Planned* to *Implemented* as features land).

## ESP32 / PlatformIO Conventions

- **Toolchain:** PlatformIO with Arduino/C++ framework (`espressif32`).
- **Expected Layout:**
  - `src/` — Firmware entrypoint (`main.cpp`) and hardware wiring only.
  - `lib/` (or `include/` + `src/` modules) — Cohesive, decoupled domain logic and hardware adapters (e.g., `control`, `ant_hr`, `fan_output`, `webui`, `config`). Keep pure domain logic free of Arduino/ESP32 SDK headers so it can be unit-tested on `native`.
  - `test/` — Unit tests runnable via PlatformIO (`native` environment for pure logic like ANT+ UART frame parsing, `HRWindow`, and `LinearMapper`; target tests where needed).
- **Embedded C++ Quality Guidelines:**
  - **Deterministic memory:** Avoid dynamic heap allocation (`String`, `std::vector` resizing, `new`) inside the 1-second control loop or UART/ANT+ RX handlers. Prefer fixed-size arrays, ring buffers, and static/stack allocation.
  - **Non-blocking execution:** Never use `delay()` in the main control loop; use non-blocking `millis()` timers or FreeRTOS tasks/queues with explicit synchronization.
  - **Hardware abstraction:** Separate domain interfaces (e.g., `HeartRateSource`, `FanOutput`, `SpeedMapper`) from ESP32-C6 hardware drivers (UART ANT+ bridge via `XIAO nRF52840`, opto-isolated AC TRIAC dimmer `Z-C`/`PSM`, WiFi/HTTP, NVS) so core logic is testable off-target.
  - **Explicit error/status handling:** Handle ANT+ signal loss, UART silence, Wi-Fi drops, and HR signal timeouts (`10s` safety shutoff) gracefully without panicking or reboot-looping.
- **Verification before finishing:**
  - Run `pio test -e native` for domain logic unit tests.
  - Run `pio run` to verify firmware compilation for the target ESP32 board(s).

## Commit & PR Conventions

- Follow [Conventional Commits](https://www.conventionalcommits.org/) (`feat:`, `fix:`, `docs:`, `refactor:`, `test:`, `chore:`).
