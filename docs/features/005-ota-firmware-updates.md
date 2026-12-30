# 005: GitHub Releases & User-Confirmed OTA Firmware Updates

- **Status:** Implemented
- **Created:** 2026-12-30
- **Updated:** 2026-12-30

## Problem

Once the `ESP32-C6` controller is sealed inside its mains-rated enclosure, lifting the board out for USB-C flashing on every bug fix ("fix") or new release ("release") is inconvenient and error-prone. Users need a safe, repeatable way to publish firmware releases via GitHub Actions and install updates over Wi-Fi directly from the WebUI—while retaining full control over when (and whether) an update installs, plus an offline manual `.bin` upload path for AP-only setups and local development builds.

## User Story

As an indoor cyclist maintaining `opendraft-esp32`, I want to cut `fix` (`patch`), `release` (`minor`), `major`, or `custom` versions via GitHub Actions, have my Wi-Fi-connected `ESP32-C6` automatically check for new releases, and ask me in the WebUI before installing (with a manual `.bin` upload option as fallback) so that keeping the firmware current is safe, effortless, and under my explicit control.

## Acceptance Criteria

### GitHub Releases & Versioning

- [x] Inject `OPENDRAFT_VERSION` at build time via `scripts/pio_version.py` (defaulting to `0.1.0-dev` locally) without committing version-bump commits to `main`.
- [x] Provide `.github/workflows/release.yml` triggered automatically on push/merge to the dedicated `release` branch (using Conventional Commits bump inference: `!`/`BREAKING CHANGE:` → `major`, `feat` → `minor`, `fix`/`perf`/`revert`/`chore(deps)` → `patch`; non-releasable commits skipped cleanly), plus manual `workflow_dispatch` (`fix`, `release`, `major`, `custom`, optional `draft` flag and `notes_summary`) and SemVer tag pushes (`v*.*.*`).
- [x] Gate every release on full CI (`.github/workflows/ci.yml`: `lint`, `webui`, `esp32-c6`, `xiao-nrf52840`), with `ci.yml` also running on PRs targeting `release`, and defer git tag creation until a draft release is published.
- [x] Resolve the previous release baseline using stable SemVer tags only (`latest-stable-tag`), ignoring prerelease tags (`-rc`, `-beta`, etc.) during commit analysis and notes generation.
- [x] Publish 5 release assets on public GitHub Releases:
  - `opendraft-esp32-c6-vX.Y.Z.bin` (OTA image, verified ≤ 1,984 KB)
  - `opendraft-esp32-c6-vX.Y.Z.factory.bin` (merged USB image for fresh flashing)
  - `opendraft-xiao-nrf52840-vX.Y.Z.uf2` (XIAO ANT+ bridge UF2)
  - `manifest.json` (< 1 KB flat JSON metadata consumed by the ESP32-C6)
  - `SHA256SUMS.txt`

### ESP32-C6 OTA Core & Runtime

- [x] Persist OTA settings (`auto_check`, `skipped_version`) in isolated NVS namespace `od_ota` so the 5-second `BOOT` (`GPIO9`) Wi-Fi reset preserves OTA preferences.
- [x] Implement pure C++17, zero-heap domain logic in `lib/ota/` (SemVer 2.0.0 parser/comparator, strict `manifest.json` parser/validator with GitHub HTTPS allowlist, ESP32-C6 image header check, and OTA state machine) covered by `native` Unity tests under ASan/UBSan/LSan.
- [x] Automatically check `https://github.com/bfarka/opendraft-esp32/releases/latest/download/manifest.json` ~20 seconds after entering `STA_CONNECTED`, then every 6 hours (with 15-minute backoff on transient errors), when `auto_check` is enabled.
- [x] Never auto-install or auto-reboot without explicit user confirmation.
- [x] Verify TLS certificates using the built-in Mozilla root CA bundle (`esp_crt_bundle_attach`), allow only `https://github.com/...` and `https://*.githubusercontent.com/...` redirects (max 5 hops), stream into the inactive A/B OTA slot (`app0`/`app1` on `no_fs.csv`, 1,984 KB each), and verify exact byte size + SHA-256 digest before switching the boot partition.
- [x] Support manual local `.bin` upload via `POST /api/ota/upload` (works in both STA and AP modes; allows downgrades, reinstalls, and `-dev` builds; validates ESP32-C6 image header and partition size).
- [x] Refuse both GitHub OTA and manual upload with `409 Conflict` while the fan is running (safety interlock wired for Features 002/003).
- [x] Pulse the onboard RGB LED (`GPIO8`) purple/cyan while downloading, uploading, or verifying firmware.
- [x] Mark the booted app slot valid via `esp_ota_mark_app_valid_cancel_rollback()` once Wi-Fi and HTTP server initialize cleanly.
- [x] Expose HTTP API endpoints: extended `GET /api/state` (compact `ota` object), `GET /api/ota`, `POST /api/ota/check`, `POST /api/ota/install`, `POST /api/ota/upload`, `POST /api/ota/skip`, and `POST /api/ota/config`.

