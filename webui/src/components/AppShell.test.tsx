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
  });
});
