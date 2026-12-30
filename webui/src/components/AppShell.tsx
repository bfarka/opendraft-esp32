import { useEffect, useState } from "preact/hooks";
import { getState } from "../api/client";
import type { DeviceStateDto, WifiStatusDto } from "../api/types";
import { type ThemeMode, applyTheme, readStoredTheme, toggleTheme } from "../lib/theme";
import { DashboardTab } from "./DashboardTab";
import { WifiConfigTab } from "./WifiConfigTab";

type ActiveTab = "dashboard" | "wifi";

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

  useEffect(() => {
    let active = true;
    const refresh = async () => {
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
    void refresh();
    const timer = window.setInterval(() => {
      void refresh();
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
      </nav>

      <main>
        {tab === "dashboard" ? (
          <DashboardTab />
        ) : (
          <WifiConfigTab onStatusChange={handleWifiStatus} />
        )}
      </main>
    </div>
  );
}