### WebUI Prompt & Updates Tab

- [x] Show a global "Update available" banner across all tabs whenever `updateAvailable && latestVersion !== skippedVersion`, with **Update Now** (native `<dialog>` confirmation), **Not Now** (session dismissal), and **Skip vX.Y.Z** (persisted in NVS until a newer release exists).
- [x] Add a dedicated 3rd **Updates** tab (with notification dot when an unskipped update is available) showing running version, active partition slot (`app0`/`app1`), auto-check toggle, **Check for Updates** button, GitHub release card, **Manual Firmware Upload (`.bin`)** card, unified live progress bar (`Downloading` / `Uploading` / `Verifying` / `Rebooting`), and automatic post-reboot reconnect polling.
- [x] Provide a stateful mock OTA flow in `webui/mock/apiPlugin.ts` (`make dev-webui`) and Vitest unit tests covering the banner, confirmation modal, skip, auto-check toggle, manual `.bin` upload, and error/interlock states.

## Design & Architecture

- **Build-Time Versioning & Release Helpers (`scripts/`):**
  - `scripts/pio_version.py` — PlatformIO pre-script reading `OPENDRAFT_VERSION` (default `0.1.0-dev`).
  - `scripts/release_helper.py` (+ `scripts/test_release_helper.py`) — stable SemVer tag selection (`latest-stable-tag`), Conventional Commits bump inference (`infer-bump`), SemVer bump calculator, commit note summarizer, `manifest.json` generator, and `SHA256SUMS.txt` writer with strict OTA slot size enforcement.
- **Pure C++17 Domain Libraries (`lib/`):**
  - `lib/config/include/opendraft/ota_config.h` — `OtaConfig` and `OtaConfigStore` interface.
  - `lib/ota/` — `semver`, `ota_manifest`, and `ota_state_machine` (zero Arduino/ESP-IDF headers, zero heap).
  - `lib/wifi/src/status_led.cpp` — adds purple/cyan OTA flashing LED priority (below 5s reset-hold feedback).
  - `lib/webui/` — extends `parseFlatJsonObject` bounds (`2048` B body, `255` B string) and adds OTA API JSON encoders/decoders.
- **ESP32-C6 Hardware Adapters (`src/`):**
  - `NvsOtaConfigStore` (`Preferences` namespace `"od_ota"`).
  - `OtaManager` — thread-safe coordinator spawning one-shot FreeRTOS worker tasks for HTTPS manifest check and streaming download/flash using `esp_http_client` (`buffer_size = 2048`), `esp_crt_bundle_attach`, TF-PSA-Crypto SHA-256 (`<psa/crypto.h>`), and `esp_ota_ops`.
  - `HttpServer` — adds `/api/ota*` routes including streaming raw binary `POST /api/ota/upload`.
- **Frontend (`webui/`):**
  - Extends `AppShell.tsx` with a 3-tab grid (`Dashboard`, `Wi-Fi & Config`, `Updates`) and global update prompt banner.
  - Adds `UpdatesTab.tsx` using native `<dialog>` confirmation and `<progress>` indicator with zero new npm dependencies.

## Out of Scope

- Automatic unattended installation or reboot without user consent.
- Pre-release / beta channel opt-in toggle in the WebUI (stable releases only in Milestone 1; pre-releases can still be flashed manually via `.bin` upload).
- Ed25519 cryptographic signature verification (TLS CA bundle + URL allowlist + SHA-256 + image header validation cover Milestone 1 without external signing key management).
- OTA updates for the `XIAO nRF52840` over UART (the `.uf2` artifact is attached to GitHub Releases for manual USB flashing).
- Private GitHub repository authentication (PAT storage).

## Open Questions

- None — all design decisions confirmed.
