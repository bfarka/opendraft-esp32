# 002: Fan Output Control

- **Status:** Draft
- **Created:** 2026-12-30
- **Updated:** 2026-12-31

## Problem

`opendraft-esp32` needs a reliable, safe way to regulate a **230V AC, 50 Hz** indoor fan (~30–100 W inductive motor) from a `0–100%` speed target on the **`ESP32-C6-DevKitM-1-N4`**, using an opto-isolated AC TRIAC phase-cut dimmer module (`1001-0001`).

## User Story

As an indoor cyclist, I want the `ESP32-C6` to control my 230V AC fan smoothly across `0–100%` using leading-edge TRIAC phase-cut dimming so that fan airflow tracks my heart rate safely and quietly without relying on an external Wi-Fi dimmer.

## Acceptance Criteria

- [ ] Define a hardware-agnostic `FanOutput` interface (`setSpeed(uint8_t percent)`, `off()`, `info()`) so the control loop remains testable on `native`.
- [ ] Implement an opto-isolated AC TRIAC dimmer driver (`TriacFanOutput`) targeting the `1001-0001` module (RobotDyn-style `Z-C` + `PSM`) on `ESP32-C6-DevKitM-1-N4`:
  - `Z-C` (zero-cross interrupt input): `GPIO6` (`J1-10`, non-strapping), detecting 100 Hz zero-crossings on 50 Hz mains.
  - `PSM` (TRIAC gate trigger output): `GPIO7` (`J1-11`, non-strapping), firing a short trigger pulse after the computed phase-angle delay.
  - Logic supply: `3.3V` from `J1-1` (never `5V`; ESP32-C6 GPIOs are not 5V-tolerant).
- [ ] Compute leading-edge phase-angle delay for 50 Hz half-cycles (`10,000 µs`) using a non-blocking hardware timer + IRAM-safe ISR (zero heap allocations, no `delay()`).
- [ ] Enforce minimum starting speed clamping and optional kick-start pulse to prevent inductive AC fan motors from stalling at low duty cycles.
- [ ] Guarantee `0%` / `off()` suppresses all TRIAC gate pulses cleanly (fan completely off with no creep/hum) and fails safe to off if `Z-C` pulses are lost.
- [ ] Unit test percent-to-firing-delay conversion, clamping, `0%` suppression, and kick-start state logic on `native`.

## Design & Architecture

- `FanOutput` abstract interface in the hardware-agnostic domain/control layer.
- Pure C++ phase-angle mapping helper (percent → firing delay in microseconds, half-cycle clamping, minimum starting speed, kick-start) free of Arduino/ESP32 SDK headers for `pio test -e native`.
- `TriacFanOutput` ESP32-C6 adapter wiring `Z-C` (`GPIO6`) interrupt and hardware timer callback to fire `PSM` (`GPIO7`).
- Physical wiring, safety components (`T2A 250V` fuse, `5× WAGO 221-413`, optional MOV, encapsulated external load-parallel RC snubber `0.1 µF X2 + 100 Ω`), perfboard clearances (`UP 1160EP2`), and commissioning checklist are documented in [`docs/hardware/esp32-c6-ac-dimmer-wiring.md`](../hardware/esp32-c6-ac-dimmer-wiring.md).

## Out of Scope

- Unisolated direct TRIAC / zero-crossing circuits wired directly to ESP32 GPIOs.
- DC / 4-pin LEDC PWM fan control.
- Wi-Fi Shelly Dimmer HTTP control.
- BLDC, inverter, electronically commutated (EC), or smart-controller AC fans with integrated power supplies.

## Resolved Decisions

- **Primary fan hardware:** 230V AC, 50 Hz inductive fan (~30–100 W) driven via the opto-isolated `1001-0001` 1ch AC TRIAC dimmer (`Z-C` + `PSM`) with an external encapsulated 2-wire RC snubber wired in parallel across the fan (`WAGO LOAD L`/`LOAD N`).
- **MCU & pinout:** `ESP32-C6-DevKitM-1-N4` (`ESP32-C6-MINI-1/U`), `Z-C` on `GPIO6` (`J1-10`), `PSM` on `GPIO7` (`J1-11`), onboard RGB status LED on `GPIO8` (`J1-9`), logic power from `3V3` (`J1-1`).
