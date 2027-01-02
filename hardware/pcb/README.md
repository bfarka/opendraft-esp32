# `opendraft-esp32` Carrier PCB (`100 × 80 mm`, Rev 1.0)

Optional custom 2-layer KiCad 10 carrier PCB replacing the `UP 1160EP2` (`160 × 100 mm`) perfboard with factory-milled AC–DC isolation slots, copper-free 2.4 GHz RF keepout zones, keyed `JST-XH` harness headers, and a clean socketed layout for **`ESP32-C6-DevKitM-1-N4`** + **`Seeed Studio XIAO nRF52840`**.

> [!CAUTION]
> **230V AC Mains & Pre-Order Safety**
>
> - The bottom-left corner (`J_AC` + `PS1` AC pins) carries **lethal 230V AC mains electricity**. High-current fan load wiring (`T2A 250V` fuse, `5× WAGO 221-413`, `1001-0001` dimmer, and external RC snubber) stays **off-board**.
> - **Print the layout at 1:1 scale on paper and physically test-fit** your `ESP32-C6-DevKitM-1`, `XIAO nRF52840`, and `Mean Well IRM-05-5` (especially confirming `+V` / `-V` markings on the module body) **before ordering or soldering**.
> - **Never connect USB-C or SWD while 230V AC mains is energized.** Always unplug mains and lift both socketed MCUs out of their headers to flash.

---

## Files in This Directory

| File | Description |
| --- | --- |
| `opendraft-carrier.kicad_pro` | KiCad 10 project (`Default`, `Power`, `Mains230V` netclasses & DRC rules) |
| `opendraft-carrier.kicad_sch` | Complete schematic (**0 ERC errors**) |
| `opendraft-carrier.kicad_pcb` | Routed 2-layer `100 × 80 mm` PCB with filled `GND` plane & milled L-slot (**0 DRC errors, 0 unconnected pads**) |
| `generate_carrier_pcb.py` | Reproducible Python generator using KiCad 10's `pcbnew` API & official `.pretty` libraries |
| `fab/opendraft-carrier-gerbers.zip` | Ready-to-upload Gerbers + Excellon drill files (`PTH` + `NPTH`) |
| `fab/bom_jlcpcb.csv` | JLCPCB PCBA Bill of Materials (verified LCSC numbers) |
| `fab/cpl_jlcpcb.csv` | JLCPCB Pick-and-Place / Centroid file (origin = bottom-left) |

---

## Board Specifications

- **Dimensions:** `100.0 × 80.0 mm`, rounded `2 mm` corners (hits JLCPCB's cheapest `≤ 100 × 100 mm` tier)
- **Stackup:** 2-layer `1.6 mm` FR-4, `1 oz` copper, ENIG or HASL (Lead-Free)
- **Mounting:** `4×` M3 NPTH holes (`3.2 mm` drill) at `(5, 5)`, `(95, 5)`, `(5, 75)`, `(95, 75)` — use **nylon M3 standoffs**
- **Isolation:** `2.0 mm` wide L-shaped milled `Edge.Cuts` slot + bare copper-free bottom-left AC corner (`≥ 8–10 mm` AC–DC clearance)
- **RF Keepouts:** Both `ESP32-C6` and `XIAO nRF52840` antennas face the top outer edge over copper-free keepout rectangles on `F.Cu` and `B.Cu`
- **Power & Connectors:**
  - `J_AC` (`KF128-5.08-2P`, LCSC `C474952`): `230V AC` input (`L`/`N`) → `PS1` (`Mean Well IRM-05-5`, **DNP**)
  - `C1` (`100 µF 16V` SMD electrolytic, `C393789`) + `C2` (`100 nF 50V` 0805, `C49678`) across `+5V` / `GND`
  - `J_DIMMER` (`B4B-XH-A` 4-pin `JST-XH`, `C144395`): `1=+3V3`, `2=GND`, `3=Z-C (GPIO6)`, `4=PSM (GPIO7)`
  - `J_TFT` (`B7B-XH-A` 7-pin `JST-XH`, `C157916`): `1=VCC`, `2=GND`, `3=SCL (GPIO18)`, `4=SDA (GPIO19)`, `5=DC (GPIO20)`, `6=CS (GPIO21)`, `7=RST (GPIO22)`
  - `JP_TFT_VCC`: 3-pad solder jumper **pre-bridged `1–2` (`3V3` default)**; cut and bridge `2–3` (`+5V`) **only** after verifying TFT logic pins stay `≤ 3.3V`
  - `J_SPARE` (**DNP**, unpopulated `1×4` `2.54 mm` pads): `1=GPIO23`, `2=GPIO14`, `3=+3V3`, `4=GND`
  - **`XIAO` Pin 12 (`3V3`):** Intentionally left **NC** so it never fights the `ESP32-C6`'s onboard 3.3V LDO

---

## Ordering on JLCPCB (PCBA)

1. Upload **`fab/opendraft-carrier-gerbers.zip`** on [jlcpcb.com](https://jlcpcb.com).
   - Layers: `2`, Size: `100 × 80 mm`, Thickness: `1.6 mm`, Copper: `1 oz`.
   - Confirm in JLCPCB's Gerber viewer that the **L-shaped milled cutout** around the bottom-left AC corner renders clearly.
2. Enable **PCB Assembly** (`Economic`, `Top Side`) and upload:
   - BOM: **`fab/bom_jlcpcb.csv`**
   - CPL: **`fab/cpl_jlcpcb.csv`**
3. **Check two items during JLCPCB part selection:**
   - **`PS1` (`Mean Well IRM-05-5`):** Leave **unplaced (DNP)** — hand-solder its 4 sturdy THT pins at home (saves THT assembly fees).
   - **`J_ESP_L`/`J_ESP_R` (`1×15` `2.54 mm` female) & `J_XIAO_L`/`J_XIAO_R` (`1×7` `2.54 mm` female):** Select in-stock single-row vertical `2.54 mm` female socket headers in JLCPCB's live search (or leave DNP and solder standard break-away female headers yourself).
4. **Alternative — Bare PCB only (`~€2 + shipping`):** Skip PCB Assembly and solder the chunky through-hole headers, `JST-XH` sockets, `J_AC`, and `IRM-05-5` yourself (~10–15 min).

---

## Regenerating & Re-Verifying Locally

Requires KiCad 10 installed at `/Applications/KiCad/KiCad.app`:

```bash
/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3 \
  hardware/pcb/generate_carrier_pcb.py

/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli sch erc \
  --severity-error --exit-code-violations hardware/pcb/opendraft-carrier.kicad_sch

/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli pcb drc \
  --severity-error --exit-code-violations --refill-zones --save-board \
  hardware/pcb/opendraft-carrier.kicad_pcb
```

---

## Related Documentation

- [ADR-0004: Custom `100 × 80 mm` KiCad Carrier PCB](../../docs/adr/0004-custom-carrier-pcb-100x80mm.md)
- [Hardware & Wiring Guide](../../docs/hardware/esp32-c6-ac-dimmer-wiring.md)
- [User Guide](../../docs/USER_GUIDE.md)
