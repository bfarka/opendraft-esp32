# 0002: Swapping 270° Gauge Carousel, Curve-Derived Zones & Priority Overlays

- **Status:** Accepted
- **Date:** 2026-12-31

## Context

The lid-mounted **1.28" round 240×240 IPS TFT (`GC9A01`)** is read from cycling distance (roughly 1–2 m). On a small circular screen:

- Showing two full gauges simultaneously shrinks digits too far for comfortable reading mid-effort.
- Riders still want both **heart rate (BPM)** and **fan speed (`%`)**, plus visibility into the **120s 80th-percentile smoothed HR** (Feature `003`) that actually drives fan speed.
- Non-riding states (boot, first-time Wi-Fi AP setup, `STOPPED` standby, and OTA flashing) need clear, unambiguous status feedback without requiring a phone.
- Physical mounting orientation inside the enclosure lid may vary, and users may want to tune swap timing or pin one view.

## Decision

1. **Auto-swapping 2-view carousel with secondary pill (default `4s` interval):**
   - **View 1 (`HR`):** 270° open-bottom Sport Arc Gauge (`135°` → `405°`, 7:30 → 4:30 clock positions), heart icon, large centered **live instantaneous BPM**, a small **white tick/dot on the arc** marking the **120s 80th-percentile smoothed HR** (`Feature 003`), and a compact **`FAN xx%`** secondary pill in the bottom opening.
   - **View 2 (`FAN`):** 270° open-bottom Sport Arc Gauge (`0–100%`), fan icon, large centered **fan speed `%`**, and a compact **`xxx BPM`** secondary pill in the bottom opening (plus `AUTO` / `MANUAL` badge).
2. **`MANUAL` mode + no HR strap rule:**
   - When the fan is running in **`MANUAL`** mode and ANT+ HR is not locked (`SEARCHING` / `LOST`), stay **pinned on View 2 (`FAN`)** with a small **`NO HR`** pill, and automatically resume swapping as soon as an ANT+ strap locks.
3. **Curve-derived HR zone colors (zero extra zone config):**
   - Scale spans **`[MinHR − 30 .. MaxHR + 15]`** clamped to **`[40 .. 220]`** bpm (with defaults `MinHR = 120`, `MaxHR = 165` → `90 .. 180` bpm).
   - Colors derive directly from the active HR-to-fan curve:
     - **`< MinHR`:** Cyan (cool / idle effort)
     - **Lower ramp (`MinHR` .. midpoint):** Green
     - **Upper ramp (midpoint .. `MaxHR`):** Amber
     - **`≥ MaxHR`:** Red
   - Fan `%` arc spans **`0–100%`** with a cool-blue → cyan → teal/mint ramp (muted slate when `STOPPED`).
4. **Full-screen priority overlay stack (strict precedence):**
   1. **OTA Flashing:** Progress ring (`xx%`), state text (`DOWNLOADING` / `FLASHING` / `VERIFYING`), and `DO NOT UNPLUG` warning.
   2. **Boot Splash (~1.5s):** `opendraft` branding and firmware version.
   3. **Wi-Fi AP / Fallback Setup:** AP `SSID` (e.g., `opendraft`) and `192.168.4.1` so setup works without looking up docs (shown when AP is active and fan is stopped).
   4. **`STOPPED` Standby:** Muted ring with live BPM (or `---` / `SEARCHING`) and prominent `STOPPED` badge.
   5. **Ride Carousel:** Swapping View 1 (`HR`) ↔ View 2 (`FAN`) when fan is running (`AUTO` / `MANUAL`).
   6. **Idle Sleep:** `DISPOFF` / `SLPIN` pixel blanking after `idleSleepSec` (default `300s`, only when `STOPPED` and no HR strap is locked); wakes immediately on HR lock, fan start, or HTTP/WebUI activity.
5. **Isolated NVS config (`od_disp`) & WebUI API (`GET`/`POST /api/display`):**
   - `swapIntervalSec`: default `4`, allowed `0` (pin view) or `2–30` seconds.
   - `pinnedView`: `"hr"` | `"fan"` (used when `swapIntervalSec == 0`).
   - `rotation`: `0` | `90` | `180` | `270` degrees (forgiving physical lid mounting).
   - `idleSleepSec`: default `300`, allowed `0` (disabled) or `30–3600` seconds.
   - Stored in its own NVS namespace **`od_disp`** — untouched by holding `BOOT` (`GPIO9`) for 5s (which resets **only** `od_wifi`).

## Consequences

### Positive
- Large, high-contrast digits stay legible from 1–2 m on a 1.28" screen while keeping the secondary metric always visible in the bottom pill.
- Smoothed-HR arc dot makes `Feature 003`'s rolling 80th-percentile lag immediately intuitive during intervals.
- Zero extra HR zone configuration required — changing `MinHR`/`MaxHR` updates the gauge automatically.
- Full-screen Wi-Fi AP and OTA overlays remove guesswork during first boot and firmware updates.
- Software rotation removes strict physical orientation constraints when cutting the enclosure lid.

### Negative / Tradeoffs
- Riders glancing at the display may wait up to `swapIntervalSec` (default `4s`) for the other metric to become the hero gauge (mitigated by the always-visible secondary pill and `swapIntervalSec == 0` pinning).
- Adds a small `od_disp` NVS namespace and one extra WebUI API endpoint (`GET`/`POST /api/display`).

### Risks
- **Overlay churn during flaky Wi-Fi fallback:** Mitigated by keeping the `Wi-Fi AP Setup` overlay active only when the fan is `STOPPED` and prioritizing live riding feedback whenever the fan is running.

## Alternatives Considered

- **Pure alternating single-metric views (no secondary pill):** Slightly less visual clutter, but forces waiting for the swap just to read the other metric.
- **Static dual concentric rings (no swapping):** Shows both metrics simultaneously, but shrinks typography and clutters a 1.28" round screen.
- **Fixed 5-zone physiological HR scale (60–200 bpm):** Decoupled from the fan curve, forcing users to configure duplicate zone thresholds in the WebUI.
- **Hardcoded firmware defaults (`4s`, `0°`, `300s`):** Simpler v1, but loses forgiving lid-mount rotation and user preference tuning.

## References

- [Feature 003: HR Control Loop & Percentile Window](../features/003-hr-control-loop-and-percentile.md)
- [Feature 006: Round 1.28" GC9A01 TFT Status Display](../features/006-tft-status-display.md)
- [ADR-0001: GC9A01 Zero-Dependency Tile Renderer & Native ESP-IDF SPI2 Driver](0001-gc9a01-tile-renderer-and-native-spi2-driver.md)
