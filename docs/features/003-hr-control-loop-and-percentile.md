# 003: HR Control Loop & Percentile Window

- **Status:** Draft
- **Created:** 2026-12-30
- **Updated:** 2026-12-30

## Problem

Instantaneous heart rate fluctuates from second to second due to sensor noise or brief surges. The ESP32 also has limited SRAM and must avoid dynamic heap allocations while providing responsive, safe fan control.

## User Story

As an indoor cyclist, I want the ESP32 to smooth my heart rate over a rolling 120-second 80th-percentile window, map it linearly to fan speed, allow manual override, and shut off safely if my HR strap disconnects.

## Acceptance Criteria

- [ ] Implement a fixed-memory `HRWindow` (1-second ring buffer up to `WindowSeconds`, default `120`, plus a `uint16_t[256]` frequency histogram) with zero heap allocations per reading and `O(256)` percentile calculation (default `80th` percentile).
- [ ] Implement `LinearMapper` (`0 < bpm <= MinHR` → `MinSpeed`, linear ramp `MinHR..MaxHR` → `MinSpeed..MaxSpeed`, `>= MaxHR` → `MaxSpeed`; defaults `120 bpm → 15%`, `165 bpm → 100%`).
- [ ] Support explicit `Started` / `Stopped` state (fan defaults to stopped on boot while still tracking live BPM).
- [ ] Support `AUTO` and `MANUAL` (`0–100%`) modes.
- [ ] Rate-limit fan output updates (minimum interval e.g. `500ms` and minimum delta deadband e.g. `2%`).
- [ ] Clear `HRWindow` and turn off the fan safely after `10s` without HR readings.
- [ ] Comprehensive `native` unit tests for `HRWindow`, `LinearMapper`, and control loop state transitions.

## Design & Architecture

- Pure C++ `control` library (`HRWindow`, `LinearMapper`, `ControlLoop`) with no ESP32/Arduino SDK dependencies so all logic runs under `pio test -e native`.

## Out of Scope

- Non-linear/exponential curves (can be added later via `SpeedMapper`).
- Workout session recording to flash.

## Open Questions

- Should `WindowSeconds` have a compile-time maximum (e.g. `300s`) so `HRWindow` uses purely static storage with zero `malloc`?
