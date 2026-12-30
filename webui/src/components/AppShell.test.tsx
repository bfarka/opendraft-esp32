import { cleanup, fireEvent, render, screen } from "@testing-library/preact";
import { afterEach, describe, expect, it, vi } from "vitest";
import { AppShell } from "./AppShell";

describe("AppShell", () => {
  afterEach(() => {
    cleanup();
    vi.restoreAllMocks();
    localStorage.clear();
  });

  it("renders dashboard stub, switches tabs, and toggles theme", async () => {
    vi.spyOn(globalThis, "fetch").mockImplementation(async (input) => {
      const url = String(input);
      if (url === "/api/state") {
        return new Response(
          JSON.stringify({
            version: "0.1.0-dev",
            uptimeMs: 65000,
            wifi: {
              mode: "AP",
              state: "AP_STANDALONE",
              ssid: "opendraft",
              apSsid: "opendraft",
              staSsid: "",
              hostname: "opendraft",
              ip: "192.168.4.1",
              apIp: "192.168.4.1",
              rssi: 0,
              apClients: 1,
            },
            fan: { available: false, running: false, mode: "AUTO", speed: 0 },
            hr: { available: false, status: "UNAVAILABLE", bpm: 0, deviceId: 0 },
            ota: {
              state: "IDLE",
              updateAvailable: false,
              bannerVisible: false,
              latestVersion: "",
              progress: 0,
            },
          }),
          { status: 200 },
        );
      }
      if (url === "/api/wifi") {
        return new Response(
          JSON.stringify({
            mode: "AP",
            state: "AP_STANDALONE",
            hostname: "opendraft",
            apSsid: "opendraft",
            hasApPassword: false,
            staSsid: "",
            hasStaPassword: false,
            ip: "192.168.4.1",
            apIp: "192.168.4.1",
            rssi: 0,
            apClients: 1,
            staTest: { status: "IDLE", targetSsid: "", ip: "", error: "" },
          }),
          { status: 200 },
        );
      }
      if (url === "/api/ota") {
        return new Response(
          JSON.stringify({
            state: "IDLE",
            currentVersion: "0.1.0-dev",
            activeSlot: "app0",
            autoCheck: true,
            skippedVersion: "",
            updateAvailable: false,
            bannerVisible: false,
            canInstall: false,
            fanRunning: false,
            latestVersion: "",
            releaseNotes: "",
            releaseUrl: "",
            firmwareSize: 0,
            bytesWritten: 0,
            totalBytes: 0,
            progress: 0,
            lastError: "",
            checkedOnce: false,
            lastCheckAgeMs: 0,
          }),
          { status: 200 },
        );
      }
      return new Response("{}", { status: 404 });
    });

    render(<AppShell />);
    expect(await screen.findByText("v0.1.0-dev")).toBeTruthy();
    expect(screen.getByText("Fan Control")).toBeTruthy();
    expect(screen.getByText("ANT+ Heart Rate")).toBeTruthy();
    expect(screen.queryByText("Device & Network Status")).toBeNull();

    fireEvent.click(screen.getByRole("button", { name: /Switch to light theme/i }));
    expect(document.documentElement.dataset.theme).toBe("light");

    fireEvent.click(screen.getByRole("tab", { name: /Wi-Fi & Config/i }));
    expect(await screen.findByText("Wi-Fi Configuration")).toBeTruthy();
    expect(await screen.findByText("Network Status")).toBeTruthy();
    expect(screen.getByText("Standalone AP")).toBeTruthy();

    fireEvent.click(screen.getByRole("tab", { name: /Updates/i }));
    expect(await screen.findByText("Device Firmware")).toBeTruthy();
    expect(await screen.findByText("Manual Firmware Upload (.bin)")).toBeTruthy();
  });

  it("shows global update banner and supports Not Now and Skip", async () => {
    let bannerVisible = true;
    vi.spyOn(globalThis, "fetch").mockImplementation(async (input) => {
      const url = String(input);
      if (url === "/api/state") {
        return new Response(
          JSON.stringify({
            version: "0.1.0",
            uptimeMs: 12000,
            wifi: {
              mode: "STA",
              state: "STA_CONNECTED",
              ssid: "HomeWiFi",
              apSsid: "opendraft",
              staSsid: "HomeWiFi",
              hostname: "opendraft",
              ip: "192.168.1.42",
              apIp: "192.168.4.1",
              rssi: -52,
              apClients: 0,
            },
            fan: { available: false, running: false, mode: "AUTO", speed: 0 },
            hr: { available: false, status: "UNAVAILABLE", bpm: 0, deviceId: 0 },
            ota: {
              state: "UPDATE_AVAILABLE",
              updateAvailable: true,
              bannerVisible,
              latestVersion: "0.1.1",
              progress: 0,
            },
          }),
          { status: 200 },
        );
      }
      if (url === "/api/ota/skip") {
        bannerVisible = false;
        return new Response(JSON.stringify({ ok: true, action: "OTA_SKIP", message: "Skipped" }), {
          status: 200,
        });
      }
      return new Response("{}", { status: 404 });
    });

    render(<AppShell />);
    expect(await screen.findByText(/Update available: v0\.1\.0 → v0\.1\.1/i)).toBeTruthy();
    fireEvent.click(screen.getByRole("button", { name: "Skip v0.1.1" }));
    await vi.waitFor(() => {
      expect(screen.queryByText(/Update available: v0\.1\.0 → v0\.1\.1/i)).toBeNull();
    });
  });
});
