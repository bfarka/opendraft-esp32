# opendraft-esp32

An ESP32-based sister project to [`opendraft`](https://github.com/bfarka/opendraft) — an open-source, poor man's Wahoo Headwind alternative.

`opendraft-esp32` aims to bring `opendraft`'s **ANT+ heart rate (BPM) monitoring**, rolling percentile smoothing, HR-to-fan control loop, and local WebUI directly onto an `ESP32-C6` + `XIAO nRF52840` dual-MCU controller with zero cloud dependencies (BLE HR monitoring is not targeted initially).

> [!CAUTION]
> **ELECTRICAL & HARDWARE SAFETY**
>
> - This reference design switches **230V AC mains electricity (50 Hz)** using an opto-isolated AC TRIAC phase-cut dimmer (`1001-0001`) and an encapsulated `Mean Well IRM-05-5` AC/DC power supply. Working with mains electricity (**110V–240V AC**) is **extremely dangerous and potentially lethal**. All mains wiring, fusing, and enclosure work must only be performed by a qualified, licensed electrician.
> - **USB-C / mains isolation:** **NEVER** connect USB-C to the `ESP32-C6-DevKitM-1` while 230V AC mains is energized. Unplug mains and lift the socketed dev board out of its female headers before flashing.
> - **Inductive motor warning:** Leading-edge TRIAC phase-cut dimmers are only compatible with simple inductive AC fan motors — not BLDC, inverter, or electronically controlled fans. Verify motor compatibility and minimum starting speed.
> - **NO WARRANTY / NO LIABILITY:** This project is provided **"AS IS"** under the [MIT License](LICENSE). You use all software, schematics, and documentation at your own sole risk.

---

## Status

**Toolchains & Quality Guards Initialized**

Both microcontroller build toolchains (`ESP32-C6` via PlatformIO/`pioarduino` + `XIAO nRF52840` via Zephyr + `RadiANT`), host unit tests (ASan/UBSan/LSan + `gcovr` coverage), linting (`clang-format` + `cppcheck`), unified `Makefile`, and GitHub Actions PR reporting (with coverage & failure tails) are initialized. Feature firmware implementation is next.

```bash
make setup   # bootstrap repo-local Zephyr venv + west workspace
make check   # lint + host unit tests + coverage + build both MCUs
```

## Documentation & AI-First Workflow

- **[User Guide](docs/USER_GUIDE.md)** — Human-readable end-to-end guide covering initial wiring, development, flashing, setup, usage, and troubleshooting *(maintained on every change)*.
- **[AGENTS.md](AGENTS.md)** — Conventions, architecture guidelines, and workflow for AI coding agents and contributors.
- **[Hardware & Wiring Guide](docs/hardware/esp32-c6-ac-dimmer-wiring.md)** — Reference BOM, safety guidelines, exact SVG schematic, physical layout, and commissioning checklist for `ESP32-C6-DevKitM-1-N4` + `XIAO nRF52840` + `IRM-05-5` + `1ch AC TRIAC Dimmer (1001-0001)` + `RC Snubber` + `1.28" GC9A01 TFT`.
- **[opendraft Feature Reference](docs/opendraft-features.md)** — Consolidated overview of all features in the Go `opendraft` sister project and how they map to ESP32.
- **[Feature Specifications](docs/features/README.md)** — All features are specified in `docs/features/` before implementation.
- **[Architecture Decision Records](docs/adr/README.md)** — Accepted technical & hardware ADRs (`0001`–`0004`).
- **[Carrier PCB (`hardware/pcb/`)](hardware/pcb/README.md)** — Optional `100 × 80 mm` KiCad 10 carrier PCB & JLCPCB fabrication files (milled AC–DC isolation slots, RF keepouts, keyed `JST-XH` headers).

## Planned Architecture (Dual-MCU: XIAO nRF52840 + ESP32-C6)

- **Target Hardware:** `Seeed Studio XIAO nRF52840` (dedicated ANT+ HR receiver), `ESP32-C6-DevKitM-1-N4` (`ESP32-C6-MINI-1/U`), `Mean Well IRM-05-5` (5V DC), `1001-0001` opto-isolated 1ch AC TRIAC dimmer (`Z-C` on `GPIO6`, `PSM` on `GPIO7`, `3.3V` logic) + external load-parallel RC snubber, carried on a `UP 1160EP2` perfboard with off-perfboard AC load wiring.
- **ANT+ Heart Rate Receiver (No BLE at launch):** `XIAO nRF52840` receives ANT+ HRM broadcasts (Device Type `120` / `0x78`, Ch `57`, wildcard `ID=0` or locked Device ID) and streams BPM + status over 3.3V UART (`D6`/`D7` ↔ `ESP32-C6 GPIO2`/`GPIO3`, `115200 8N1`).
- **Fan Output Control:** Hardware-agnostic `FanOutput` interface driving leading-edge AC TRIAC phase-cut dimming (`Z-C` / `PSM`) with minimum starting speed protection and clean `0%` shutoff.
- **Control Loop & HR Smoothing:** Fixed-memory 120s 1-second ring buffer + histogram (`80th` percentile), linear HR-to-speed mapping, `AUTO`/`MANUAL` override, rate-limiting, and `10s` HR-disconnect safety shutoff.
- **Local WebUI, NVS Config & TFT Status Display:** Embedded HTTP/SSE dashboard, persistent settings in ESP32 NVS, and an optional lid-mounted `1.28" round GC9A01 IPS TFT` (`SPI2`, `GPIO18–22`, `3.3V`) running a swapping 270° HR / Fan `%` gauge carousel via a zero-dependency `240×16` band renderer (`7.68 KB` RAM, zero heap).

## Contributing

To contribute, start with or update a feature spec in `docs/features/` using [`docs/features/_template.md`](docs/features/_template.md). Commits and PR titles follow [Conventional Commits](https://www.conventionalcommits.org/) (`feat:`, `fix:`, `docs:`, `chore:`, etc.).

## License

[MIT](LICENSE)
