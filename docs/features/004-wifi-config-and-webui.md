# 004: Wi-Fi Provisioning, NVS Config & WebUI

- **Status:** Draft
- **Created:** 2026-12-30
- **Updated:** 2026-12-30

## Problem

An ESP32 has no terminal UI. Users need a way to configure Wi-Fi credentials, configure/lock their ANT+ HR monitor (or leave wildcard auto-connect enabled), adjust the HR-to-fan curve, and monitor/control the fan from a phone or computer on the same LAN.

## User Story

As an indoor cyclist, I want the ESP32 to persist my settings in flash (NVS) and serve a local WebUI dashboard so that I can monitor live HR and fan speed, switch between Auto and Manual mode, and tune my curve from any browser.

## Acceptance Criteria

- [ ] Persist configuration (Wi-Fi credentials or provisioning state, saved ANT+ HR Device ID where `0` = wildcard auto-connect or `1..65535` = locked strap, `MinHR`, `MaxHR`, `MinSpeed`, `MaxSpeed`, `WindowSeconds`, `Percentile`) in ESP32 NVS (`Preferences`).
- [ ] Provide a fallback AP / captive portal (or serial/compile-time config) when no Wi-Fi network is configured or reachable.
- [ ] Advertise the ESP32 on the local network via mDNS (e.g., `opendraft.local`).
- [ ] Serve a lightweight embedded WebUI dashboard (`GET /`) with live updates (SSE `GET /api/events` or WebSocket) and JSON control endpoints (`GET /api/state`, `POST /api/start`, `POST /api/stop`, `POST /api/mode`, `POST /api/speed`, `POST /api/curve`).
- [ ] Expose live ANT+ connection status (`SEARCHING` / `LOCKED` / `LOST`) and active Device ID in `/api/state` and the WebUI, with an endpoint/control to update the locked ANT+ Device ID (`SET_ID,<device_id>`).
- [ ] Display firmware version in the WebUI and `/api/state`.

## Design & Architecture

- `ConfigStore` backed by ESP32 `Preferences` (NVS).
- Embedded HTTP server (`ESPAsyncWebServer` or `WebServer` + SSE) serving gzipped/static assets from PROGMEM or LittleFS.
- API contract aligned with `opendraft`'s WebUI where practical.

## Out of Scope

- Cloud connectivity or external MQTT/telemetry ingestion.
- Multi-user authentication.

## Open Questions

- Should we use `ESPAsyncWebServer` (supports SSE cleanly) or the built-in `WebServer` + polling/WebSockets?
- Should Wi-Fi provisioning use a captive portal (e.g., `WiFiManager` / custom AP mode) on first boot?
