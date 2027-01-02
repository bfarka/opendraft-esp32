# 0004: Custom `100 × 80 mm` KiCad Carrier PCB (Optional Alternative to Perfboard)

- **Status:** Accepted
- **Date:** 2027-01-02

## Context

The baseline `UP 1160EP2` (`160 × 100 mm`) double-sided perfboard build works cleanly for prototyping, but requires manually scraping/drilling copper pads around the `Mean Well IRM-05-5` AC pins, hand-routing all point-to-point UART/SPI2/power wires, and takes more enclosure space than necessary.

Users who prefer a cleaner, repeatable build want an optional fabricated **carrier PCB** (e.g., via JLCPCB PCBA) that keeps the exact same off-board 230V AC load architecture, socketed dual-MCU flash safety, and `GC9A01` TFT wiring.

## Decision

1. **Add an optional `100 × 80 mm` 2-layer KiCad 10 carrier PCB in `hardware/pcb/`:**
   - Fits JLCPCB's lowest-cost `≤ 100 × 100 mm` tier while cutting PCB area by ~50% vs. `160 × 100 mm` perfboard.
   - Generated reproducibly via `hardware/pcb/generate_carrier_pcb.py` using KiCad 10's `pcbnew` API and official installed `.pretty` footprints, verified with `kicad-cli` (**0 ERC errors, 0 DRC errors, 0 unconnected pads**).
   - Ready-to-upload fabrication outputs committed under `hardware/pcb/fab/` (`opendraft-carrier-gerbers.zip`, `bom_jlcpcb.csv`, `cpl_jlcpcb.csv`).
2. **AC–DC isolation on the carrier PCB:**
   - Includes `Mean Well IRM-05-5` (`PS1`, marked DNP for simple hand-soldering) + `KF128-5.08-2P` 300V AC input screw terminal (`J_AC`).
   - Separates the AC corner from the DC zone with a **`2.0 mm` wide L-shaped milled `Edge.Cuts` isolation slot**, zero copper pour on both layers across the entire AC corner, and bold `230V AC! HAZARD` silkscreen.
   - Keeps high-current AC fan load (`T2A` fuse, `5× WAGO 221-413`, `1001-0001` dimmer, external RC snubber) strictly **off-board**.
3. **Connectors, RF keepouts & safety conveniences:**
   - Keyed vertical **`JST-XH` (`2.50 mm`)** connectors for Dimmer (`J_DIMMER`, 4-pin) and `GC9A01` TFT lid harness (`J_TFT`, 7-pin).
   - `JP_TFT_VCC` 3-pad solder jumper **pre-bridged `1–2` (`3V3` default)**; cut/bridge `2–3` (`+5V`) only after multimeter verification.
   - Unpopulated `J_SPARE` (`1×4` pads: `GPIO23`, `GPIO14`, `3V3`, `GND`) for optional future backlight MOSFET or button.
   - Both `ESP32-C6` and `XIAO nRF52840` antennas face the top outer board edge over **copper-free RF keepout zones** on both `F.Cu` and `B.Cu`.
   - `XIAO` Pin 12 (`3V3`) intentionally left **NC** so its onboard 3.3V LDO never fights `ESP32-C6`'s 3.3V LDO.

## Consequences

### Positive
- Smaller, cleaner, repeatable assembly with factory-milled AC–DC air gaps instead of hand-scraped perfboard pads.
- Polarity-safe keyed `JST-XH` cables for both the dimmer logic and lid-mounted TFT.
- Zero changes required to firmware, pinout, or feature specs (`001`–`006`).
- Automated KiCad 10 ERC/DRC checks eliminate point-to-point wiring mistakes.

### Negative / Tradeoffs
- Adds a small PCB fabrication/shipping cost (~€15 bare or ~€30–50 PCBA) compared to off-the-shelf perfboard.
- Female socket header LCSC part numbers vary in real-time stock and should be confirmed at JLCPCB checkout.

### Risks
- **Mechanical fit or module pinout variance:** Mitigated by committing official KiCad footprints, clearly labeling `+5V`/`GND`/`AC L`/`AC N` on silkscreen, and requiring a **1:1 scale paper printout check** before ordering or soldering.

## Alternatives Considered

- **5V DC-only carrier PCB (no `IRM-05-5` on board):** Eliminates mains from the PCB, but adds extra loose PSU mounting and wiring inside the enclosure; milled `2 mm` slots with `≥ 8–10 mm` clearances make the integrated `IRM-05-5` cleaner.
- **Full `160 × 100 mm` PCB:** Unnecessarily large and exceeds JLCPCB's cheapest `100 × 100 mm` tier.
- **Bare 2.54 mm male Dupont headers:** Cheaper, but lacks keying/retention against accidental reversed plug-ins.

## References

- [Carrier PCB Ordering Guide & Specs](../../hardware/pcb/README.md)
- [Hardware & Wiring Guide](../hardware/esp32-c6-ac-dimmer-wiring.md)
- [ADR-0003: 7-Pin GC9A01 Wiring, Power Safety & DC-Zone Enclosure Isolation](0003-gc9a01-wiring-and-enclosure-safety-isolation.md)
