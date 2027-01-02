# Hardware & Wiring Guide: ESP32-C6 + XIAO nRF52840 + IRM-05-5 + AC TRIAC Dimmer + GC9A01 TFT

This guide documents the reference dual-MCU hardware assembly and wiring for `opendraft-esp32` targeting **ANT+-only heart rate monitoring**, **230V AC, 50 Hz** standard indoor fans (~30–100 W inductive loads), and an optional lid-mounted **1.28" round 240×240 IPS TFT status display (`GC9A01`)**.

> [!CAUTION]
> **LETHAL MAINS VOLTAGE — READ BEFORE BUILDING**
>
> - Working with **230V AC mains electricity** is **extremely dangerous and potentially lethal**. All mains wiring, enclosure assembly, fusing, and strain relief must only be performed by a **qualified, licensed electrician** in accordance with local electrical codes (e.g., VDE / IEC).
> - **NEVER connect USB-C to the `ESP32-C6` or `XIAO nRF52840` (or attach an SWD probe) while 230V AC mains is energized.** Always unplug the mains cord and lift the socketed boards out of their female headers before flashing or debugging.
> - **Motor compatibility:** Leading-edge TRIAC phase-cut dimming is only compatible with simple **inductive AC fan motors** (shaded-pole / PSC / universal AC motors). Do **not** connect BLDC, inverter, electronically commutated (EC), or smart-controller fans with integrated power supplies.
> - **Never connect AC Protective Earth (`PE`) to DC `GND`.**
> - **NO WARRANTY / NO LIABILITY:** Provided "AS IS" under the [MIT License](../../LICENSE). You build and operate this hardware at your own sole risk.

---

## 1. Visual Overview

### Authoritative Wiring Schematic (Exact Pin Reference)

> Use the vector schematic and wiring tables below as the **authoritative electrical reference**.

![ESP32-C6 AC TRIAC Dimmer Wiring Schematic](esp32-c6-ac-dimmer-wiring.svg)

### Physical Enclosure & Perfboard Layout

> *Top-down physical arrangement showing the off-perfboard 230V AC load path (`T2A` fuse, 5× `WAGO 221-413` blocks, `1001-0001` dimmer on nylon standoffs, encapsulated external RC snubber parallel to the fan) separated from the `UP 1160EP2` perfboard (`IRM-05-5` with copper-free AC clearance zone + socketed `XIAO nRF52840` + socketed `ESP32-C6-DevKitM-1-N4`) and the lid-mounted `1.28" GC9A01 TFT` over the DC half. Refer to the wiring schematic above and tables below for exact pin numbers.*

![Physical Enclosure & Perfboard Assembly Layout](esp32-c6-ac-dimmer-layout.svg)

---

## 2. Bill of Materials (BOM)

### Core Ordered Components

