import { useEffect, useRef, useState } from "preact/hooks";
import { getState, installOtaUpdate, skipOtaVersion } from "../api/client";
import type { DeviceStateDto, WifiStatusDto } from "../api/types";
import { type ThemeMode, applyTheme, readStoredTheme, toggleTheme } from "../lib/theme";
import { DashboardTab } from "./DashboardTab";
import { UpdatesTab } from "./UpdatesTab";
import { WifiConfigTab } from "./WifiConfigTab";

type ActiveTab = "dashboard" | "wifi" | "updates";

function pillTone(state: string | undefined): "ok" | "warn" | "info" {
  if (state === "STA_CONNECTED") return "ok";
  if (state === "AP_FALLBACK" || state === "STA_CONNECTING" || state === "STA_TESTING") {
    return "warn";
  }
  return "info";
}

function pillText(device: DeviceStateDto | null): string {
  if (!device) return "Connecting…";
  if (device.wifi.state === "STA_CONNECTED") return `LAN · ${device.wifi.ip}`;
  if (device.wifi.state === "AP_FALLBACK") return `Fallback AP · ${device.wifi.apIp}`;
  if (device.wifi.state === "STA_TESTING") return "Testing Wi-Fi…";
  if (device.wifi.state === "STA_CONNECTING") return "Connecting…";
  return `AP · ${device.wifi.apIp}`;
}

