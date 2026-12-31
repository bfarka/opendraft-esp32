# 006: Round 1.28" GC9A01 TFT Status Display

- **Status:** Draft
- **Created:** 2026-12-30
- **Updated:** 2026-12-31

## Problem

While riding indoors, riders want to glance at the enclosure to see live heart rate (BPM), current fan speed (`%`), operating mode (`AUTO`/`MANUAL`/`STOPPED`), smoothed-HR tracking against the fan curve, and Wi-Fi/OTA status without unlocking a phone or opening the WebUI.

## User Story

As an indoor cyclist, I want a lid-mounted 1.28" round 240×240 IPS TFT display (`GC9A01`) on `opendraft-esp32` that automatically swaps between crisp **270° HR and Fan `%` sport gauges** (keeping the secondary metric visible in a bottom pill) and shows clear full-screen overlays for boot, Wi-Fi setup, standby, and OTA updates.

## Acceptance Criteria

### Hardware & Transport
- [ ] Implement an `ESP32-C6` `GC9A01` 4-wire write-only SPI driver using native ESP-IDF `driver/spi_master.h` (`SPI2_HOST`, DMA enabled, up to 40 MHz) via the GPIO Matrix on contiguous non-strapping header `J3` pins ([ADR-0003](../adr/0003-gc9a01-wiring-and-enclosure-safety-isolation.md)):
  - `SCL` (`SCK`): `GPIO18` (`J3-9`)
  - `SDA` (`MOSI`): `GPIO19` (`J3-8`)
  - `DC` (Data/Cmd): `GPIO20` (`J3-7`)
  - `CS` (Chip Select): `GPIO21` (`J3-6`)
  - `RST` (Reset): `GPIO22` (`J3-5`)
  - `GND`: `J3-1` or `J3-12`
  - `VCC`: `J1-1` (`3V3`) default (`+5V` only after multimeter verification of onboard 3.3V LDO & SPI pins ≤ 3.3V)
- [ ] Use non-blocking DMA-queued SPI2 transfers without disabling global interrupts so `GPIO6` (`Z-C`) / `GPIO7` (`PSM`) AC TRIAC phase-cut timing is unaffected ([ADR-0001](../adr/0001-gc9a01-tile-renderer-and-native-spi2-driver.md)).
- [ ] Degrade gracefully (no boot hang, panic, or log spam) if the display module is absent or unplugged.

### Memory & Pure C++17 Renderer
- [ ] Zero third-party Arduino GFX libraries (`LVGL`, `LovyanGFX`, `Arduino_GFX` excluded — see [ADR-0001](../adr/0001-gc9a01-tile-renderer-and-native-spi2-driver.md)).
- [ ] **No full 240×240 RGB565 framebuffer** (115.2 KB would starve Wi-Fi + HTTPS OTA TLS SRAM). Render into a static **`240 × 16 px` RGB565 DMA band buffer (`7,680 bytes`)** with dirty-band tracking and **zero heap allocation** in `loop()`.
- [ ] Unit-test `DisplayConfig`, `DisplayStateMachine`, and `DisplayRenderer` (including deterministic pixel/CRC32 snapshot assertions) on `native` with Unity + ASan/UBSan.

### Swapping 270° Sport Gauge Carousel & Overlays
- [ ] Render **270° open-bottom Sport Arc Gauges** (`135°` → `405°`, 7:30 → 4:30 clock positions) that auto-swap every `swapIntervalSec` (default `4s`, configurable `2–30s` or `0` to pin a view — see [ADR-0002](../adr/0002-swapping-gauge-carousel-and-priority-overlays.md)):
  - **View 1 (`HR`):** Zone-colored 270° arc, small **white tick/dot on the arc** marking the 120s 80th-percentile smoothed HR (`Feature 003`), heart icon, large centered **live instantaneous BPM** (or `---` if unlocked), and compact **`FAN xx%`** secondary pill in the bottom opening.
  - **View 2 (`FAN`):** Cool-blue → cyan → teal 270° arc (`0–100%`), fan icon, large centered **fan speed `%`**, mode badge (`AUTO` / `MANUAL`), and compact **`xxx BPM`** secondary pill in the bottom opening.