| Qty | Part | Purpose | Notes |
| --- | --- | --- | --- |
| 1 | **`Seeed Studio XIAO nRF52840`** (`BT5.0, ohne Header`) | Dedicated ANT+ HRM receiver coprocessor | Native 2.4 GHz ANT+ radio + onboard 32.768 kHz crystal; 3.3V UART bridge to `ESP32-C6` |
| 1 | **`ESP32-C6-DevKitM-1-N4`** (`ESP32-C6-MINI-1/U`) | Main MCU (Wi-Fi, WebUI, NVS, control loop, dimmer) | Uses onboard RGB status LED (`GPIO8`) |
| 1 | **`Mean Well IRM-05-5`** | 85–305V AC → 5V DC / 1 A power supply | Class II encapsulated PCB module (5 W) |
| 1 | **1ch AC Light & Motor Dimmer (`1001-0001`)** | Opto-isolated AC TRIAC phase-cut dimmer | RobotDyn-style `BTA16` + internal snubber, `Z-C` + `PSM`, 3.3V/5V logic |
| 1 | **External RC Snubber (2-wire, encapsulated)** | Damps inductive fan switching transients, `dV/dt` ringing & EMI | Wired parallel across fan (`LOAD L–N`); e.g., Shelly RC Snubber or potted `0.1 µF X2 + 100 Ω` (`≥ 250V AC`, non-polarized flying leads) |
| 1 | **1.28" Round 240×240 IPS TFT Display (`GC9A01`, 7-pin SPI)** | Lid-mounted live status display (swapping 270° HR & Fan `%` gauges, overlays) | 7-pin header (`RST, CS, DC, SDA, SCL, GND, VCC`; no `BLK` pin), ~25–45 mA. Software rotation (`0°/90°/180°/270°`). *(Often listed as `0.28"` due to Amazon title typos.)* |
| 1 | **`UP 1160EP2` (160 × 100 mm)** | Double-sided epoxy perfboard | Carries `IRM-05-5` + socketed `XIAO nRF52840` + socketed `ESP32-C6` |

### Recommended Safety & Mechanical Components

| Qty | Part | Purpose |
| --- | --- | --- |
| 1 | **Inline Fuse `T2A 250V` (5×20 mm slow-blow) + enclosed holder** | Primary overcurrent protection on Mains `L` before splitting |
| 1 | **MOV varistor (optional), e.g. `S10K275` / `S10K300`** | Surge/transient clamping across `L–N` downstream of the fuse |
| 5 | **WAGO 221-413 lever connectors** (+ bootlace ferrules for stranded wires) | Off-perfboard 230V AC distribution: `3×` Mains (`L`, `N`, `PE`) + `2×` Load (`LOAD L`, `LOAD N` joining Dimmer, Fan & RC Snubber) |
| 2 | **2.54 mm female pin headers** (matching `ESP32-C6` `J1` / `J3`) | Sockets `ESP32-C6-DevKitM-1` for safe removal before USB-C flashing |
| 2 | **2.54 mm male header strips (`1×7` ×2) + female headers (`1×7` ×2)** | Soldered onto `XIAO nRF52840` ("ohne Header") so it is socketed for USB-C flashing / bottom-pad SWD recovery |
| 1 set | **`100 µF` electrolytic + `100 nF` ceramic capacitors (optional)** | Local decoupling across 5V–GND rail near `ESP32-C6` |
| 1 | **Insulated flame-retardant enclosure (IP20+ or better)** | Prevents accidental touch of 230V AC parts |
| 2 | **Cable glands / strain reliefs** | Secures incoming mains cord and outgoing fan cord |
| 1 set | **Nylon M3 standoffs & screws** | Non-conductive mounting for perfboard and dimmer PCB |
| 1 | **7-pin detachable Dupont / JST-PH cable harness** | Connects lid-mounted `GC9A01` TFT to `ESP32-C6` DC headers | Lets lid open cleanly & boards lift out for flashing |
| 1 set | **Nylon M2/M2.5 standoffs & insulating backing** | Non-conductive mounting and rear insulation for the lid-mounted `GC9A01` TFT PCB |

---

## 3. Wiring Tables

### 3.1 High-Voltage 230V AC Side (50 Hz — Off-Perfboard Load Distribution)

| Wire / Signal | Color (EU) | From | To | Notes |
| --- | --- | --- | --- | --- |
| **Mains Live (`L`)** | Brown | Mains plug `L` (via strain relief) | Inline Fuse `T2A 250V` → **WAGO `L`** | Fused before any split |
| **Mains Neutral (`N`)** | Blue | Mains plug `N` (via strain relief) | **WAGO `N`** | Shared AC reference |
| **Mains Earth (`PE`)** | Green/Yellow | Mains plug `PE` (via strain relief) | **WAGO `PE`** | Straight-through only |
| **Surge clamp (opt.)** | — | **WAGO `L`** (post-fuse) | **WAGO `N`** | `S10K275` or `S10K300` MOV |
| **PSU Live (`L`)** | Brown | **WAGO `L`** | `IRM-05-5` Pin 1 (`AC/L`) | Direct route to isolated AC corner of perfboard |
| **PSU Neutral (`N`)** | Blue | **WAGO `N`** | `IRM-05-5` Pin 2 (`AC/N`) | Keep ≥ 6.4 mm clearance from `L` and DC |
| **Dimmer Input (`L`)** | Brown | **WAGO `L`** | Dimmer `AC-IN (L)` | Keep off-perfboard |
| **Dimmer Input (`N`)** | Blue | **WAGO `N`** | Dimmer `AC-IN (N)` | Dimmer PCB internally bridges `N` to `LOAD (N)` for zero-cross detection |
| **Switched Load (`L`)** | Brown | Dimmer `LOAD (L)` | **`WAGO LOAD L`** | Phase-cut leading-edge output |
| **Load Neutral (`N`)** | Blue | Dimmer `LOAD (N)` | **`WAGO LOAD N`** | Continuous neutral pass-through |
| **Fan Live (`L`)** | Brown | **`WAGO LOAD L`** | Fan cable `L` | Switched phase-cut live to fan motor |
| **Fan Neutral (`N`)** | Blue | **`WAGO LOAD N`** | Fan cable `N` | Load neutral to fan motor |
| **RC Snubber (parallel)** | Insulated leads (non-polarized) | **`WAGO LOAD L`** | **`WAGO LOAD N`** | Encapsulated `0.1 µF X2 + 100 Ω` (`≥ 250V AC`) parallel to fan; damps inductive spikes & ringing (downstream of TRIAC — no off-state bleed through fan) |
| **Fan Earth (`PE`)** | Green/Yellow | **WAGO `PE`** | Fan cable `PE` | **Class I (Schuko):** connect straight-through. **Class II (Europlug):** omit `PE`. **Never tie to DC `GND`.** |

### 3.2 Low-Voltage DC Power & Logic Side (Galvanically Isolated)

| Wire / Signal | Color (SVG) | From | To | Notes |
| --- | --- | --- | --- | --- |
| **`+5V DC`** | Red | `IRM-05-5` Pin 4 (`+V`) | `ESP32-C6-DevKitM-1` **`J1-14 (5V)`** | Optional `100 µF` + `100 nF` decoupling to `GND` |
| **`+5V DC`** | Red | `IRM-05-5` Pin 4 (`+V`) | `XIAO nRF52840` **`5V` (`Pin 14 / VBUS`)** | Shared 5V DC rail |
| **`DC GND`** | Black | `IRM-05-5` Pin 3 (`-V`) | `ESP32-C6-DevKitM-1` **`J1-13` or `J1-15 (GND)`** | Common DC reference |
| **`DC GND`** | Black | `IRM-05-5` Pin 3 (`-V`) | `XIAO nRF52840` **`GND` (`Pin 13`)** | Common DC reference for UART |
| **`DC GND`** | Black | `ESP32-C6-DevKitM-1` **`GND`** | Dimmer **`GND`** | Low-voltage optocoupler return |
| **`UART RX` (HR in)** | Magenta | `XIAO nRF52840` **`D6` (`TX / P1.11`)** | `ESP32-C6-DevKitM-1` **`J1-3 (GPIO2 / UART1 RX)`** | Direct 3.3V TTL (`115200 8N1`), no level shifter |
| **`UART TX` (CMD out)** | Sky Blue | `ESP32-C6-DevKitM-1` **`J1-4 (GPIO3 / UART1 TX)`** | `XIAO nRF52840` **`D7` (`RX / P1.12`)** | Direct 3.3V TTL (`SET_ID,<id>\n`) |
| **`+3.3V Logic`** | Orange | `ESP32-C6-DevKitM-1` **`J1-1 (3V3)`** | Dimmer **`VCC`** | **CRITICAL: 3.3V ONLY — NOT 5V!** |
| **Zero-Cross (`Z-C`)** | Purple | Dimmer **`Z-C`** | `ESP32-C6-DevKitM-1` **`J1-10 (GPIO6)`** | Interrupt input (100 Hz pulses on 50 Hz mains) |
| **TRIAC Trigger (`PSM`)** | Teal | `ESP32-C6-DevKitM-1` **`J1-11 (GPIO7)`** | Dimmer **`PSM`** (or `PWM`) | Gate trigger output pulse after zero-cross delay |
| **TFT Power (`VCC`)** | Orange | `ESP32-C6-DevKitM-1` **`J1-1 (3V3)`** | `GC9A01` **`VCC`** | Recommended default (~25–45 mA). Optional `+5V` only after multimeter check (see note below) |
| **TFT Ground (`GND`)** | Black | `ESP32-C6-DevKitM-1` **`J3-1` or `J3-12 (GND)`** | `GC9A01` **`GND`** | Common DC reference |
| **TFT Clock (`SCL`)** | Indigo | `ESP32-C6-DevKitM-1` **`J3-9 (GPIO18)`** | `GC9A01` **`SCL`** | `SPI2` `SCK` (3.3V, write-only) |
| **TFT Data (`SDA`)** | Indigo | `ESP32-C6-DevKitM-1` **`J3-8 (GPIO19)`** | `GC9A01` **`SDA`** | `SPI2` `MOSI` (3.3V, write-only) |
| **TFT Data/Cmd (`DC`)** | Indigo | `ESP32-C6-DevKitM-1` **`J3-7 (GPIO20)`** | `GC9A01` **`DC`** | Command (`LOW`) / Data (`HIGH`) |
| **TFT Chip Sel (`CS`)** | Indigo | `ESP32-C6-DevKitM-1` **`J3-6 (GPIO21)`** | `GC9A01` **`CS`** | Active-low SPI chip select |
| **TFT Reset (`RST`)** | Indigo | `ESP32-C6-DevKitM-1` **`J3-5 (GPIO22)`** | `GC9A01` **`RST`** | Active-low hardware reset |
| **Status LED** | *(onboard)* | `ESP32-C6-DevKitM-1` **`J1-9 (GPIO8)`** | Onboard RGB LED | Reserved for firmware status; no external wiring |

> [!WARNING]
> **3.3V Logic ONLY on Both MCUs**
>
> - The dimmer module's zero-cross optocoupler pulls **`Z-C`** up to whatever voltage is connected to `VCC`. **ESP32-C6 GPIOs are NOT 5V-tolerant** — powering dimmer `VCC` from `5V` risks damaging `GPIO6` or the ESP32-C6 chip.
> - **`XIAO nRF52840` GPIOs are also strictly 3.3V (NOT 5V-tolerant)**, making the direct `D6`/`D7` ↔ `GPIO2`/`GPIO3` UART bridge electrically safe with no level shifter.
> - **7-pin `GC9A01` TFT notes:** Power `VCC` from **`3V3` (`J1-1`)** by default. Only switch `VCC` to the `IRM-05-5` **`+5V`** rail if the screen looks dim at 3.3V **and** a multimeter confirms an onboard 3.3V LDO with no logic pin rising above 3.3V. This 7-pin breakout has **no `BLK` pin**, so the backlight stays on whenever `VCC` is powered (optional future MOSFET power-switch control can use free **`J3-4 (GPIO23)`**).

### 3.3 Pin Selection Rationale (`ESP32-C6-DevKitM-1-N4` & `XIAO nRF52840`)

- **`ESP32-C6 GPIO2` (`J1-3`)** and **`GPIO3` (`J1-4`)** are general-purpose, non-strapping GPIOs assigned to `UART1` for the `XIAO nRF52840` ANT+ bridge — keeping the default console `UART0` (`GPIO16`/`GPIO17`) and native USB (`GPIO12`/`GPIO13`) completely free.
- **`ESP32-C6 GPIO6` (`J1-10`)** and **`GPIO7` (`J1-11`)** are safe, general-purpose, non-strapping GPIOs with interrupt support for the AC dimmer (`Z-C` / `PSM`).
- **`ESP32-C6 GPIO18–GPIO22` (`J3-9`..`J3-5`)** form a contiguous block of non-strapping GPIOs mapped via the ESP32-C6 GPIO Matrix to write-only **`SPI2`** for the `1.28" GC9A01` TFT (`SCL`=`GPIO18`, `SDA`=`GPIO19`, `DC`=`GPIO20`, `CS`=`GPIO21`, `RST`=`GPIO22`). **`GPIO23` (`J3-4`)** remains free and reserved for an optional future backlight MOSFET switch.
- Strapping pins **`GPIO4`, `GPIO5`, `GPIO8`, `GPIO9`, and `GPIO15`** are avoided for all external signals (`GPIO8` remains dedicated to the onboard RGB LED).
- **`XIAO nRF52840 D6` (`P1.11`, `TX`)** and **`D7` (`P1.12`, `RX`)** are the board's standard hardware UART pins.
- Bottom-side **`SWD` pads (`SWDIO`, `SWDCLK`, `GND`, `3V3`)** on the `XIAO nRF52840` remain accessible whenever the board is lifted out of its female headers (needed if flashing/recovering a custom bootloader or ANT+ stack).

