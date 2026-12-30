# 001: ANT+ Heart Rate Receiver (XIAO nRF52840 Bridge)

- **Status:** Draft
- **Created:** 2026-12-30
- **Updated:** 2026-12-30

## Problem

The `ESP32-C6-DevKitM-1-N4` controller has no native ANT+ radio, and `opendraft-esp32` targets **ANT+-only heart rate (BPM) monitoring** at launch (BLE is explicitly not targeted initially). We need a dedicated, reliable ANT+ Heart Rate Monitor (HRM) receiver that streams live BPM and sensor identity directly to the `ESP32-C6` without an external computer, Raspberry Pi, or USB ANT+ stick.

## User Story

As an indoor cyclist, I want the controller to automatically receive heart rate (BPM) broadcasts from my ANT+ chest or arm strap (either locking onto the first nearby strap via wildcard search or locking to a saved 16-bit ANT+ Device ID) so that my fan speed tracks my effort with zero BLE dependency.

## Acceptance Criteria

- [ ] Define a hardware-agnostic `HeartRateSource` interface in the `ESP32-C6` domain layer so HR input can be mocked in `native` unit tests.
- [ ] Run ANT+ HRM receiver firmware on a dedicated **`Seeed Studio XIAO nRF52840`** coprocessor (native 2.4 GHz ANT+ radio + onboard 32.768 kHz crystal):
  - ANT+ HRM profile: Device Type `120` (`0x78`), RF frequency `2457 MHz` (channel `57`), channel period `8070` ticks (~4.06 Hz).
  - Support **wildcard auto-connect (`Device ID = 0`)** to lock onto any nearby ANT+ HR monitor.
  - Support **optional 16-bit Device ID lock (`1..65535`)** persisted on the `ESP32-C6` and sent to the `XIAO nRF52840`.
  - Keep the ANT+ Network Key out of version control (supplied via local ignored config such as `secrets.h` or local Kconfig/build flags).
- [ ] Implement a deterministic, zero-heap-allocation line-delimited **3.3V UART bridge** (`115200 8N1`, `XIAO D6 TX` → `ESP32-C6 J1-3 / GPIO2`, `ESP32-C6 J1-4 / GPIO3` → `XIAO D7 RX`):
  - `XIAO nRF52840` → `ESP32-C6`:
    - `HR,<bpm>,<device_id>,<beat_count>\n`
    - `STATUS,SEARCHING\n`
    - `STATUS,LOCKED,<device_id>\n`
    - `STATUS,LOST\n`
  - `ESP32-C6` → `XIAO nRF52840`:
    - `SET_ID,<device_id>\n` (`0` = wildcard auto-connect, `1..65535` = lock to specific strap)
- [ ] Implement a pure C++ UART frame parser on the `ESP32-C6` (fixed `char[]` line buffer, zero `String`/heap allocations) with comprehensive `native` unit tests covering valid frames, partial/truncated lines, malformed payloads, out-of-range BPM values, and status transitions.
- [ ] Handle ANT+ signal dropouts and UART silence gracefully without blocking the control loop: `XIAO` automatically resumes searching, and `ESP32-C6` feeds silence into the `10s` HR-disconnect safety shutoff.

## Design & Architecture

- **Dual-MCU Split:**
  - **`Seeed Studio XIAO nRF52840`** — dedicated ANT+ HRM receiver coprocessor, powered from the shared `5V DC` rail (`IRM-05-5`) and socketed in `2×7` female headers on the `UP 1160EP2` perfboard.
  - **`ESP32-C6-DevKitM-1-N4`** — main controller (Wi-Fi, WebUI, NVS config, `HRWindow`, `LinearMapper`, `ControlLoop`, `TriacFanOutput`).
  - **Direct 3.3V TTL UART link:** Both MCUs use 3.3V logic natively (no level shifter required), connected via `XIAO D6 (TX / P1.11)` → `ESP32-C6 J1-3 (GPIO2 / UART1 RX)` and `ESP32-C6 J1-4 (GPIO3 / UART1 TX)` → `XIAO D7 (RX / P1.12)`.
  - Physical wiring and flashing safety are documented in [`docs/hardware/esp32-c6-ac-dimmer-wiring.md`](../hardware/esp32-c6-ac-dimmer-wiring.md).
- **`ESP32-C6` Pure Domain Layer:**
  - `HeartRateSource` interface and fixed-buffer `AntUartParser` free of Arduino/ESP32 headers so parsing runs under `pio test -e native`.
  - `UartAntHrSource` adapter reading `Serial1` (`GPIO2`/`GPIO3`, non-blocking) and sending `SET_ID,<device_id>\n`.
- **`XIAO nRF52840` ANT+ Firmware Stack Options:**
  1. **Primary Option — `nRF Connect SDK` (Zephyr) + `ant-nrfconnect/sdk-ant`:** Single monolithic firmware image (no separate SoftDevice flash step), uses the XIAO's onboard 32.768 kHz LFXO crystal, evaluation key available for personal DIY use.
  2. **Open-Source Alternative — Zephyr + clean-room `RadiANT`:** Avoids closed-source ANT binary blobs if licensing/distribution becomes a concern.
  3. **Legacy Alternative — `nRF5 SDK` + SoftDevice `S212` / `S340`:** Requires replacing the factory `S140` bootloader via the XIAO bottom SWD pads (`SWDIO`/`SWDCLK`).

## Out of Scope

- Bluetooth Low Energy (BLE GATT `0x180D` / `0x2A37`) heart rate monitoring — explicitly deferred to future work.
- Polar H10 raw EKG / PMD streaming (focus is strictly on plain HR/BPM monitoring).
- ANT+ Smart Trainer / FE-C power & cadence (future).
- Simultaneous multi-strap aggregation.

## Open Questions

- Which `XIAO nRF52840` ANT+ firmware stack should we lock in first: `nRF Connect SDK + sdk-ant` or clean-room `RadiANT`?
- Should the `XIAO nRF52840` firmware live in a `firmware/xiao-ant-bridge/` subfolder within this repository?
