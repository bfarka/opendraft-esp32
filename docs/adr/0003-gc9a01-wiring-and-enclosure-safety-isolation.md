# 0003: 7-Pin GC9A01 Wiring, Power Safety & DC-Zone Enclosure Isolation

- **Status:** Accepted
- **Date:** 2026-12-31

## Context

`opendraft-esp32` houses lethal **230V AC mains** (inline fuse, WAGO blocks, `Mean Well IRM-05-5` AC pins, and `1001-0001` AC TRIAC dimmer) alongside strictly **3.3V, non-5V-tolerant** dual MCUs (`ESP32-C6-DevKitM-1-N4` and `Seeed Studio XIAO nRF52840`). Adding a user-facing lid-mounted **7-pin 1.28" round `GC9A01` IPS TFT** (`RST, CS, DC, SDA, SCL, GND, VCC` — no `BLK` pin) raises constraints around:

- Pin conflicts with existing peripherals and ESP32-C6 strapping pins.
- Logic-level safety (`3.3V` vs `5V` `VCC`).
- Power budget on the `IRM-05-5` (`5V / 1 A = 5 W`).
- Maintaining galvanic isolation and ≥ 6.4–8 mm creepage/clearance from 230V AC parts.
- Preserving safe lift-to-flash USB-C ergonomics (never connecting USB-C while mains is energized).

## Decision

1. **Contiguous non-strapping `J3` `SPI2` pin assignment (via GPIO Matrix):**
   - `SCL` (SPI `SCK`) → `J3-9` (`GPIO18`)
   - `SDA` (SPI `MOSI`) → `J3-8` (`GPIO19`)
   - `DC` (Data/Cmd) → `J3-7` (`GPIO20`)
   - `CS` (Chip Select) → `J3-6` (`GPIO21`)
   - `RST` (Reset) → `J3-5` (`GPIO22`)
   - `GND` → `J3-1` or `J3-12` (`GND`)
   - Keeps strapping pins (`GPIO4`, `GPIO5`, `GPIO8`, `GPIO9`, `GPIO15`), `UART0` (`GPIO16`/`GPIO17`), `UART1` ANT+ bridge (`GPIO2`/`GPIO3`), Dimmer (`GPIO6`/`GPIO7`), and native USB (`GPIO12`/`GPIO13`) completely untouched.
   - Leaves **`GPIO23` (`J3-4`)** free/reserved for an optional future backlight MOSFET switch and **`GPIO14` (`J1-12`)** free for an optional future tactile button.
2. **Power `VCC` from `3V3` (`J1-1`) by default:**
   - Typical `GC9A01` module draw is ~25–45 mA, leaving ample headroom on both the `IRM-05-5` (5 W) and the `ESP32-C6-DevKitM-1`'s onboard 3.3V LDO.
   - Guaranteeing `VCC = 3.3V` prevents any display-side pull-up from exceeding 3.3V on `ESP32-C6` GPIOs.
   - Feeding `VCC` from the `+5V` rail is permitted **only** if the display looks dim at 3.3V **and** a multimeter confirms an onboard 3.3V LDO with no logic pin rising above 3.3V.
3. **Accept the 7-pin breakout's lack of a `BLK` pin in v1:**
   - Backlight LEDs stay powered whenever `VCC` is present; firmware idle sleep blanks pixels via `DISPOFF` / `SLPIN`.
   - No extra transistor/MOSFET or physical button is added to the baseline BOM/wiring.
4. **DC-zone lid mounting & detachable harness:**
   - Mount the TFT in the enclosure lid **strictly over the low-voltage DC half** (above the perfboard — never over the `1001-0001` dimmer, WAGO blocks, fuse, or `IRM-05-5` AC pins).
   - Use **nylon M2/M2.5 standoffs/screws** and insulating backing behind the display PCB.
   - Use a **detachable 7-pin Dupont / JST-PH cable harness** routed strictly inside the DC zone (≥ 6.4–8 mm from AC conductors) so the lid opens cleanly and both socketed MCUs lift out easily for safe USB-C flashing.

## Consequences

### Positive
- Zero pin conflicts, zero strapping-pin risk, and strictly 3.3V write-only SPI (no `MISO` line driving back into the MCU).
- Simple baseline BOM with no extra active switching parts or enclosure cutouts for buttons.
- Preserves full 230V AC ↔ DC isolation and safe lift-to-flash workflow.

### Negative / Tradeoffs
- Backlight LEDs emit a faint dark-gray glow during idle sleep (`DISPOFF`/`SLPIN`) when mains is plugged in.
- Users cannot manually swap/pin views via a physical button on the enclosure (done via WebUI `/api/display` instead).

### Risks
- **Display PCB shifting or touching AC parts inside enclosure:** Mitigated by rigid nylon M2/M2.5 standoffs, rear insulating backing, DC-half-only placement, and unpowered continuity/clearance inspection during commissioning.
- **Accidental 5V back-feed onto `ESP32-C6` GPIOs:** Mitigated by defaulting `VCC` to `3V3` (`J1-1`) and documenting the multimeter gate before ever using `+5V`.

## Alternatives Considered

- **Adding a MOSFET backlight power switch on `GPIO23` (`J3-4`) in v1:** Enables true 0 mA backlight-off sleep, but adds extra discrete components and wiring complexity; deferred since `GPIO23` remains free.
- **Adding a physical tactile button on `GPIO14` (`J1-12`) in v1:** Enables physical view toggling or fan start/stop, but adds an extra enclosure cutout and wiring; deferred since `GPIO14` remains free.
- **8-pin `GC9A01` variant with `BLK` pin:** Allows native PWM backlight dimming, but the user already selected the 7-pin breakout.

## References

- [Hardware & Wiring Guide](../hardware/esp32-c6-ac-dimmer-wiring.md)
- [Wiring Schematic SVG](../hardware/esp32-c6-ac-dimmer-wiring.svg)
- [Physical Layout SVG](../hardware/esp32-c6-ac-dimmer-layout.svg)
- [Feature 006: Round 1.28" GC9A01 TFT Status Display](../features/006-tft-status-display.md)
