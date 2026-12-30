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

## Dual-MCU Toolchains & Conventions

- **ESP32-C6 Toolchain:** PlatformIO with Arduino/C++ via pinned `pioarduino/platform-espressif32` (`61.04.00`, Arduino v4.0.0 / ESP-IDF v6.1.1) at the repo root (`platformio.ini`).
- **XIAO nRF52840 Toolchain:** Upstream Zephyr `v4.4.0` + pinned clean-room `winedarksea/RadiANT` in `firmware/xiao-ant-bridge/` (`west.yml`), outputting UF2 images for `xiao_ble/nrf52840`.
- **Layout:**
  - `src/` — `ESP32-C6` firmware entrypoint (`main.cpp`) and hardware wiring only.
  - `lib/` — Cohesive, decoupled pure C++17 domain logic (e.g., `opendraft_core`, `control`, `ant_hr`, `fan_output`, `webui`, `config`). Keep pure domain logic free of Arduino/ESP32 SDK headers so it can be unit-tested on `native`.
  - `test/` — Unit tests runnable via PlatformIO (`native` environment with Unity + ASan/UBSan, and LSan on Linux CI).
  - `firmware/xiao-ant-bridge/` — Dedicated Zephyr + `RadiANT` ANT+ HRM receiver bridge firmware.
- **Embedded C++ Quality Guidelines:**
  - **Deterministic memory:** Avoid dynamic heap allocation (`String`, `std::vector` resizing, `new`) inside the 1-second control loop, TRIAC ISR, or UART/ANT+ RX handlers. Prefer fixed-size arrays, ring buffers, and static/stack allocation.
  - **Non-blocking execution:** Never use `delay()` in the main control loop; use non-blocking `millis()` timers or FreeRTOS tasks/queues with explicit synchronization.
  - **Hardware abstraction:** Separate domain interfaces (e.g., `HeartRateSource`, `FanOutput`, `SpeedMapper`) from ESP32-C6 hardware drivers (UART ANT+ bridge via `XIAO nRF52840`, opto-isolated AC TRIAC dimmer `Z-C`/`PSM`, WiFi/HTTP, NVS) so core logic is testable off-target.
  - **Explicit error/status handling:** Handle ANT+ signal loss, UART silence, Wi-Fi drops, and HR signal timeouts (`10s` safety shutoff) gracefully without panicking or reboot-looping.
- **Verification before finishing:**
  - Run `make check` (`make lint` + `make test` + `make coverage` + `make build-esp32` + `make build-xiao`).
  - `make lint` enforces `clang-format --dry-run --Werror` and `cppcheck --error-exitcode=1`.
  - `make test` runs `pio test -e native` with ASan/UBSan (and LSan on Linux CI).
  - `make coverage` runs `pio test -e native_coverage` and reports `lib/` line & branch coverage via `gcovr`.
  - `make build-xiao` asserts `CONFIG_RADIANT_BACKEND_NRF=y` and verifies `zephyr.uf2`.

## Commit & PR Conventions

- Follow [Conventional Commits](https://www.conventionalcommits.org/) (`feat:`, `fix:`, `docs:`, `refactor:`, `test:`, `chore:`).