---

## 4. `UP 1160EP2` Perfboard Layout & Clearance Guidelines

> [!TIP]
> **Optional Custom Carrier PCB (`100 × 80 mm`, KiCad / JLCPCB)**
>
> Instead of hand-wiring the `UP 1160EP2` (`160 × 100 mm`) perfboard and scraping copper pads around the `IRM-05-5`, you can order the pre-verified 2-layer carrier PCB in [`hardware/pcb/`](../../hardware/pcb/README.md) (milled `2.0 mm` AC–DC isolation slot, copper-free RF keepouts, keyed `JST-XH` headers, and default-`3V3` TFT jumper — see [ADR-0004](../adr/0004-custom-carrier-pcb-100x80mm.md)). High-current AC fan load wiring stays off-board in both builds.

1. **Keep high-current fan AC completely off the perfboard:**
   - Mount the `1001-0001` dimmer module separately on **nylon M3 standoffs** inside the enclosure.
   - Route 230V AC mains and fan load wiring directly through **5× `WAGO 221-413`** connectors (`3×` mains `L`/`N`/`PE` + `2×` load `LOAD L`/`LOAD N`) and the dimmer's screw terminals using appropriately rated insulated wire with ferrules where stranded.
   - Keep the **encapsulated external RC snubber** strictly off-perfboard on the 230V AC side inside the insulated enclosure, secured against movement and maintaining ≥ 6.4 mm (ideally ≥ 8 mm) clearance from the DC perfboard and lid-mounted TFT.
