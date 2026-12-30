# 004: Wi-Fi Provisioning, NVS Config & WebUI

- **Status:** In Progress
- **Created:** 2026-12-30
- **Updated:** 2026-12-30

## Problem

An ESP32 has no terminal UI. Users need a way to configure Wi-Fi credentials (either operating in standalone AP mode or joining an existing LAN), configure/lock their ANT+ HR monitor (or leave wildcard auto-connect enabled), adjust the HR-to-fan curve, and monitor/control the fan from a phone or computer.

## User Story

As an indoor cyclist, I want the ESP32 to persist my settings in flash (NVS) and serve a local WebUI dashboard so that I can set up Wi-Fi easily from my phone, monitor live HR and fan speed, switch between Auto and Manual mode, and tune my curve from any browser.

## Acceptance Criteria

### Milestone 1: Wi-Fi Provisioning & WebUI Shell (In Progress)

- [ ] Persist Wi-Fi configuration (`mode`: AP/STA, `sta_ssid`, `sta_password`, `ap_ssid`, `ap_password`, `hostname`) in ESP32 NVS (`Preferences`, isolated namespace `od_wifi`).
- [ ] Default to **Standalone AP mode** on first boot (open SSID `opendraft`, `192.168.4.1`) with customizable AP SSID, optional WPA2-PSK password (8–63 chars), and Captive Portal DNS redirect.
- [ ] Support **Join Existing Wi-Fi (STA) mode** with nearby network scanning, manual/hidden SSID entry, and **AP+STA connection test before dropping the AP** (reporting the new LAN IP or exact failure reason back to the browser, rolling back cleanly on failure).
- [ ] Automatically fall back to AP if STA cannot connect (20s boot timeout) and retry STA every 60s in the background **only when zero clients are connected to the fallback AP** (`apClients == 0`).
- [ ] Advertise the ESP32 on the local network via mDNS (`<hostname>.local`, default `opendraft.local`, editable in UI).
- [ ] Hold onboard `BOOT` button (`GPIO9`) for 5 seconds to reset **Wi-Fi settings only** (`od_wifi`) back to default open Standalone AP.
- [ ] Drive onboard RGB LED (`GPIO8`) with low-brightness status colors for AP, Fallback AP, Connecting/Testing, Connected, and Reset-Hold feedback.
- [ ] Serve a lightweight embedded mobile-first WebUI (`webui/`, Vite + Preact + TypeScript + modern vanilla CSS) gzipped at build time into flash headers, featuring a dark-mode-first aesthetic with light/dark toggle, a live **Dashboard** stub (firmware version, uptime, Wi-Fi status, disabled Fan/HR preview cards), and a complete **Wi-Fi & Config** tab.
- [ ] Provide HTTP API endpoints via built-in ESP-IDF `esp_http_server`: `GET /api/state`, `GET /api/wifi`, `POST /api/wifi`, `POST /api/wifi/scan`, `GET /api/wifi/scan`, `POST /api/wifi/reset`.
- [ ] Achieve full CI parity for `webui/`: Biome formatting/linting, strict `tsc --noEmit`, Vitest unit tests + V8 coverage reporting in PR comments, `make dev-webui` local mock server, and Dependabot `npm` updates for `/webui`.

### Milestone 2: Fan Control & ANT+ HR Integration (Planned — after 001–003)

- [ ] Persist saved ANT+ HR Device ID (`0` = wildcard auto-connect or `1..65535` = locked strap), `MinHR`, `MaxHR`, `MinSpeed`, `MaxSpeed`, `WindowSeconds`, and `Percentile` in separate NVS namespace(s).
- [ ] Add SSE live stream (`GET /api/events`) and JSON control endpoints (`POST /api/start`, `POST /api/stop`, `POST /api/mode`, `POST /api/speed`, `POST /api/curve`).
- [ ] Expose live ANT+ connection status (`SEARCHING` / `LOCKED` / `LOST`) and active Device ID in `/api/state` and the Dashboard tab, with a control to update the locked ANT+ Device ID (`SET_ID,<device_id>`).

## Design & Architecture

- **Pure C++17 Domain Libraries (`lib/`, zero Arduino/ESP-IDF headers, zero heap allocations):**
  - `lib/config`: `WifiConfig`, `WifiConfigPatch`, validation/normalization, `WifiConfigStore` interface.
  - `lib/wifi`: `WifiStateMachine`, `ResetButtonMonitor` (`GPIO9`), `computeWifiLedColor` (`GPIO8`).
  - `lib/webui`: fixed-buffer `JsonWriter`, bounded `parseFlatJsonObject`, API codecs, scan deduplication/sorting, captive-portal routing helpers.
- **ESP32-C6 Hardware Adapters (`src/`):**
  - `NvsWifiConfigStore` backed by `Preferences` (`"od_wifi"`).
  - `WifiManager` coordinating `WifiStateMachine`, `DNSServer`, `ESPmDNS`, `WiFi.onEvent`, `GPIO9`, and `rgbLedWrite(GPIO8, ...)` with a FreeRTOS mutex separating `httpd` requests from `loopTask`.
  - `HttpServer` wrapping built-in ESP-IDF `esp_http_server` (zero third-party C++ dependencies).
- **Frontend (`webui/`):**
  - Vite + Preact + TypeScript + modern vanilla CSS, formatted/linted with Biome and tested with Vitest + `@testing-library/preact`.
  - Build-time `scripts/embed_webui.py` deterministically gzips `webui/dist/` (max 256 KB budget) into gitignored `.pio/generated/include/opendraft/webui_assets_gen.h`.
  - API contract aligned with `opendraft`'s WebUI where practical.

## Out of Scope

- Cloud connectivity or external MQTT/telemetry ingestion.
- Multi-user authentication.
- Static IP configuration (DHCP only for Milestone 1).

## Resolved Decisions

- **HTTP server:** Built-in ESP-IDF `esp_http_server` (zero third-party C++ deps; native gzip & future WebSocket/SSE support).
- **JSON serialization:** Zero-dependency fixed-buffer C++17 parser/writer in `lib/webui` (100% native-testable under ASan/UBSan).
- **Wi-Fi UX:** Explicit AP/STA mode choice, open AP default with optional WPA2 + Captive Portal DNS, AP+STA connection test before dropping AP, 60s fallback retry when `apClients == 0`, `GPIO9` 5s Wi-Fi-only reset, `GPIO8` RGB LED status.
- **Frontend stack:** Vite + Preact + TypeScript + modern vanilla CSS + Biome + Vitest, compiled into gitignored build-time gzipped C++ headers, with a stateful Vite mock API server (`make dev-webui`).
