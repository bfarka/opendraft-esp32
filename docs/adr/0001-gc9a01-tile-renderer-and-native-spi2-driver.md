# 0001: GC9A01 Zero-Dependency Tile Renderer & Native ESP-IDF SPI2 Driver

- **Status:** Accepted
- **Date:** 2026-12-31

## Context

`opendraft-esp32` targets the **`ESP32-C6-DevKitM-1-N4`** built with pinned `pioarduino/platform-espressif32` (`61.04.00`, Arduino v4.0.0 / ESP-IDF v6.1.1):

- **Flash budget:** 4 MB total with dual-slot OTA (`no_fs.csv`), leaving **1,984 KB per app slot**.
- **SRAM budget:** ~512 KB shared across Wi-Fi, `esp_http_server`, mDNS, and mbedTLS for HTTPS GitHub Releases OTA updates. A full 240×240 RGB565 framebuffer consumes **115,200 bytes (112.5 KB)** — too costly to allocate statically alongside TLS.
- **Real-time determinism:** Leading-edge AC TRIAC dimming (`GPIO6` `Z-C` IRQ, `GPIO7` `PSM` gate trigger) requires uninterrupted microsecond-level timing, and `AGENTS.md` forbids dynamic heap allocation inside the control loop.
- **Off-target testability:** Pure domain logic in `lib/` must compile without Arduino/ESP-IDF headers and pass Unity tests under ASan/UBSan on `native`.
- **Ecosystem stability:** Arduino v4.0 / ESP-IDF v6.1.1 is recent; third-party Arduino display libraries frequently break on major ESP-IDF transitions.

## Decision

1. **Pure C++17 horizontal band/tile software renderer (`lib/display/`):**
   - Renders into a static **`240 × 16 px` RGB565** band buffer (**7,680 bytes**, DMA-capable; 15 horizontal bands cover 240×240).
   - Tracks dirty bands so unchanged regions skip redraw and SPI transfer.
   - Implements fixed-point / LUT anti-aliased 270° arc rasterization, compact 1-bit/2-bit RLE bitmap digits and icons (heart, fan, Wi-Fi, ANT+, lock), and rounded-pill primitives.
   - **Zero heap allocations** and zero Arduino/ESP-IDF headers — unit-testable on `native` using deterministic pixel/CRC32 hash verification.
2. **Thin native ESP-IDF SPI2 transport (`src/`):**
   - `Gc9a01SpiDriver` wraps built-in ESP-IDF `driver/spi_master.h` (`SPI2_HOST`, write-only, no `MISO`, DMA enabled, up to 40 MHz clock).
   - Uses non-blocking / DMA-queued transactions without disabling global interrupts, keeping `GPIO6` / `GPIO7` TRIAC timing unaffected.
   - Handles display initialization, software rotation (`MADCTL` for `0°`/`90°`/`180°`/`270°`), and idle sleep (`DISPOFF` / `SLPIN`).
3. **Zero third-party GFX dependencies:**
   - Avoids pulling external Arduino display frameworks into `platformio.ini`, matching the project's minimal-dependency philosophy (mirroring `esp_http_server` and `lib/webui` `JsonWriter`).

## Consequences

### Positive
- Saves ~105 KB of SRAM vs. a full framebuffer, preserving ample headroom for Wi-Fi + HTTPS OTA TLS.
- Minimal flash footprint inside the 1,984 KB OTA slot.
- Immune to third-party display library breakage across `pioarduino` / ESP-IDF upgrades.
- 100% off-target testable on `native` (dirty-band logic, state machine, and deterministic rendered output hashes) under ASan/UBSan.
- Does not interfere with AC TRIAC zero-cross interrupts.

### Negative / Tradeoffs
- Requires authoring and maintaining a small, purpose-built arc/bitmap/pill renderer instead of reusing generic widget libraries.
- Full-screen transitions take 15 DMA band flushes (still fast at 40 MHz SPI2: ~1.15 Mbit per frame → ~30 ms theoretical bus time).

### Risks
- **SPI band tearing or flicker on full view swaps:** Mitigated by keeping the frame swap cadence calm (default `4s`), using high SPI2 clock (20–40 MHz), and only flushing dirty bands during steady-state updates (~1–2 Hz).
- **Font/bitmap legibility on round 240×240 screen:** Mitigated by generating crisp, high-contrast anti-aliased hero digits and verifying rendered frames via `native` PPM/PNG snapshot tests before bench testing.

## Alternatives Considered

- **`LVGL v9` + ESP-IDF SPI2 transport:** Rich built-in arc widgets and animations, but significantly heavier flash/RAM footprint against the 1,984 KB OTA slot, extra configuration complexity, and harder lightweight `native` testing under ASan/UBSan.
- **`LovyanGFX` / `Arduino_GFX`:** Fast ready-made primitives and DMA support, but carries third-party compatibility risk with `pioarduino 61.04.00` (Arduino v4.0 / ESP-IDF v6.1.1) and tighter coupling to Arduino/SDK headers.
- **Full 240×240 RGB565 framebuffer (115.2 KB):** Simplifies rendering but risks starving heap during concurrent Wi-Fi + HTTPS/TLS OTA downloads.

## References

- [Feature 006: Round 1.28" GC9A01 TFT Status Display](../features/006-tft-status-display.md)
- [ADR-0002: Swapping 270° Gauge Carousel, Curve-Derived Zones & Priority Overlays](0002-swapping-gauge-carousel-and-priority-overlays.md)
- [ADR-0003: 7-Pin GC9A01 Wiring, Power Safety & DC-Zone Enclosure Isolation](0003-gc9a01-wiring-and-enclosure-safety-isolation.md)
- [`AGENTS.md`](../../AGENTS.md)
