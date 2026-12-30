# 001: BLE Heart Rate Client

- **Status:** Draft
- **Created:** 2026-12-30
- **Updated:** 2026-12-30

## Problem

The ESP32 controller needs live heart rate (BPM) readings from a Bluetooth Low Energy (BLE) chest or arm strap (e.g., Wahoo TICKR, Garmin HRM, Polar H10) without an external computer or Raspberry Pi.

## User Story

As an indoor cyclist, I want the ESP32 to scan for nearby BLE heart rate monitors, connect to my saved or selected strap, and stream live BPM readings so that my fan speed responds automatically to my effort.

## Acceptance Criteria

- [ ] Define a hardware-agnostic `HeartRateSource` interface so BLE can be mocked in `native` unit tests.
- [ ] Scan for BLE peripherals advertising the standard GATT Heart Rate Service (`0x180D`).
- [ ] Connect to a selected or saved BLE MAC/address, subscribe to GATT Heart Rate Measurement (`0x2A37`), and emit BPM readings with timestamps.
- [ ] Decode both 8-bit and 16-bit heart rate values per the Bluetooth SIG GATT specification, with `native` unit tests.
- [ ] Automatically attempt reconnection when the BLE strap disconnects or comes back into range without blocking the control loop.

## Design & Architecture

- Pure C++ GATT Heart Rate Measurement (`0x2A37`) parser in a platform-independent module (no Arduino/NimBLE headers) for `pio test -e native`.
- ESP32 BLE client adapter (e.g., `NimBLE-Arduino`) running non-blocking scan/connect/notify handling.

## Out of Scope

- ANT+ heart rate straps.
- Polar H10 raw EKG / PMD streaming (focus is strictly on plain standard GATT HR/BPM monitoring).
- Simultaneous multi-strap aggregation.

## Open Questions

- Which BLE stack should be used (`NimBLE-Arduino` vs. built-in ESP32 `BLEDevice`)? (`NimBLE-Arduino` is strongly preferred for lower RAM/flash footprint alongside Wi-Fi.)
- Should pairing/bonding be supported for straps that require encrypted characteristics?