- [ ] **`MANUAL` + no HR strap rule:** When running in `MANUAL` mode without a locked ANT+ strap (`SEARCHING` / `LOST`), stay pinned on **View 2 (`FAN`)** with a small **`NO HR`** pill, and resume swapping automatically once a strap locks.
- [ ] Derive **HR gauge scale and colors automatically from `MinHR` / `MaxHR`** (zero duplicate zone config).
- [ ] Enforce the strict full-screen **priority overlay stack**:
  1. `OTA Flashing` (`xx%` progress ring + state + `DO NOT UNPLUG`)
  2. `Boot Splash` (`opendraft` + firmware version, ~1.5s)
  3. `Wi-Fi AP / Fallback Setup` (`SSID` + `192.168.4.1`, while stopped)
  4. `STOPPED Standby` (muted ring, live BPM or `---`/`SEARCHING`, prominent `STOPPED` badge)
  5. `Ride Carousel` (View 1 `HR` ↔ View 2 `FAN`)
  6. `Idle Sleep` (`DISPOFF` / `SLPIN` pixel blanking after `idleSleepSec`, noting 7-pin breakouts without `BLK` keep backlight LEDs dimly lit while powered).

### Configuration & WebUI API
- [ ] Persist display settings in isolated NVS namespace **`od_disp`** (untouched by holding `BOOT` / `GPIO9` for 5s, which resets only `od_wifi`).
- [ ] Expose `GET /api/display` and `POST /api/display` for WebUI configuration (see contract below).

## Visual State Machine & Overlay Priority

```mermaid
stateDiagram-v2
    [*] --> BootSplash: Power on (1.5s)
    BootSplash --> OtaOverlay: OTA flashing active
    BootSplash --> WifiApOverlay: AP / Fallback AP active (stopped)
    BootSplash --> StoppedStandby: Fan STOPPED
    BootSplash --> RideCarousel: Fan RUNNING

    state RideCarousel {
        [*] --> ViewFan: MANUAL + No HR
        [*] --> ViewHR: HR Locked
        ViewHR --> ViewFan: every swapIntervalSec (default 4s)
        ViewFan --> ViewHR: every swapIntervalSec (if HR locked or AUTO)
    }

    StoppedStandby --> IdleSleep: idleSleepSec elapsed (no HR & stopped)
    IdleSleep --> StoppedStandby: HR detected or UI activity
    IdleSleep --> RideCarousel: Fan started

    RideCarousel --> OtaOverlay: OTA start (interlocked to stopped)
    StoppedStandby --> OtaOverlay: OTA flashing
    WifiApOverlay --> OtaOverlay: Manual OTA upload
    OtaOverlay --> [*]: Reboot
```

## Gauge Geometry & Curve-Derived Colors

### 270° Open-Bottom Sport Arc Geometry (240×240 px)

- **Center:** `(120, 120)`, outer radius `≈ 108 px`, arc stroke width `≈ 16 px` with rounded end caps.
- **Sweep:** `135°` (7:30 clock, bottom-left) clockwise to `405°` / `45°` (4:30 clock, bottom-right), leaving a `90°` bottom opening for the secondary pill (`FAN 72%` or `148 BPM`).
- **Hero stack:** Small icon above center (`y ≈ 62`), large centered numeric readout (`y ≈ 120`), unit/mode caption (`y ≈ 158`), secondary pill centered in bottom gap (`y ≈ 196`).
- **Smoothed-HR marker (View 1 only):** Small white tick/dot (`r ≈ 5 px` with dark halo) placed along the 270° arc at the angle corresponding to the 120s 80th-percentile smoothed HR (`Feature 003`).

### Color Mapping Table

| Metric / State | Scale | Zone / Condition | Color |
| --- | --- | --- | --- |
| **HR (`View 1`)** | `[MinHR − 30 .. MaxHR + 15]` (clamped `[40 .. 220]`; default `90 .. 180` bpm) | `< MinHR` | **Cyan** (cool / below ramp) |
| | | `MinHR .. midpoint` | **Green** (lower ramp) |
| | | `midpoint .. MaxHR` | **Amber** (upper ramp) |
| | | `≥ MaxHR` | **Red** (max effort) |
| | | `SEARCHING` / `LOST` | Muted slate track + `---` |
| **Fan `%` (`View 2`)** | `0 .. 100%` | `0%` / `STOPPED` | Muted slate |
| | | `1 .. 39%` | Cool blue |
| | | `40 .. 74%` | Cyan |
| | | `75 .. 100%` | Teal / mint |
| **OTA Overlay** | `0 .. 100%` | Downloading / Flashing / Verifying | Purple / cyan ring + amber warning |