2. **Isolate the `IRM-05-5` AC pins on the perfboard:**
   - Mount the `IRM-05-5` at one short edge of the `UP 1160EP2` perfboard so its `AC/L` and `AC/N` pins face outward toward the WAGO connectors and its DC `+V`/`-V` pins face inward toward the `ESP32-C6`.
   - Because `UP 1160EP2` is a **double-sided** plated-pad perfboard, **mechanically remove (drill out or scrape off) all unused copper pads** around and between `AC/L`, `AC/N`, and the low-voltage DC side to maintain at least **6.4 mm (ideally ≥ 8 mm)** creepage and clearance.
   - Verify with a multimeter in continuity mode that zero stray copper bridges exist on either side of the board.
3. **Socket BOTH the `ESP32-C6-DevKitM-1` and `XIAO nRF52840`:**
   - Solder 2.54 mm male header strips onto the `XIAO nRF52840` (supplied without headers) and solder matching 2.54 mm female pin headers onto the perfboard for **both** boards.
   - This lets you unplug either board cleanly for USB-C flashing or `XIAO` bottom-pad SWD recovery with zero risk of attaching a programmer while mains is energized.
4. **Lid-Mounted `1.28" GC9A01` TFT Display & Cable Routing:**
   - Mount the circular TFT in the enclosure lid **strictly over the low-voltage DC half** (above the perfboard, **never** over the `1001-0001` dimmer, WAGO blocks, fuse, or `IRM-05-5` AC pins). Physical rotation is forgiving — `MADCTL` orientation (`0°`/`90°`/`180°`/`270°`) is configurable via WebUI (`/api/display`).
   - Use **nylon M2/M2.5 standoffs and screws** and add insulating backing (e.g., Kapton tape or a thin plastic sheet) behind the display PCB.
   - Connect via a **detachable 7-pin Dupont / JST-PH cable harness** routed strictly inside the DC zone (maintaining ≥ 6.4 mm, ideally ≥ 8 mm clearance from all AC conductors) so the lid opens cleanly and both socketed MCUs remain easy to lift out for safe flashing.

