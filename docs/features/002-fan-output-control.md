# 002: Fan Output Control

- **Status:** Draft
- **Created:** 2026-12-30
- **Updated:** 2026-12-30

## Problem

`opendraft-esp32` needs a clean abstraction to drive a physical fan from a `0–100%` speed target, whether the user wires a DC/4-pin PWM fan directly to the ESP32 or controls a Shelly Dimmer over local Wi-Fi.

## User Story

As an indoor cyclist, I want the ESP32 to control my fan smoothly across `0–100%` using my chosen hardware output so that I can use either a quiet DC PWM fan or a Wi-Fi Shelly Dimmer.

## Acceptance Criteria

- [ ] Define a hardware-agnostic `FanOutput` interface (`setSpeed(uint8_t percent)`, `off()`, `info()`).
- [ ] Support ESP32 LEDC PWM output (configurable GPIO pin, frequency such as `25 kHz` for 4-pin PC fans, duty-cycle mapping, and optional minimum-speed / kick-start handling).
- [ ] Optionally support Shelly Dimmer local HTTP control (`/light/0` and `/rpc/Light.Set`) over Wi-Fi.
- [ ] Ensure `0%` / `off()` cleanly stops the fan output.
- [ ] Unit test duty-cycle/clamping math on `native`.

## Design & Architecture

- `FanOutput` abstract interface in domain/control layer.
- `PwmFanOutput` adapter using ESP32 `ledcSetup` / `ledcAttachPin` / `ledcWrite` (or Arduino-ESP32 v3 `ledcAttach`).
- Optional `ShellyFanOutput` adapter using non-blocking HTTP client.

## Out of Scope

- Direct triac/zero-crossing AC phase-cut dimming on ESP32 GPIO without an isolated external module.

## Open Questions

- Which primary fan hardware will the first prototype target: 4-pin PWM fan, MOSFET-driven DC fan, or Shelly Dimmer 2 over Wi-Fi?
- Which ESP32 board/variant and GPIO pinout will be used?
