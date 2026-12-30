# opendraft Feature Reference

This document summarizes all implemented features of the Go sister project [`opendraft`](https://github.com/bfarka/opendraft) (`docs/features/`) and notes how each maps to `opendraft-esp32`.

---

## 1. Heart Rate & Sensor Sources

### 001 — BLE Heart Rate Source
- **What `opendraft` does:** Discovers BLE peripherals advertising the Bluetooth SIG GATT Heart Rate Service (`0x180D`), connects, subscribes to Heart Rate Measurement notifications (`0x2A37`), and decodes both 8-bit and 16-bit BPM values.
- **ESP32 relevance:** **Out of scope initially (Future).** `opendraft-esp32` targets **ANT+-only** HR monitoring at launch via a dedicated `XIAO nRF52840` coprocessor; BLE GATT HR (`0x180D`) is deferred to future work behind the same `HeartRateSource` interface.

### 010 — ANT+ Heart Rate Source
- **What `opendraft` does:** Reads ANT+ HR straps on Linux/Raspberry Pi via a USB ANT+ stick (`0fcf:1008` / `0fcf:1009`) over `usbfs`.
- **ESP32 relevance:** **Core (Primary HR Transport).** `ESP32-C6` lacks a native ANT+ radio, so a `Seeed Studio XIAO nRF52840` (native 2.4 GHz ANT+ radio) acts as a dedicated ANT+ HRM receiver on the perfboard and forwards live BPM and Device ID over 3.3V UART to the `ESP32-C6-DevKitM-1-N4` (see [`features/001-ant-plus-hr-receiver.md`](features/001-ant-plus-hr-receiver.md) and [`hardware/esp32-c6-ac-dimmer-wiring.md`](hardware/esp32-c6-ac-dimmer-wiring.md)).

### 015 — ANT+ Smart Trainer (Power & Cadence)
- **What `opendraft` does:** Reads power (Watts) and cadence (RPM) from ANT+ FE-C smart trainers as an alternative/supplement to HR.
- **ESP32 relevance:** **Future.** A BLE FTMS (`0x1826`) / Cycling Power (`0x1818`) client could be added later using the same `SpeedMapper` abstraction.

---

## 2. Fan Control, Mapping & Safety

### 002 — Shelly Dimmer mDNS & HTTP Controller
- **What `opendraft` does:** Discovers Shelly Dimmer 2 (`SHDM-1` / `SHDM-2`) and Gen2/Gen3 dimmers on the LAN via mDNS (`_http._tcp`, `_shelly._tcp`) + `/shelly` capability probe, and sets brightness (`0–100%`) via Gen1 `/light/0?turn=on&brightness=X` or Gen2 `/rpc/Light.Set`.
- **ESP32 relevance:** **Not applicable / Replaced.** `opendraft-esp32` drives a 230V AC fan directly via an opto-isolated AC TRIAC phase-cut dimmer module (`1001-0001`, `Z-C` + `PSM`) on `ESP32-C6-DevKitM-1-N4` rather than controlling a Wi-Fi Shelly Dimmer or DC PWM fan (see [`hardware/esp32-c6-ac-dimmer-wiring.md`](hardware/esp32-c6-ac-dimmer-wiring.md)).

### 009 — Shelly Leading-Edge Mode Protection
- **What `opendraft` does:** Ensures Shelly Dimmer is configured safely for inductive fan loads (leading-edge dimming mode) and respects minimum starting brightness.
- **ESP32 relevance:** **Core (Adapted to AC TRIAC Dimmer).** The same leading-edge phase-cut and minimum starting speed / kick-start safety protections apply directly to the `ESP32-C6` opto-isolated TRIAC dimmer driving inductive 230V AC fan motors.

### 003 — Fan Control Loop & Linear HR Mapping
- **What `opendraft` does:**
  - Explicit `START FAN` / `STOP FAN` state (fan stays off on startup while still previewing live BPM).
  - `LinearMapper`: `0 < bpm <= MinHR` → `MinSpeed` (default `120 bpm → 15%`), linear ramp `MinHR..MaxHR` → `MinSpeed..MaxSpeed`, `>= MaxHR` → `MaxSpeed` (default `165 bpm → 100%`).
  - `AUTO` and `MANUAL` (`0–100%`) override modes.
  - Rate-limiting (`500ms` minimum interval, `2%` deadband) to avoid flooding the fan controller.
  - Automatic `10s` HR-disconnect safety shutoff.
- **ESP32 relevance:** **Core.** Ported directly to ESP32's non-blocking control loop.

### 006 — 120s HR Percentile Window
- **What `opendraft` does:** Smooths instantaneous HR fluctuations using a fixed 1-second ring buffer (`120` slots, 1 byte/sec) and a `[256]uint16` frequency histogram (512 bytes) to compute the configured percentile (default `80th`) in `O(256)` time with zero heap allocations per reading. Clears on HR timeout/disconnect.
- **ESP32 relevance:** **Core.** The fixed-memory ring buffer + histogram design is ideal for ESP32 SRAM constraints.

---

## 3. User Interfaces & Configuration

### 005 — Saved Hardware Auto-Connect & Config
- **What `opendraft` does:** Persists selected BLE HR device, fan device, HR curve (`MinHR`, `MaxHR`, `MinSpeed`, `MaxSpeed`), `WindowSeconds`, `Percentile`, and `WebPort` in `config.json`, auto-connecting on subsequent launches.
- **ESP32 relevance:** **Core.** Persist the ANT+ HR Device ID (`0` = wildcard auto-connect or `1..65535` lock), HR curve, window/percentile, and Wi-Fi configuration in ESP32 NVS (`Preferences`).

### 007 — Local WebUI Dashboard & Control API
- **What `opendraft` does:** Serves an embedded browser dashboard (default `:8081`) with live fan speed gauge, Start/Stop, Auto/Manual toggle, manual speed slider, rolling HR history SVG chart, HR-to-fan curve chart, and curve/window editor, backed by:
  - `GET /api/state` — JSON snapshot
  - `GET /api/events` — Server-Sent Events (SSE) live stream
  - `POST /api/start`, `POST /api/stop`
  - `POST /api/mode` (`{"mode":"AUTO"|"MANUAL"}`)
  - `POST /api/speed` (`{"speed":0..100}`)
  - `POST /api/curve` — Update & persist curve/window settings
- **ESP32 relevance:** **Core.** ESP32 serves a lightweight embedded WebUI (HTML/JS/CSS) over Wi-Fi with the same REST/SSE (or WebSocket) control semantics.

### 004 — Terminal User Interface (TUI)
- **What `opendraft` does:** Interactive Bubble Tea TUI for device discovery and live dashboard.
- **ESP32 relevance:** **Not applicable.** Replaced by serial debug logs, optional physical buttons/OLED/LED status, and the embedded WebUI.

### 008 — Display Application Version in UI
- **What `opendraft` does:** Displays build/release version in TUI and WebUI.
- **ESP32 relevance:** **Applicable.** Expose firmware version/build metadata in WebUI and `/api/state`.

---

## 4. Storage, Observability & CI/Release Tooling

### 012 — Workout Activity & Metrics Storage
- **What `opendraft` does:** Stores workout HR/fan metrics locally to disk.
- **ESP32 relevance:** **Out of scope initially.** Limited flash/LittleFS; optional later.

### 009 — On-Demand Dynatrace OTel Ingestion
- **What `opendraft` does:** Sends OpenTelemetry metrics/traces to Dynatrace when configured.
- **ESP32 relevance:** **Out of scope initially.**

### 009 / 011 / 013 — CI Coverage/Lint, Release Binaries, WebUI E2E Tests
- **What `opendraft` does:** GitHub Actions CI for Go tests/linting, Playwright WebUI E2E tests, and Linux release binaries.
- **ESP32 relevance:** **Adapt later.** PlatformIO `native` unit tests + `pio run` firmware build checks in GitHub Actions, plus OTA/bin release artifacts when firmware is ready.