---

## 5. Commissioning & Safe Bench Test Checklist

Perform steps in order:

- [ ] **Unpowered inspection:** Visually inspect all solder joints, confirm `UP 1160EP2` copper clearance around `IRM-05-5` AC pins (≥ 6.4 mm), check fuse (`T2A 250V`), verify external RC snubber rating (`X2`, `≥ 250–275V AC`), intact lead insulation, off-perfboard AC mounting, cable strain reliefs, all `5×` WAGO 221-413 lever clamps, and TFT lid mounting (nylon hardware, rear insulation, cable clear of AC zone).
- [ ] **Continuity check (unpowered):** Confirm no short between `L–N`, `L–PE`, `N–PE`, `AC–DC`, or `+5V–GND`. Across `LOAD L–N` with the parallel RC snubber connected, confirm DC continuity/resistance reads **open-circuit** (series X2 capacitor blocks DC; a dead short indicates a wiring fault or shorted snubber). Confirm `PE` continuity from mains plug to fan cord (Class I) and **open circuit** between `PE` and DC `GND`. Confirm zero continuity between TFT mounting hardware/cable and any AC conductor.
- [ ] **USB-only firmware bench test (mains disconnected):** Remove both `XIAO nRF52840` and `ESP32-C6-DevKitM-1` from their sockets. Flash ANT+ HRM receiver firmware to the `XIAO` (via USB-C or SWD if changing bootloader/stack) and controller firmware to the `ESP32-C6` via USB-C. Disconnect USB-C from both boards before re-inserting into the sockets.
- [ ] **TFT display bench check (USB / isolated 3.3V only, mains off):** Verify the `GC9A01` initializes cleanly on `SPI2` (`GPIO18`–`GPIO22`) with `VCC` on `3V3`. If testing `5V` on `VCC` for higher brightness, first confirm with a multimeter that no SPI line (`SCL`, `SDA`, `DC`, `CS`, `RST`) floats above `3.3V` before connecting them to the `ESP32-C6`.
- [ ] **ANT+ UART bridge check (USB or isolated 5V only, mains off):** Verify `HR,<bpm>,<device_id>,<beat_count>\n` and `STATUS,...\n` lines arrive cleanly on `ESP32-C6 UART1` (`GPIO2`) when wearing an ANT+ HR strap, and confirm `SET_ID,<device_id>\n` locks to the expected strap ID.
- [ ] **Closed-enclosure DC rail verification:** Re-seat both boards, close the insulated enclosure (or follow qualified electrician live-test procedures), power 230V AC, and verify `5.0V` on both MCUs' `5V` pins and `3.3V` on `3V3` (confirming Dimmer `VCC` receives **3.3V**, not 5V).
- [ ] **Zero-cross verification:** Confirm firmware detects steady **100 Hz** zero-cross edges on `GPIO6` (two zero-crossings per 50 Hz cycle).
- [ ] **Fan start-speed & thermal soak:** Test `0%` (fan completely stopped, zero hum/creep), locate minimum reliable starting speed for your specific fan motor (to avoid stalling/overheating), and check **`BTA16` heatsink and external RC snubber temperatures** after 15–30 minutes at low and mid fan speeds (around ~90° leading-edge phase-cut causes peak snubber dissipation).

---

## Related Documentation

- [Feature 001: ANT+ Heart Rate Receiver (XIAO nRF52840 Bridge)](../features/001-ant-plus-hr-receiver.md)
- [Feature 002: Fan Output Control (AC TRIAC Dimmer)](../features/002-fan-output-control.md)
- [Feature 006: Round 1.28" GC9A01 TFT Status Display](../features/006-tft-status-display.md)
- [ADR-0001: GC9A01 Tile Renderer & Native ESP-IDF SPI2 Driver](../adr/0001-gc9a01-tile-renderer-and-native-spi2-driver.md)
- [ADR-0002: Swapping 270° Gauge Carousel & Priority Overlays](../adr/0002-swapping-gauge-carousel-and-priority-overlays.md)
- [ADR-0003: 7-Pin GC9A01 Wiring & DC-Zone Enclosure Isolation](../adr/0003-gc9a01-wiring-and-enclosure-safety-isolation.md)
- [ADR-0004: Custom `100 × 80 mm` KiCad Carrier PCB](../adr/0004-custom-carrier-pcb-100x80mm.md)
- [Carrier PCB Ordering Guide](../../hardware/pcb/README.md)
- [README.md](../../README.md)