export function AppShell() {
  const [theme, setTheme] = useState<ThemeMode>(() => readStoredTheme());
  const [tab, setTab] = useState<ActiveTab>("dashboard");
  const [device, setDevice] = useState<DeviceStateDto | null>(null);
  const [autoSelectedFallback, setAutoSelectedFallback] = useState(false);
  const [dismissedVersion, setDismissedVersion] = useState("");
  const bannerDialogRef = useRef<HTMLDialogElement>(null);

  useEffect(() => {
    applyTheme(theme);
    const onStorage = (event: StorageEvent) => {
      if (event.key === "color-scheme") {
        const next = readStoredTheme();
        setTheme(next);
        applyTheme(next);
      }
    };
    window.addEventListener("storage", onStorage);
    return () => window.removeEventListener("storage", onStorage);
  }, [theme]);

  const refreshState = async () => {
    try {
      const next = await getState();
      setDevice(next);
      if (next.wifi.state === "AP_FALLBACK" && !autoSelectedFallback) {
        setTab("wifi");
        setAutoSelectedFallback(true);
      }
    } catch {
      // Ignore transient offline polls while radio transitions or reboots.
    }
  };

  useEffect(() => {
    let active = true;
    const poll = async () => {
      try {
        const next = await getState();
        if (!active) return;
        setDevice(next);
        if (next.wifi.state === "AP_FALLBACK" && !autoSelectedFallback) {
          setTab("wifi");
          setAutoSelectedFallback(true);
        }
      } catch {
        // Ignore transient offline polls while radio transitions.
      }
    };
    void poll();
    const timer = window.setInterval(() => {
      void poll();
    }, 5000);
    return () => {
      active = false;
      window.clearInterval(timer);
    };
  }, [autoSelectedFallback]);

  const handleWifiStatus = (wifi: WifiStatusDto) => {
    setDevice((prev) =>
      prev
        ? {
            ...prev,
            wifi: {
              mode: wifi.mode,
              state: wifi.state,
              ssid: wifi.state === "STA_CONNECTED" ? wifi.staSsid : wifi.apSsid,
              apSsid: wifi.apSsid,
              staSsid: wifi.staSsid,
              hostname: wifi.hostname,
              ip: wifi.ip,
              apIp: wifi.apIp,
              rssi: wifi.rssi,
              apClients: wifi.apClients,
            },
          }
        : prev,
    );
  };

  const showUpdateBanner =
    Boolean(device?.ota?.bannerVisible) &&
    Boolean(device?.ota?.latestVersion) &&
    dismissedVersion !== device?.ota?.latestVersion;

  const handleSkipFromBanner = async () => {
    try {
      await skipOtaVersion();
      await refreshState();
    } catch {
      // Leave banner visible if request fails.
    }
  };

  const handleConfirmBannerInstall = async () => {
    bannerDialogRef.current?.close();
    try {
      await installOtaUpdate();
      setTab("updates");
      await refreshState();
    } catch {
      setTab("updates");
    }
  };

  return (
    <div class="shell">
      <header class="header">
        <div class="brand">
          <div class="brand-mark" aria-hidden="true">
            <svg viewBox="0 0 24 24" width="20" height="20" fill="currentColor">
              <title>OpenDraft</title>
              <path d="M12 10.5a1.5 1.5 0 1 0 0 3 1.5 1.5 0 0 0 0-3Zm0-2c0-4.2 5.4-5.4 5.4-2.1 0 2.6-2.9 3.1-5.4 2.1Zm3.5 3.5c4.2 0 5.4 5.4 2.1 5.4-2.6 0-3.1-2.9-2.1-5.4Zm-3.5 3.5c0 4.2-5.4 5.4-5.4 2.1 0-2.6 2.9-3.1 5.4-2.1Zm-3.5-3.5c-4.2 0-5.4-5.4-2.1-5.4 2.6 0 3.1 2.9 2.1 5.4Z" />
            </svg>
          </div>
          <div>
            <h1 class="brand-title">OpenDraft</h1>
            <div class="brand-meta">
              <span>{device ? `v${device.version}` : "ESP32-C6"}</span>
            </div>
          </div>
        </div>

        <div class="header-actions">
          <span class="pill" data-tone={pillTone(device?.wifi.state)}>
            <span class="pill-dot" aria-hidden="true" />
            <span>{pillText(device)}</span>
          </span>
          <button
            type="button"
            class="icon-btn"
            aria-pressed={theme === "light"}
            aria-label={theme === "dark" ? "Switch to light theme" : "Switch to dark theme"}
            onClick={() => setTheme((prev) => toggleTheme(prev))}
          >
            {theme === "dark" ? "☀" : "☾"}
          </button>
        </div>
      </header>

      {showUpdateBanner && device && (
        <section class="banner ota-banner" data-tone="info" aria-label="Firmware update available">
          <div class="ota-banner-text">
            <strong>
              Update available: v{device.version} → v{device.ota.latestVersion}
            </strong>
          </div>
          <div class="ota-banner-actions">
            <button
              type="button"
              class="btn btn-primary btn-sm"
              onClick={() => bannerDialogRef.current?.showModal()}
            >
              Update Now
            </button>
            <button
              type="button"
              class="btn btn-sm"
              onClick={() => setDismissedVersion(device.ota.latestVersion)}
            >
              Not Now
            </button>
            <button type="button" class="btn btn-sm" onClick={() => void handleSkipFromBanner()}>
              Skip v{device.ota.latestVersion}
            </button>
          </div>
        </section>
      )}

      <nav class="tabs" role="tablist" aria-label="Main sections">
        <button
          type="button"
          id="tab-dashboard"
          class="tab"
          role="tab"
          aria-selected={tab === "dashboard"}
          aria-controls="panel-dashboard"
          onClick={() => setTab("dashboard")}
        >
          Dashboard
        </button>
        <button
          type="button"
          id="tab-wifi"
          class="tab"
          role="tab"
          aria-selected={tab === "wifi"}
          aria-controls="panel-wifi"
          onClick={() => setTab("wifi")}
        >
          Wi-Fi &amp; Config
        </button>
        <button
          type="button"
          id="tab-updates"
          class="tab"
          role="tab"
          aria-selected={tab === "updates"}
          aria-controls="panel-updates"
          onClick={() => setTab("updates")}
        >
          Updates
          {device?.ota?.bannerVisible && <span class="tab-dot" aria-label="Update available" />}
        </button>
      </nav>

      <main>
        {tab === "dashboard" ? (
          <DashboardTab />
        ) : tab === "wifi" ? (
          <WifiConfigTab onStatusChange={handleWifiStatus} />
        ) : (
          <UpdatesTab
            staConnected={device?.wifi.state === "STA_CONNECTED"}
            onStateChanged={() => void refreshState()}
          />
        )}
      </main>

      <dialog ref={bannerDialogRef} aria-labelledby="banner-install-title">
        <h1 id="banner-install-title">Install v{device?.ota?.latestVersion}?</h1>
        <p>
          Do not unplug power during the update. The firmware will be verified via SHA-256 and the
          fan controller will reboot (~15 seconds).
        </p>
        <div class="dialog-actions">
          <button type="button" class="btn" onClick={() => bannerDialogRef.current?.close()}>
            Cancel
          </button>
          <button
            type="button"
            class="btn btn-primary"
            onClick={() => void handleConfirmBannerInstall()}
          >
            Confirm Update
          </button>
        </div>
      </dialog>
    </div>
  );
}
