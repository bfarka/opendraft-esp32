import { cleanup, fireEvent, render, screen } from "@testing-library/preact";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { UpdatesTab } from "./UpdatesTab";

function mockOtaStatus(overrides: Record<string, unknown> = {}) {
  return {
    state: "UPDATE_AVAILABLE",
    currentVersion: "0.1.0",
    activeSlot: "app0",
    autoCheck: true,
    skippedVersion: "",
    updateAvailable: true,
    bannerVisible: true,
    canInstall: true,
    fanRunning: false,
    latestVersion: "0.1.1",
    releaseNotes: "Fix Wi-Fi reconnect backoff",
    releaseUrl: "https://github.com/bfarka/opendraft-esp32/releases/tag/v0.1.1",
    firmwareSize: 1245184,
    bytesWritten: 0,
    totalBytes: 0,
    progress: 0,
    lastError: "",
    checkedOnce: true,
    lastCheckAgeMs: 5000,
    ...overrides,
  };
}

describe("UpdatesTab", () => {
  beforeEach(() => {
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

  it("renders firmware info, release notes, and toggles auto-check", async () => {
    const fetchMock = vi.spyOn(globalThis, "fetch").mockImplementation(async (input) => {
      const url = String(input);
      if (url === "/api/ota") {
        return new Response(JSON.stringify(mockOtaStatus()), { status: 200 });
      }
      if (url === "/api/ota/config") {
        return new Response(
          JSON.stringify({ ok: true, action: "OTA_CONFIG", message: "Updated" }),
          { status: 200 },
        );
      }
      return new Response("{}", { status: 404 });
    });

    render(<UpdatesTab staConnected={true} />);
    expect((await screen.findAllByText("v0.1.0")).length).toBeGreaterThanOrEqual(1);
    expect(screen.getByText("app0")).toBeTruthy();
    expect(screen.getByText("Fix Wi-Fi reconnect backoff")).toBeTruthy();

    const checkbox = screen.getByRole("checkbox") as HTMLInputElement;
    expect(checkbox.checked).toBe(true);
    fireEvent.click(checkbox);
    await vi.waitFor(() => {
      expect(fetchMock).toHaveBeenCalledWith(
        "/api/ota/config",
        expect.objectContaining({ method: "POST" }),
      );
    });
  });

  it("blocks update install while fan is running and shows AP hint when offline", async () => {
    vi.spyOn(globalThis, "fetch").mockResolvedValue(
      new Response(JSON.stringify(mockOtaStatus({ canInstall: false, fanRunning: true })), {
        status: 200,
      }),
    );

    render(<UpdatesTab staConnected={false} />);
    expect(await screen.findByText(/Stop the fan before installing/i)).toBeTruthy();
    expect(screen.getByText(/Connect to your home Wi-Fi/i)).toBeTruthy();
    expect((screen.getByRole("button", { name: "Update Now" }) as HTMLButtonElement).disabled).toBe(
      true,
    );
    expect(
      (screen.getByRole("button", { name: "Check for Updates" }) as HTMLButtonElement).disabled,
    ).toBe(true);
  });

  it("validates manual firmware file extension", async () => {
    vi.spyOn(globalThis, "fetch").mockResolvedValue(
      new Response(JSON.stringify(mockOtaStatus({ updateAvailable: false, state: "UP_TO_DATE" })), {
        status: 200,
      }),
    );

    render(<UpdatesTab staConnected={false} />);
    const input = await screen.findByLabelText(/Select ESP32-C6 firmware \.bin file/i);
    const badFile = new File([new Uint8Array([1, 2, 3])], "notes.txt", { type: "text/plain" });
    fireEvent.change(input, { target: { files: [badFile] } });
    expect(await screen.findByText(/compiled ESP32-C6 \.bin/i)).toBeTruthy();
  });

  it("shows confirmation dialog and triggers GitHub OTA install", async () => {
    const fetchMock = vi.spyOn(globalThis, "fetch").mockImplementation(async (input) => {
      const url = String(input);
      if (url === "/api/ota") {
        return new Response(JSON.stringify(mockOtaStatus()), { status: 200 });
      }
      if (url === "/api/ota/install") {
        return new Response(
          JSON.stringify({ ok: true, action: "OTA_INSTALL", message: "Downloading" }),
          { status: 202 },
        );
      }
      return new Response("{}", { status: 404 });
    });

    render(<UpdatesTab staConnected={true} />);
    const btn = await screen.findByRole("button", { name: "Update Now" });
    fireEvent.click(btn);
    expect(await screen.findByText("Install v0.1.1?")).toBeTruthy();
    fireEvent.click(screen.getByRole("button", { name: "Confirm Update" }));

    await vi.waitFor(() => {
      expect(fetchMock).toHaveBeenCalledWith(
        "/api/ota/install",
        expect.objectContaining({ method: "POST" }),
      );
    });
  });
});