## NVS (`od_disp`) & HTTP API Contract

| Field | Type | Default | Validation | Description |
| --- | --- | --- | --- | --- |
| `swapIntervalSec` | `uint8_t` | `4` | `0` or `2..30` | Seconds between HR ↔ Fan swaps (`0` = pin view) |
| `pinnedView` | `string` | `"hr"` | `"hr"` \| `"fan"` | Active view when `swapIntervalSec == 0` |
| `rotation` | `uint16_t` | `0` | `0` \| `90` \| `180` \| `270` | Hardware `MADCTL` orientation for lid mounting |
| `idleSleepSec` | `uint16_t` | `300` | `0` or `30..3600` | Seconds before `DISPOFF`/`SLPIN` (`0` = disabled) |

- **`GET /api/display`** — Returns current JSON config object plus `activeOverlay` / `activeView` diagnostics.
- **`POST /api/display`** — Validates, applies immediately (including rotation/swap changes), and persists to NVS namespace **`od_disp`**.

## Design & Architecture

- **Pure C++17 Domain Library (`lib/display/`, zero Arduino/ESP-IDF headers, zero heap):**
  - `DisplayConfig` — struct, defaults, validation, JSON encode/decode helpers, `DisplayConfigStore` interface.
  - `DisplayStateMachine` — overlay priority stack, boot splash timer, `4s` carousel swap timer, `MANUAL`+no-HR pinning, and idle sleep transitions.
  - `DisplayRenderer` — horizontal `240 × 16 px` RGB565 band renderer (`7,680 bytes`), dirty-band tracker, fixed-point/LUT 270° arc rasterizer, compact bitmap digits/icons, smoothed-HR arc dot, and rounded pill primitives.
- **ESP32-C6 Hardware Adapters (`src/`):**
  - `NvsDisplayConfigStore` backed by `Preferences` (`"od_disp"`).
  - `Gc9a01SpiDriver` wrapping native ESP-IDF `driver/spi_master.h` (`SPI2_HOST`, write-only, DMA).
  - `DisplayManager` wiring snapshots from `ControlLoop` / `WifiManager` / `OtaManager` into `DisplayStateMachine` + `DisplayRenderer` on a ~1–2 Hz cadence inside `loop()` (no `delay()`).
- **Physical wiring & enclosure safety:** Lid-mounted strictly over the low-voltage DC half of the enclosure on nylon M2/M2.5 standoffs with rear insulation and a detachable 7-pin Dupont/JST-PH cable harness. See [`docs/hardware/esp32-c6-ac-dimmer-wiring.md`](../hardware/esp32-c6-ac-dimmer-wiring.md).

## Out of Scope

- Capacitive or resistive touch input.
- High-FPS animations or scrolling historical graphs.
- Full-screen 240×240 RGB565 framebuffer allocation in SRAM.
- Third-party Arduino graphics frameworks (`LVGL`, `LovyanGFX`, `Arduino_GFX`).
- Hardware MOSFET backlight switch (`GPIO23`/`J3-4` reserved) or physical enclosure button (`GPIO14`/`J1-12` free) in v1.
- Mounting the display or routing its cable over the 230V AC half of the enclosure.

## References

- [ADR-0001: GC9A01 Zero-Dependency Tile Renderer & Native ESP-IDF SPI2 Driver](../adr/0001-gc9a01-tile-renderer-and-native-spi2-driver.md)
- [ADR-0002: Swapping 270° Gauge Carousel, Curve-Derived Zones & Priority Overlays](../adr/0002-swapping-gauge-carousel-and-priority-overlays.md)
- [ADR-0003: 7-Pin GC9A01 Wiring, Power Safety & DC-Zone Enclosure Isolation](../adr/0003-gc9a01-wiring-and-enclosure-safety-isolation.md)
- [Feature 003: HR Control Loop & Percentile Window](003-hr-control-loop-and-percentile.md)
- [Hardware & Wiring Guide](../hardware/esp32-c6-ac-dimmer-wiring.md)
