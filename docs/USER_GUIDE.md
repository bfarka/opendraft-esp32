# `opendraft-esp32` User Guide

A practical, human-readable guide to building, developing, flashing, setting up, and riding with `opendraft-esp32` — an open-source, zero-cloud indoor cycling fan controller that adjusts a standard **230V AC fan** from your **ANT+ heart rate strap**.

> [!NOTE]
> **Project Status — Living Document**
>
> Hardware design, wiring diagrams, feature specifications (`001`–`006`), **both build toolchains**, quality guards (`clang-format`, `cppcheck`, ASan/UBSan/LSan), Wi-Fi provisioning + WebUI shell, GitHub Releases OTA updates, and GitHub Actions PR reporting are in place. ANT+ HR, AC TRIAC fan control, and lid-mounted `1.28" GC9A01` TFT status display firmware come next, so those sections reflect the approved target behavior and are clearly labeled *(Planned)*. Per [`AGENTS.md`](../AGENTS.md), **this guide is updated on every change/PR**.

## Contents

- [How It Works](#how-it-works)
- [Safety First](#safety-first)
- [Part 1 — Initial Hardware Assembly & Wiring](#part-1--initial-hardware-assembly--wiring)
- [Part 2 — Developing, Building & Flashing](#part-2--developing-building--flashing)
- [Part 3 — First-Time Setup & Using `opendraft-esp32`](#part-3--first-time-setup--using-opendraft-esp32) *(Wi-Fi, WebUI Shell & OTA Updates Implemented; Fan/HR Planned)*
- [Part 4 — Troubleshooting Quick Reference](#part-4--troubleshooting-quick-reference)

---

## How It Works

Instead of requiring a Raspberry Pi, laptop, cloud service, or smart fan, `opendraft-esp32` puts everything inside one compact insulated box wired inline between a wall outlet and a normal 230V AC fan:

```text
ANT+ HR Strap (chest/arm)
   │  2.457 GHz ANT+ (Device Type 120 / Ch 57) — NO BLE at launch
   ▼
Seeed Studio XIAO nRF52840   (dedicated ANT+ HRM receiver)
   │  3.3V UART (115200 8N1: D6 TX → GPIO2 RX, GPIO3 TX → D7 RX)
   ▼
ESP32-C6-DevKitM-1-N4        (120s 80th-percentile smoothing, curve, Wi-Fi WebUI, NVS)
   ├── 3.3V SPI2 (GPIO18–22) ──► 1.28" Round GC9A01 IPS TFT (240×240, lid status display)
   │  3.3V Logic (Z-C on GPIO6, PSM on GPIO7)
   ▼
1ch AC TRIAC Dimmer (1001-0001)   (opto-isolated leading-edge phase-cut)
   │  230V AC 50 Hz (switched Live + Neutral via WAGO LOAD L/N; PE straight-through)
   ├── Parallel RC Snubber (0.1 µF X2 + 100 Ω, ≥ 250V AC, encapsulated)
   ▼
Standard Inductive 230V AC Fan (~30–100 W)
```

Everything stays on your local network with zero cloud dependencies. Power comes from a single miniature `Mean Well IRM-05-5` AC/DC module inside the enclosure.

---

## Safety First

> [!CAUTION]
> **READ BEFORE TOUCHING MAINS VOLTAGE OR POWERING UP**
>
> - **230V AC mains electricity is lethal.** All mains wiring, fusing, strain relief, and enclosure assembly must be performed by a **qualified, licensed electrician** following local electrical codes (e.g., VDE / IEC).
> - **Never connect USB-C or an SWD debugger while 230V AC mains is plugged in.** Always unplug mains and lift the socketed `ESP32-C6` and/or `XIAO nRF52840` out of their female headers before flashing.
> - **3.3V logic ONLY on both MCUs.** Power the dimmer module's `VCC` from `3V3`, **never `5V`**. Neither `ESP32-C6` nor `XIAO nRF52840` GPIOs are 5V-tolerant.
> - **Use only compatible inductive AC fans** (shaded-pole / PSC / universal AC motors). Do **not** plug in BLDC, inverter, electronically commutated (EC), or smart fans with built-in electronic power supplies.
> - **Never connect AC Protective Earth (`PE`) to DC `GND`.**
> - Provided **"AS IS"** with no warranty under the [MIT License](../LICENSE).

---

## Part 1 — Initial Hardware Assembly & Wiring

For exact pin tables, complete BOM quantities, and the full multimeter commissioning checklist, see the dedicated **[Hardware & Wiring Guide](hardware/esp32-c6-ac-dimmer-wiring.md)**. *(Prefer a fabricated PCB instead of hand-wiring the perfboard? See the optional ERC/DRC-verified **`100 × 80 mm` KiCad carrier PCB** + JLCPCB files in [`hardware/pcb/`](../hardware/pcb/README.md).)*

### What You Need

| Category | Parts |
| --- | --- |
| **Core Boards & Modules** | `Seeed Studio XIAO nRF52840` (no headers), `ESP32-C6-DevKitM-1-N4`, `Mean Well IRM-05-5` (85–305V AC → 5V DC / 1 A), `1ch AC TRIAC Dimmer (1001-0001)` (`Z-C` + `PSM`), External 2-wire RC Snubber (`0.1 µF X2 + 100 Ω`, `≥ 250V AC`), `1.28" Round GC9A01 IPS TFT` (240×240, 7-pin SPI, no `BLK`), `UP 1160EP2` double-sided perfboard (160×100 mm) |
| **Safety & Enclosure** | Inline `T2A 250V` slow-blow 5×20 mm fuse + enclosed holder, 5× `WAGO 221-413` lever connectors (`3×` mains + `2×` load, + ferrules for stranded wire), optional `S10K275`/`S10K300` MOV surge clamp, insulated flame-retardant IP20+ enclosure, 2× cable glands, nylon M3 standoffs, nylon M2/M2.5 standoffs + insulating backing for TFT |
| **Socketing & Extras** | 2.54 mm female pin headers for `ESP32-C6` (`J1`/`J3`), 2.54 mm `1×7` male **and** female headers (2 pairs) for `XIAO nRF52840`, 7-pin detachable Dupont/JST-PH cable for TFT, optional `100 µF` + `100 nF` decoupling caps on the 5V DC rail |

### Wiring Schematic & Physical Layout

- **Authoritative Schematic** (exact pin labels & safety callouts):

![ESP32-C6 + XIAO nRF52840 AC TRIAC Dimmer Wiring Schematic](hardware/esp32-c6-ac-dimmer-wiring.svg)

- **Top-Down Enclosure & Perfboard Layout** (physical separation of AC load vs. DC perfboard):

![Physical Enclosure & Perfboard Assembly Layout](hardware/esp32-c6-ac-dimmer-layout.svg)

### Step-by-Step Build Order

1. **Prepare the `UP 1160EP2` perfboard (unpowered):**
   - Place the `IRM-05-5` at one short edge so its AC pins (`AC/L`, `AC/N`) face outward toward the AC side and its DC pins (`+V`, `-V`) face inward toward the MCUs.
   - Because `UP 1160EP2` is double-sided, **drill or scrape away all unused copper pads** around and between `AC/L`, `AC/N`, and the low-voltage area to maintain at least **6.4 mm (ideally ≥ 8 mm)** creepage and clearance on both sides.
   - Solder the `1×7` male headers onto the `XIAO nRF52840` (supplied without headers), then solder matching female socket headers onto the perfboard for **both** the `XIAO nRF52840` and the `ESP32-C6-DevKitM-1-N4`. This lets you lift either board out cleanly for safe USB-C/SWD flashing.
2. **Wire the low-voltage DC & signal side:**
   - **Shared `5V` & `GND`:** `IRM-05-5 Pin 4 (+V)` → `ESP32-C6 J1-14 (5V)` and `XIAO 5V (Pin 14)`; `IRM-05-5 Pin 3 (-V)` → `ESP32-C6 GND` and `XIAO GND (Pin 13)` and Dimmer `GND`. (Optionally add `100 µF` + `100 nF` across `5V`–`GND`.)
   - **ANT+ UART bridge (direct 3.3V TTL — no level shifter):**
     - `XIAO D6 (TX)` → `ESP32-C6 J1-3 (GPIO2 / UART1 RX)`
     - `ESP32-C6 J1-4 (GPIO3 / UART1 TX)` → `XIAO D7 (RX)`
   - **AC Dimmer logic (strictly 3.3V):**
     - `ESP32-C6 J1-1 (3V3)` → Dimmer `VCC` (**NOT 5V!**)
     - Dimmer `Z-C` → `ESP32-C6 J1-10 (GPIO6)` (zero-cross interrupt)
     - `ESP32-C6 J1-11 (GPIO7)` → Dimmer `PSM` (TRIAC gate trigger)
   - **`1.28" GC9A01` TFT status display (strictly 3.3V logic, detachable 7-pin cable):**
     - `ESP32-C6 J1-1 (3V3)` → TFT `VCC` (default; only use `+5V` after verifying SPI pins stay ≤ 3.3V)
     - `ESP32-C6 J3-1` or `J3-12 (GND)` → TFT `GND`
     - `ESP32-C6 J3-9 (GPIO18)` → `SCL`, `J3-8 (GPIO19)` → `SDA`, `J3-7 (GPIO20)` → `DC`, `J3-6 (GPIO21)` → `CS`, `J3-5 (GPIO22)` → `RST`
     - `J3-4 (GPIO23)` stays free (reserved for an optional future backlight MOSFET switch).
   - Leave `GPIO8` (`J1-9`) untouched — it drives the onboard RGB status LED.
3. **Wire the 230V AC mains & fan load off-perfboard, and mount the TFT in the lid:**
   - Mount the `1001-0001` dimmer module separately inside the enclosure on **nylon M3 standoffs** (do **not** route high-current AC fan load through the perfboard).
   - Mount the `1.28" GC9A01` TFT in the enclosure lid **strictly over the low-voltage DC half** using **nylon M2/M2.5 standoffs** and insulating backing behind the PCB. Route its detachable 7-pin cable strictly inside the DC zone (≥ 6.4–8 mm away from all AC parts).
   - Bring the mains cord through a cable gland: **Brown (`L`)** → inline **`T2A 250V` fuse** → `WAGO L`; **Blue (`N`)** → `WAGO N`; **Green/Yellow (`PE`)** → `WAGO PE`. (Optional: place a `S10K275`/`S10K300` MOV across `WAGO L`–`N` after the fuse.)
   - Feed `IRM-05-5` (`AC/L`, `AC/N`) and Dimmer `AC-IN` (`L`, `N`) from the `WAGO` blocks.
   - Route Dimmer `LOAD (L)` → **`WAGO LOAD L`** and Dimmer `LOAD (N)` → **`WAGO LOAD N`** (two dedicated load `WAGO 221-413` blocks on the off-perfboard AC side). Connect the outgoing fan cable through the second cable gland (`Fan L` ← `WAGO LOAD L`, `Fan N` ← `WAGO LOAD N`) and wire the **encapsulated 2-wire RC snubber in parallel** across `WAGO LOAD L`–`WAGO LOAD N` (non-polarized; keep secured away from DC parts). For **Class I (Schuko)** fans, pass `PE` straight from `WAGO PE` to Fan `PE`; for **Class II (Europlug)** fans, omit `PE`.
4. **Inspect & test before powering:**
   - Run the unpowered visual and multimeter continuity checks in [Section 5 of the Hardware & Wiring Guide](hardware/esp32-c6-ac-dimmer-wiring.md#5-commissioning--safe-bench-test-checklist) (no shorts between `L/N/PE`, zero AC–DC continuity, `PE` isolated from DC `GND`).

---

## Part 2 — Developing, Building & Flashing

### Repository Layout & Workflow

All features are designed and documented in Markdown specs before firmware code is written:

| Path | What Lives Here |
| --- | --- |
| `docs/USER_GUIDE.md` | This guide (kept up to date on every change) |
| `docs/features/` | Feature specs ([`001-ant-plus-hr-receiver.md`](features/001-ant-plus-hr-receiver.md), [`002-fan-output-control.md`](features/002-fan-output-control.md), [`003-hr-control-loop-and-percentile.md`](features/003-hr-control-loop-and-percentile.md), [`004-wifi-config-and-webui.md`](features/004-wifi-config-and-webui.md), [`005-ota-firmware-updates.md`](features/005-ota-firmware-updates.md), [`006-tft-status-display.md`](features/006-tft-status-display.md)) |
| `docs/adr/` | Architecture Decision Records ([`README.md`](adr/README.md): [`0001`](adr/0001-gc9a01-tile-renderer-and-native-spi2-driver.md)–[`0004`](adr/0004-custom-carrier-pcb-100x80mm.md)) |
| `hardware/pcb/` | Optional `100 × 80 mm` KiCad 10 carrier PCB, generator script, Gerbers ZIP & JLCPCB BOM/CPL |
| `docs/hardware/` | Detailed wiring guide, BOM, and exact SVG schematic / enclosure layout |
| `docs/opendraft-features.md` | Comparison against the Go sister project `opendraft` |
| `AGENTS.md` | Engineering conventions, embedded C++ guidelines & commit rules |
| `src/`, `lib/`, `test/` | `ESP32-C6` PlatformIO firmware entrypoint, pure domain modules & `native` Unity tests |
| `webui/` | Vite + Preact + TypeScript embedded WebUI (gzipped into flash at build time) + mock API dev server |
| `firmware/xiao-ant-bridge/` | `XIAO nRF52840` Zephyr + clean-room `RadiANT` ANT+ receiver bridge |
| `Makefile` | Unified entrypoint for formatting, linting, tests, builds, `dev-webui` & `make check` |
| `.github/workflows/ci.yml` | PR Quality Guard CI (`lint`, `webui`, `esp32-c6`, `xiao-nrf52840`) with sticky failure & coverage comments |

### Local Toolchain Setup (macOS)

Install system tools via Homebrew (keeps Conda/system Python untouched), plus the ARM-only Zephyr SDK `v1.0.1`:

```bash
brew install platformio ninja dtc cppcheck gcovr node
# clang-format is also required (brew install clang-format if missing)

# Install minimal ARM-only Zephyr SDK v1.0.1 (~150 MB)
mkdir -p ~/.local /tmp/zsdk
curl -sSL -o /tmp/zsdk/minimal.tar.xz \
  https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v1.0.1/zephyr-sdk-1.0.1_macos-aarch64_minimal.tar.xz
curl -sSL -o /tmp/zsdk/arm.tar.xz \
  https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v1.0.1/toolchain_gnu_macos-aarch64_arm-zephyr-eabi.tar.xz
tar -xf /tmp/zsdk/minimal.tar.xz -C ~/.local
mkdir -p ~/.local/zephyr-sdk-1.0.1/gnu
tar -xf /tmp/zsdk/arm.tar.xz -C ~/.local/zephyr-sdk-1.0.1/gnu
~/.local/zephyr-sdk-1.0.1/setup.sh -c
rm -rf /tmp/zsdk

# Bootstrap repo-local .venv-zephyr and .zephyr west workspace (Zephyr v4.4.0 + RadiANT)
make setup
```

### Everyday Commands (Single Root `Makefile`)

| Command | What It Runs |
| --- | --- |
| `make format` | Auto-format all C/C++ (`clang-format`) and WebUI (`biome`) files |
| `make format-check` | Non-modifying formatting check across C/C++ and WebUI |
| `make lint` | `lint-cpp` (`clang-format`, `cppcheck`, Python script tests) + `lint-webui` (`biome check`, `tsc --noEmit`) |
| `make dev-webui` | Run the local WebUI dev server (`http://localhost:5173`) with stateful mock ESP32 Wi-Fi API |
| `make build-webui` | Build `webui/dist/` and emit gzipped `.pio/generated/include/opendraft/webui_assets_gen.h` |
| `make test` | Host C++ Unity unit tests (`pio test -e native`, **ASan + UBSan**) + WebUI Vitest unit tests |
| `make coverage` | Run `lib/` (`gcovr`) and `webui/src/` (`vitest` V8) line & branch coverage reports |
| `make build-esp32` | Build WebUI assets + `ESP32-C6-DevKitM-1` firmware (`pioarduino 61.04.00`) → `firmware.bin` |
| `make build-xiao` | Build `XIAO nRF52840` Zephyr + `RadiANT` firmware → `zephyr.uf2` (asserts `CONFIG_RADIANT_BACKEND_NRF=y`) |
| `make build` | Build both MCUs (+ embedded WebUI) |
| `make check-updates` | Compare pinned SDKs (`pioarduino`, `zephyr`, `RadiANT`, `zephyr-sdk`) against latest upstream releases |
| `make check` | **Full quality guard:** `lint` → `test` → `coverage` → `build` |

### `ESP32-C6` Development (PlatformIO + `pioarduino`)

Core domain logic (ANT+ UART frame parser, `HRWindow` ring buffer + histogram, `LinearMapper`, `ControlLoop`, and TRIAC phase-angle math) lives in `lib/` free of Arduino/ESP32 headers so it runs fast off-target tests with **AddressSanitizer + UndefinedBehaviorSanitizer** locally (and **LeakSanitizer** in CI):

```bash
make test         # pio test -e native
make build-esp32  # pio run -e esp32-c6-devkitm-1
```

### `XIAO nRF52840` ANT+ Bridge Development (Zephyr + `RadiANT`)

Because the `ESP32-C6` has no native ANT+ radio, the `Seeed Studio XIAO nRF52840` lives in `firmware/xiao-ant-bridge/` using **upstream Zephyr `v4.4.0`** (minimal allowlist: `cmsis`, `cmsis_6`, `hal_nordic`) and the open-source clean-room **`winedarksea/RadiANT`** link layer (pinned by commit SHA in `west.yml` — zero proprietary SoftDevice or license key required).

- **Live radio guard:** `CONFIG_RADIANT_BACKEND_REQUIRE_LIVE=y` is enabled and `make build-xiao` asserts `CONFIG_RADIANT_BACKEND_NRF=y` so builds fail loudly instead of silently compiling a null radio backend.
- **Stack overflow guard:** `CONFIG_MPU_STACK_GUARD=y` (hardware MPU stack guard) is enabled in `prj.conf`.
- **UF2 flashing:** `CONFIG_BUILD_OUTPUT_UF2=y` outputs `firmware/xiao-ant-bridge/build/zephyr/zephyr.uf2` — double-tap reset on the lifted `XIAO nRF52840` (over USB-C with mains unplugged!) and copy the `.uf2` file to the mounted drive.

### SDK & Dependency Version Updates

All SDK versions are explicitly pinned so local and CI builds stay reproducible:

- **`versions.env`** — single source of truth for `ZEPHYR_SDK_VERSION` (shared by `Makefile` and CI).
- **`platformio.ini`** — pins `pioarduino/platform-espressif32`.
- **`firmware/xiao-ant-bridge/west.yml`** — pins upstream `zephyr` and `winedarksea/RadiANT`.

Check for updates anytime with:

```bash
make check-updates
```

Automation keeps versions current without risking broken `main` builds:

- **Weekly per-SDK PRs (`.github/workflows/sdk-updates.yml`):** Runs Mondays at 07:00 UTC (plus manual `workflow_dispatch` with a `dry_run` option). Opens/updates a separate PR (`chore/bump-<sdk>`) for each outdated SDK, tracks `zephyr` to the latest stable patch within `RadiANT`'s compatible minor line (holding back newer minor lines until `RadiANT` supports them), and automatically invokes the reusable quality guard CI (`.github/workflows/ci.yml`) so every update PR gets the full lint, sanitizer, coverage, and dual-MCU build report before you merge.
- **GitHub Actions & WebUI npm updates (`.github/dependabot.yml`):** Dependabot opens weekly PRs for `.github/workflows/*.yml` action versions (`chore(ci)`) and `webui/` npm dependencies (`chore(webui)`).

### Publishing Releases (GitHub Actions)

`opendraft-esp32` uses **git-tag-only versioning** (`vMAJOR.MINOR.PATCH`) with build-time version injection (`scripts/pio_version.py` reads `OPENDRAFT_VERSION`, defaulting to `0.1.0-dev` locally). No version-bump commits are pushed back to `main`.

1. **Automated release via the `release` branch (primary):** Daily PRs, Dependabot updates, and SDK updates merge to `main` without triggering ESP32-C6 OTA prompts. When you are ready to ship, open and merge a PR from **`main` → `release`** (or push directly to `release`). Pull requests targeting `release` run the full Quality Guard CI (`.github/workflows/ci.yml`), and merging to `release` automatically triggers `.github/workflows/release.yml`, which inspects non-merge commits since the last stable `v*.*.*` tag (ignoring prerelease tags) and publishes immediately:

   | Conventional Commit | Version Bump |
   | --- | --- |
   | `!` in header (e.g. `feat!:`, `fix(ota)!:`) or `BREAKING CHANGE:` / `BREAKING-CHANGE:` footer | **`major`** (e.g. `v0.1.3` → `v1.0.0`) |
   | `feat:` / `feat(<scope>):` | **`release` / minor** (e.g. `v0.1.3` → `v0.2.0`) |
   | `fix:`, `perf:`, `revert:`, GitHub `Revert "..."`, or `chore(deps):` | **`fix` / patch** (e.g. `v0.1.3` → `v0.1.4`) |
   | `docs:`, `test:`, `style:`, `refactor:` (without `!`), `build:`, `ci:`, `chore:`, `chore(ci):`, `chore(webui):`, or non-conventional commits | **Skipped** (green run summary, no tag or release) |

   If `HEAD` already points to a stable `v*.*.*` tag, the workflow also skips cleanly.

2. **Manual overrides:**
   - **GitHub Actions UI (`workflow_dispatch`):** Choose `release_type` (`fix`, `release`, `major`, or `custom` with `custom_version`, e.g. `0.2.0-rc.1`). Optionally check **draft** to review before publishing (the git tag is only created when you click **Publish release** in GitHub) and add a 1–2 line **notes_summary** shown inside the ESP32 WebUI update prompt.
   - **Tag push:** Push a SemVer tag (`git tag -a v0.1.1 -m "Release v0.1.1" && git push origin v0.1.1`).

3. **One-time `release` branch setup & protection:** Create `release` from `main` once (`git checkout -b release origin/main && git push -u origin release`) — pushing it for the first time will trigger the initial automated release if releasable commits exist. In GitHub repository settings, consider protecting `release` (require pull requests + passing Quality Guard checks, and block force-pushes).

Every release is gated on the full Quality Guard CI (`.github/workflows/ci.yml`), verifies the ESP32-C6 OTA image fits inside the 1,984 KB dual-slot partition (`no_fs.csv`), and publishes 5 assets:

- `opendraft-esp32-c6-vX.Y.Z.bin` (OTA app image)
- `opendraft-esp32-c6-vX.Y.Z.factory.bin` (merged USB flashing image)
- `opendraft-xiao-nrf52840-vX.Y.Z.uf2` (XIAO ANT+ bridge UF2)
- `manifest.json` (compact metadata consumed by the ESP32-C6)
- `SHA256SUMS.txt`

### Quality Guards & PR Failure Reporting

Every pull request triggers `.github/workflows/ci.yml` (`lint`, `webui`, `esp32-c6`, `xiao-nrf52840`, and `pr-report`). On every run it updates a single sticky PR comment summarizing pass/fail status, **`lib/` and `webui/src/` line & branch test coverage** (with collapsible per-file tables), and collapsible failure log tails whenever any check fails.

### UART Bridge Protocol Summary

| Direction | Frame | Meaning |
| --- | --- | --- |
| `XIAO` → `ESP32-C6` | `HR,<bpm>,<device_id>,<beat_count>\n` | Live ANT+ heart rate reading |
| `XIAO` → `ESP32-C6` | `STATUS,SEARCHING\n` | Scanning for an ANT+ HR strap |
| `XIAO` → `ESP32-C6` | `STATUS,LOCKED,<device_id>\n` | Locked onto strap ID |
| `XIAO` → `ESP32-C6` | `STATUS,LOST\n` | Strap signal dropped; resuming search |
| `ESP32-C6` → `XIAO` | `SET_ID,<device_id>\n` | `0` = wildcard auto-connect, `1..65535` = lock to specific strap |

### Safe Flashing Procedure (Every Time!)

1. **Unplug** the 230V AC mains cable completely.
2. **Lift** the `ESP32-C6-DevKitM-1-N4` and/or `XIAO nRF52840` out of their female socket headers.
3. **Connect USB-C** (or bottom-pad SWD on the `XIAO`) and flash/debug safely on your desk.
4. **Disconnect USB-C / SWD** from both boards.
5. **Re-seat** both boards firmly into their socket headers (double-check orientation!).
6. **Close the insulated enclosure** before plugging 230V AC mains back in.

### Contributing & Keeping This Guide Current

- Follow [Conventional Commits](https://www.conventionalcommits.org/) (`feat:`, `fix:`, `docs:`, `test:`, `refactor:`, `chore:`).
- Update the matching spec in `docs/features/` **and** update this `docs/USER_GUIDE.md` in the same PR whenever hardware, wiring, build steps, config, APIs, or user-facing behavior changes.

---

## Part 3 — First-Time Setup & Using `opendraft-esp32`

> *Sections 1 (Wi-Fi Provisioning & WebUI Shell) and 2 (OTA Firmware Updates) are **Implemented**. Sections 3–6 (ANT+ HR, AC TRIAC Fan Control & TFT Status Display) describe the planned target behavior from specs [`001`](features/001-ant-plus-hr-receiver.md)–[`003`](features/003-hr-control-loop-and-percentile.md) and [`006`](features/006-tft-status-display.md).*

### 1. First Boot & Wi-Fi Setup *(Implemented)*

1. **First boot (Standalone AP mode):** On initial boot (no saved Wi-Fi config in NVS namespace `od_wifi`), the `ESP32-C6` starts an **open Wi-Fi Access Point** named **`opendraft`** (`192.168.4.1`). The onboard RGB LED (`GPIO8`) glows steady soft blue.
2. **Captive Portal / WebUI:** Join `opendraft` from your phone or laptop. Most phones open the setup UI automatically; otherwise browse to **`http://192.168.4.1`**.
3. **Standalone AP or Join Home Wi-Fi (STA):**
   - **Standalone AP:** Stay independent from your home router. Optionally customize the AP SSID and set a WPA2 password (8–63 characters).
   - **Join Existing Wi-Fi:** Tap **Scan Networks**, pick your 2.4 GHz network (or type a hidden SSID), enter the password, and tap **Test & Save Wi-Fi**. The controller tests credentials in **AP+STA mode** while keeping the AP online, then displays the new LAN IP and **`http://<hostname>.local`** link (default `opendraft.local`) before closing the AP ~4 seconds later.
   - **Automatic Fallback & Recovery:** If a saved home Wi-Fi network is unreachable (20s timeout), the controller falls back to AP mode and retries STA every 60 seconds in the background **only when zero clients are connected to the fallback AP**.
4. **Hardware Wi-Fi Reset (`BOOT` button / `GPIO9`):** Hold the onboard **`BOOT`** button for **5 seconds** to reset **Wi-Fi settings only** back to the default open `opendraft` AP (preserving future fan/HR/ANT+ NVS namespaces).
5. **Onboard RGB LED (`GPIO8`) Status Legend:**

| Color / Pattern | Meaning |
| --- | --- |
| Steady soft blue | Standalone AP mode (`192.168.4.1`) |
| Slow blue / amber pulse | Fallback AP mode (saved Wi-Fi unreachable) |
| Pulsing amber | Connecting to or testing Wi-Fi / switching modes |
| Steady soft green | Connected to home Wi-Fi (LAN) |
| Pulsing purple / cyan | OTA firmware update flashing or verifying (do not unplug power!) |
| Fast red / white blink | `BOOT` (`GPIO9`) held — keep holding for 5s Wi-Fi reset |

6. **Local WebUI Development (no hardware needed):** Run `make dev-webui` to preview the dashboard, Wi-Fi setup UI, and OTA update flow at `http://localhost:5173` backed by a stateful mock ESP32 API (use password `wrong` to simulate auth failure, or SSID `OfflineNet` to simulate missing network).

### 2. Over-the-Air (OTA) Firmware Updates *(Implemented)*

Once installed inside its sealed enclosure, you can update the `ESP32-C6` directly from the WebUI without removing the board:

- **Automatic checks (user-confirmed):** When connected to home Wi-Fi (`STA` mode), the controller checks GitHub Releases `manifest.json` ~20 seconds after connecting and every 6 hours thereafter (toggleable in the **Updates** tab). It **never installs or reboots automatically**.
- **Global update prompt:** When a newer stable release is found, a banner appears at the top of every tab with:
  - **Update Now** — opens a confirmation dialog warning not to unplug power, downloads the `.bin` over HTTPS (verified via Mozilla CA bundle, GitHub host allowlist, exact byte size, ESP32-C6 chip header, and SHA-256 digest), flashes the inactive A/B slot (`app0`/`app1`), and reboots (~15s).
  - **Not Now** — hides the banner for the current browser session.
  - **Skip vX.Y.Z** — persists in NVS (`od_ota`) to silence prompts until a newer release is published (still installable anytime from the **Updates** tab).
- **Manual `.bin` upload (offline / dev builds):** On the **Updates** tab, upload any compiled ESP32-C6 OTA `firmware.bin` (not `.factory.bin`). Works even in Standalone AP mode and allows downgrades, reinstalls, or `-dev` builds.
- **Safety interlock:** Both GitHub OTA and manual upload are refused (`409 Conflict`) while the fan is running.
- **Rollback safety:** After reboot, the controller marks the new slot valid once Wi-Fi and the HTTP server initialize cleanly.
- **OTA preferences isolation:** Holding `BOOT` (`GPIO9`) for 5 seconds resets only Wi-Fi settings (`od_wifi`), keeping `od_ota` settings intact.

| Endpoint | Purpose |
| --- | --- |
| `GET /api/ota` | Full OTA status, active slot (`app0`/`app1`), available release, progress & config |
| `POST /api/ota/check` | Trigger an immediate background GitHub Releases check |
| `POST /api/ota/install` | Approve download & installation of the discovered release |
| `POST /api/ota/skip` | Persist `skippedVersion` in NVS to mute the banner |
| `POST /api/ota/config` | Update `{ "autoCheck": true \| false }` |
| `POST /api/ota/upload` | Stream a raw `application/octet-stream` ESP32-C6 `.bin` image |

### 3. Pairing Your ANT+ Heart Rate Strap

- **Zero-config wildcard mode (default, `Device ID = 0`):** Wet the electrodes, put on your ANT+ chest or arm strap, and wait a few seconds. The `XIAO nRF52840` automatically transitions `SEARCHING` → `LOCKED` and live BPM appears in the WebUI.
- **Locking to one strap (optional):** If you ride near other cyclists or have multiple straps, enter or save your strap's 16-bit ANT+ **Device ID** in the WebUI. It is stored in `ESP32-C6` flash (NVS) and pushed to the `XIAO` via `SET_ID,<device_id>`.

### 4. Everyday Indoor Riding

- **Safe boot default:** On power-up, the fan stays **STOPPED** (`0%`) while still showing live heart rate so you can verify your strap before the fan spins up.
- **Start / Stop:** Tap **START FAN** to enable output and **STOP FAN** when cooling down.
- **AUTO vs. MANUAL mode:**
  - **`AUTO`:** Dynamically ramps fan speed from your smoothed heart rate.
  - **`MANUAL`:** Override directly to any `0–100%` speed.
- **Smooth, non-jerky response:** Instant BPM spikes are smoothed by a **120-second rolling 80th-percentile window** (zero heap allocations). The default linear curve ramps from **`120 bpm → 15%`** up to **`165 bpm → 100%`**, rate-limited (`500 ms` minimum interval, `2%` deadband) with minimum starting-speed protection so your fan never stalls.
- **Automatic safety shutoff:** If no ANT+ heart rate data arrives for **`10 seconds`**, the rolling HR window clears and the fan turns off cleanly (`0%`).

### 5. Tuning Curve & Local HTTP API

All settings (`MinHR`, `MaxHR`, `MinSpeed`, `MaxSpeed`, `WindowSeconds`, `Percentile`, and ANT+ `Device ID`) persist in `ESP32-C6` NVS across reboots and are editable from the WebUI or via the local REST/SSE API:

| Endpoint | Purpose |
| --- | --- |
| `GET /` | Embedded WebUI dashboard (shows firmware version) |
| `GET /api/state` | Current JSON snapshot (BPM, ANT+ status/ID, fan speed, mode, curve, version) |
| `GET /api/events` | Server-Sent Events (SSE) live stream |
| `POST /api/start`, `POST /api/stop` | Start or stop fan output |
| `POST /api/mode` | Switch between `AUTO` and `MANUAL` |
| `POST /api/speed` | Set manual speed (`0–100%`) |
| `POST /api/curve` | Update and persist HR curve & window settings |

### 6. On-Enclosure TFT Status Display *(Planned)*

The optional lid-mounted **`1.28" round 240×240 IPS TFT` (`GC9A01`)** shows an at-a-glance workout display using **270° open-bottom Sport Arc Gauges**:

- **Swapping 2-view carousel (default `4s`):**
  - **View 1 (`HR`):** Big **live instantaneous BPM**, curve-derived colored arc (**cyan** `< MinHR`, **green** lower ramp, **amber** upper ramp, **red** `≥ MaxHR`), a **small white arc dot** showing the 120s 80th-percentile smoothed HR driving the fan, and a compact **`FAN xx%`** pill in the bottom opening.
  - **View 2 (`FAN`):** Big **fan speed `%`** with a cool-blue → cyan → teal arc (`0–100%`), mode badge (`AUTO`/`MANUAL`), and a compact **`xxx BPM`** pill below.
  - **`MANUAL` + no HR strap:** Stays pinned on **View 2 (`FAN` + `NO HR` pill)** and resumes swapping automatically once an ANT+ strap locks.
- **Full-screen priority overlays:** **OTA Flashing** (`xx%` progress ring + `DO NOT UNPLUG`), **Boot Splash** (`opendraft` + version), **Wi-Fi AP Setup** (`SSID` + `192.168.4.1`), **`STOPPED` Standby** (still showing live BPM), and **Idle Sleep**.
- **WebUI / NVS settings (`od_disp`, `GET`/`POST /api/display`):** Configure `swapIntervalSec` (`0` = pin view, `2–30s`, default `4`), `pinnedView` (`hr`/`fan`), `rotation` (`0°`/`90°`/`180°`/`270°` for flexible lid mounting), and `idleSleepSec` (default `300s`, `0` = off). Holding `BOOT` (`GPIO9`) for 5s resets only Wi-Fi (`od_wifi`), keeping `od_disp` intact.
- **Lightweight & safe rendering:** Pure C++17 `240 × 16 px` band renderer (`7.68 KB` DMA buffer, zero heap, zero third-party GFX libs) over native ESP-IDF `SPI2` so Wi-Fi/OTA memory and AC TRIAC timing stay unaffected (see [ADR-0001](adr/0001-gc9a01-tile-renderer-and-native-spi2-driver.md)–[0003](adr/0003-gc9a01-wiring-and-enclosure-safety-isolation.md)).
- **Backlight behavior (7-pin breakout):** Because the 7-pin module has no `BLK` pin, its backlight LEDs stay lit whenever `VCC` is powered (idle sleep only blanks pixels via `DISPOFF`/`SLPIN`). Free pin `GPIO23` (`J3-4`) is reserved if you later add a MOSFET power switch.

---

## Part 4 — Troubleshooting Quick Reference

| Symptom | Likely Cause | What to Check / Fix |
| --- | --- | --- |
| Stuck on `SEARCHING`, no BPM | Strap not active, wrong network key, or UART wiring swapped | Moisten strap electrodes; confirm ANT+ Network Key in local `XIAO` build config; verify **crossover** wiring (`XIAO D6 TX → ESP32-C6 GPIO2`, `ESP32-C6 GPIO3 → XIAO D7 RX`) and shared `GND`. |
| Fan hums or won't start at low `%` | Below motor stall threshold or incompatible motor | Raise minimum starting speed (e.g., `20–30%`); verify fan uses a simple inductive AC motor (not BLDC/EC/inverter). |
| Fan creeps or won't turn off at `0%` | `Z-C` missing, wrong dimmer `VCC`, or internal snubber leakage | Confirm Dimmer `VCC` is **`3.3V`** (not `5V`), `Z-C` is on `GPIO6` with steady 100 Hz pulses (50 Hz mains), and `0%` suppresses all `PSM` pulses. Off-state bleed comes from a dimmer's *internal* TRIAC snubber (the external load-parallel RC snubber sits downstream of the TRIAC and does not cause off-state creep). |
| `ESP32-C6` won't boot or enter flash mode | External circuit pulling a strapping pin | Confirm nothing is wired to `GPIO4`, `GPIO5`, `GPIO8` (onboard RGB only), `GPIO9`, or `GPIO15`. Unplug mains and lift board from socket before flashing. |
| Can't open `http://opendraft.local` | mDNS blocked or Wi-Fi not joined | Check your router for the ESP32-C6's IP, or join its fallback provisioning Wi-Fi AP to re-enter credentials. |
| `XIAO nRF52840` unresponsive after custom stack flash | SoftDevice / bootloader memory mismatch | Unplug mains, lift `XIAO` from socket, erase and recover via bottom **SWD pads** (`SWDIO`, `SWDCLK`, `GND`, `3V3`). |

---

## Related Documentation

- [README.md](../README.md) — Project overview & safety notice
- [AGENTS.md](../AGENTS.md) — Contributor & AI agent workflow conventions
- [Hardware & Wiring Guide](hardware/esp32-c6-ac-dimmer-wiring.md) — Authoritative BOM, pin tables, clearances & commissioning checklist
- [Feature Specifications](features/README.md) — Detailed specs for features `001`–`006`
- [Architecture Decision Records](adr/README.md) — ADRs `0001`–`0004` (display renderer, UI, wiring safety & carrier PCB)
- [Carrier PCB (`100 × 80 mm`)](../hardware/pcb/README.md) — KiCad 10 project & JLCPCB fabrication files
- [opendraft Feature Reference](opendraft-features.md) — Mapping from the Go `opendraft` sister project
