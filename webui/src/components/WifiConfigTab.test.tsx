import { cleanup, fireEvent, render, screen, waitFor } from "@testing-library/preact";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import type { WifiStatusDto } from "../api/types";
import { WifiConfigTab } from "./WifiConfigTab";

function baseWifiStatus(overrides: Partial<WifiStatusDto> = {}): WifiStatusDto {
  return {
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
    ...overrides,
  };
}

describe("WifiConfigTab", () => {
  beforeEach(() => {
    // happy-dom lacks HTMLDialogElement.showModal in older versions; polyfill minimally for unit tests.
    if (!HTMLDialogElement.prototype.showModal) {
      HTMLDialogElement.prototype.showModal = function showModal() {
        this.setAttribute("open", "");
      };
    }
    if (!HTMLDialogElement.prototype.close) {
      HTMLDialogElement.prototype.close = function close(returnValue?: string) {
        if (returnValue !== undefined) this.returnValue = returnValue;
        this.removeAttribute("open");
        this.dispatchEvent(new Event("close"));
      };
    }
  });

  afterEach(() => {
    cleanup();
    vi.restoreAllMocks();
  });

  it("scans networks, selects an SSID, and shows STA test success banner", async () => {
    let current = baseWifiStatus();
    const fetchMock = vi.spyOn(globalThis, "fetch").mockImplementation(async (input, init) => {
      const url = String(input);
      const method = init?.method ?? "GET";

      if (url === "/api/wifi" && method === "GET") {
        return new Response(JSON.stringify(current), { status: 200 });
      }
      if (url === "/api/wifi/scan" && method === "POST") {
        return new Response(
          JSON.stringify({
            ok: true,
            action: "SCAN_STARTED",
            message: "Scanning",
            apSsid: "opendraft",
            apIp: "192.168.4.1",
          }),
          { status: 202 },
        );
      }
      if (url === "/api/wifi/scan" && method === "GET") {
        return new Response(
          JSON.stringify({
            status: "DONE",
            networks: [{ ssid: "PainCave-2.4G", rssi: -46, secure: true, channel: 6 }],
          }),
          { status: 200 },
        );
      }
      if (url === "/api/wifi" && method === "POST") {
        current = baseWifiStatus({
          mode: "STA",
          state: "TRANSITION_TO_STA",
          staSsid: "PainCave-2.4G",
          hasStaPassword: true,
          ip: "192.168.1.42",
          staTest: {
            status: "SUCCEEDED",
            targetSsid: "PainCave-2.4G",
            ip: "192.168.1.42",
            error: "",
          },
        });
        return new Response(
          JSON.stringify({
            ok: true,
            action: "TEST_STA",
            message: "Testing connection to PainCave-2.4G",
            apSsid: "opendraft",
            apIp: "192.168.4.1",
          }),
          { status: 202 },
        );
      }
      return new Response("{}", { status: 404 });
    });

    render(<WifiConfigTab />);
    await screen.findByText("Wi-Fi Configuration");
    expect(screen.getByText("Network Status")).toBeTruthy();
    expect(screen.getByText("Standalone AP")).toBeTruthy();
    expect(screen.getByText("192.168.4.1")).toBeTruthy();

    fireEvent.click(screen.getByRole("radio", { name: /Join Existing Wi-Fi/i }));
    fireEvent.click(screen.getByRole("button", { name: /Scan Networks/i }));

    const networkBtn = await screen.findByRole("button", { name: /PainCave-2\.4G/i });
    fireEvent.click(networkBtn);

    fireEvent.input(screen.getByLabelText("Wi-Fi Password"), { target: { value: "zwiftpass1" } });
    fireEvent.click(screen.getByRole("button", { name: /Test & Save Wi-Fi/i }));

    await waitFor(() => {
      expect(screen.getAllByText(/192\.168\.1\.42/).length).toBeGreaterThanOrEqual(1);
    });
    expect(screen.getByRole("link", { name: "http://opendraft.local/" })).toBeTruthy();
    expect(screen.getByRole("link", { name: "http://192.168.1.42/" })).toBeTruthy();
    expect(fetchMock).toHaveBeenCalled();
  });

  it("shows validation error when submitting invalid AP hostname", async () => {
    vi.spyOn(globalThis, "fetch").mockResolvedValue(
      new Response(JSON.stringify(baseWifiStatus()), { status: 200 }),
    );
    render(<WifiConfigTab />);
    await screen.findByText("Wi-Fi Configuration");
    expect(screen.getByText("Network Status")).toBeTruthy();
    expect(screen.getByText("Standalone AP")).toBeTruthy();
    expect(screen.getByText("192.168.4.1")).toBeTruthy();

    fireEvent.input(screen.getByLabelText("mDNS Hostname"), { target: { value: "-invalid" } });
    fireEvent.click(screen.getByRole("button", { name: /Save Access Point Settings/i }));

    expect(await screen.findByText(/cannot start or end with a hyphen/i)).toBeTruthy();
  });

  it("shows fallback banner and resets Wi-Fi through confirmation dialog", async () => {
    const fetchMock = vi.spyOn(globalThis, "fetch").mockImplementation(async (input, init) => {
      const url = String(input);
      const method = init?.method ?? "GET";
      if (url === "/api/wifi" && method === "GET") {
        return new Response(
          JSON.stringify(
            baseWifiStatus({
              mode: "STA",
              state: "AP_FALLBACK",
              staSsid: "OldHome",
              hasStaPassword: true,
              staTest: {
                status: "FAILED",
                targetSsid: "OldHome",
                ip: "",
                error: "Authentication failed",
              },
            }),
          ),
          { status: 200 },
        );
      }
      if (url === "/api/wifi/reset" && method === "POST") {
        return new Response(
          JSON.stringify({
            ok: true,
            action: "RESET_AP",
            message: "Resetting Wi-Fi back to open Access Point opendraft",
            apSsid: "opendraft",
            apIp: "192.168.4.1",
          }),
          { status: 200 },
        );
      }
      return new Response("{}", { status: 404 });
    });

    render(<WifiConfigTab />);
    expect(await screen.findByText(/Fallback Access Point active/i)).toBeTruthy();
    expect(screen.getByText(/Authentication failed/i)).toBeTruthy();

    fireEvent.click(screen.getByRole("button", { name: /Forget Wi-Fi & Reset to Open AP/i }));
    const dialog = screen.getByRole("dialog");
    expect(dialog.hasAttribute("open")).toBe(true);

    // Simulate confirming dialog reset.
    const dlg = dialog as HTMLDialogElement;
    dlg.close("reset");

    await waitFor(() => {
      expect(fetchMock).toHaveBeenCalledWith(
        "/api/wifi/reset",
        expect.objectContaining({ method: "POST" }),
      );
    });
  });
});
