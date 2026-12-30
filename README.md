# opendraft-esp32

An ESP32-based sister project to [`opendraft`](https://github.com/bfarka/opendraft) — an open-source, poor man's Wahoo Headwind alternative.

`opendraft-esp32` aims to bring `opendraft`'s BLE heart rate (BPM) monitoring, rolling percentile smoothing, HR-to-fan control loop, and local WebUI directly onto an ESP32 microcontroller using **PlatformIO + Arduino/C++**, with zero cloud dependencies.

> [!CAUTION]
> **ELECTRICAL & HARDWARE SAFETY**
>
> - If you control **mains-powered AC fans** (e.g., via a Shelly Dimmer 2 or AC phase-cut/relay hardware), working with mains electricity (**110V–240V AC**) is **extremely dangerous and potentially lethal**. All mains wiring must only be performed by a qualified, licensed electrician.
> - **Inductive motor warning:** Phase-cut dimmers are not compatible with every AC fan motor. Verify motor compatibility and minimum starting speed.
> - For low-voltage **DC / 4-pin PWM fans**, ensure proper MOSFET/driver sizing, flyback protection where applicable, and common ground isolation.
> - **NO WARRANTY / NO LIABILITY:** This project is provided **"AS IS"** under the [MIT License](LICENSE). You use all software, schematics, and documentation at your own sole risk.

---

## Status

**Repository & AI Workspace Bootstrapped (Pre-Code)**

This repository is currently in the specification and planning phase. No firmware code has been written yet.

## Documentation & AI-First Workflow

- **[AGENTS.md](AGENTS.md)** — Conventions, architecture guidelines, and workflow for AI coding agents and contributors.
- **[opendraft Feature Reference](docs/opendraft-features.md)** — Consolidated overview of all features in the Go `opendraft` sister project and how they map to ESP32.
- **[Feature Specifications](docs/features/README.md)** — All features are specified in `docs/features/` before implementation.

## Planned Architecture (PlatformIO + Arduino/C++)

- **BLE Heart Rate Client:** Connects to BLE peripherals advertising GATT Heart Rate Service (`0x180D` / `0x2A37`).
- **Fan Output Control:** Hardware-agnostic fan interface supporting ESP32 LEDC PWM (DC/4-pin fans) and/or local Wi-Fi Shelly Dimmer control.
- **Control Loop & HR Smoothing:** Fixed-memory 120s 1-second ring buffer + histogram (`80th` percentile), linear HR-to-speed mapping, `AUTO`/`MANUAL` override, rate-limiting, and `10s` HR-disconnect safety shutoff.
- **Local WebUI & NVS Config:** Embedded HTTP/SSE dashboard and persistent settings in ESP32 NVS.

## Contributing

To contribute, start with or update a feature spec in `docs/features/` using [`docs/features/_template.md`](docs/features/_template.md). Commits and PR titles follow [Conventional Commits](https://www.conventionalcommits.org/) (`feat:`, `fix:`, `docs:`, `chore:`, etc.).

## License

[MIT](LICENSE)
