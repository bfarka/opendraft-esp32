import { useEffect, useRef, useState } from "preact/hooks";
import {
  getWifi,
  getWifiScan,
  resetWifiConfig,
  saveWifiConfig,
  startWifiScan,
} from "../api/client";
import type { WifiConfigPatch, WifiMode, WifiScanNetwork, WifiStatusDto } from "../api/types";
import { type WifiFormErrors, signalBars, validateWifiForm } from "../lib/validation";

interface WifiConfigTabProps {
  onStatusChange?: (status: WifiStatusDto) => void;
}

function wifiStateLabel(state: string): string {
  switch (state) {
    case "AP_STANDALONE":
      return "Standalone AP";
    case "AP_FALLBACK":
      return "Fallback AP";
    case "STA_CONNECTED":
      return "Connected (LAN)";
    case "STA_CONNECTING":
      return "Connecting…";
    case "STA_TESTING":
      return "Testing Wi-Fi…";
    case "TRANSITION_TO_STA":
      return "Switching to LAN…";
    case "SWITCHING_TO_AP":
      return "Switching to AP…";
    default:
      return state;
  }
}

interface PasswordInputProps {
  id: string;
  name: string;
  value: string;
  visible: boolean;
  disabled: boolean;
  invalid: boolean;
  describedBy: string;
  onValueChange: (value: string) => void;
}

function PasswordInput({
  id,
  name,
  value,
  visible,
  disabled,
  invalid,
  describedBy,
  onValueChange,
}: PasswordInputProps) {
  const commonProps = {
    id,
    name,
    value,
    disabled,
    autoComplete: "new-password",
    "aria-invalid": (invalid ? "true" : "false") as "true" | "false",
    "aria-describedby": describedBy,
    onInput: (e: Event) => onValueChange((e.currentTarget as HTMLInputElement).value),
  };
  return visible ? (
    <input {...commonProps} type="text" />
  ) : (
    <input {...commonProps} type="password" />
  );
}

export function WifiConfigTab({ onStatusChange }: WifiConfigTabProps) {
  const [status, setStatus] = useState<WifiStatusDto | null>(null);
  const [mode, setMode] = useState<WifiMode>("AP");
  const [apSsid, setApSsid] = useState("opendraft");
  const [apPassword, setApPassword] = useState("");
  const [clearApPassword, setClearApPassword] = useState(false);
  const [showApPassword, setShowApPassword] = useState(false);

  const [staSsid, setStaSsid] = useState("");
  const [staPassword, setStaPassword] = useState("");
  const [clearStaPassword, setClearStaPassword] = useState(false);
  const [showStaPassword, setShowStaPassword] = useState(false);

  const [hostname, setHostname] = useState("opendraft");

  const [errors, setErrors] = useState<WifiFormErrors>({});
  const [notice, setNotice] = useState<{ tone: "ok" | "warn" | "danger"; text: string } | null>(
    null,
  );
  const [submitting, setSubmitting] = useState(false);

  const [scanning, setScanning] = useState(false);
  const [networks, setNetworks] = useState<WifiScanNetwork[]>([]);
  const [scanMessage, setScanMessage] = useState("");

  const resetDialogRef = useRef<HTMLDialogElement>(null);
  const pollTimerRef = useRef<number | null>(null);
  const scanTimerRef = useRef<number | null>(null);
  const onStatusChangeRef = useRef(onStatusChange);
  onStatusChangeRef.current = onStatusChange;

  const applyLoadedStatus = (next: WifiStatusDto, hydrateForm: boolean) => {
    setStatus(next);
    onStatusChangeRef.current?.(next);
    if (hydrateForm) {
      setMode(next.mode);
      setApSsid(next.apSsid);
      setStaSsid(next.staSsid);
      setHostname(next.hostname);
    }
  };

  useEffect(() => {
    let active = true;
    const loadInitial = async () => {
      try {
        const next = await getWifi();
        if (active) {
          setStatus(next);
          onStatusChangeRef.current?.(next);
          setMode(next.mode);
          setApSsid(next.apSsid);
          setStaSsid(next.staSsid);
          setHostname(next.hostname);
        }
      } catch (err) {
        if (active) {
          setNotice({
            tone: "danger",
            text: err instanceof Error ? err.message : "Failed to load Wi-Fi status.",
          });
        }
      }
    };
    void loadInitial();
    return () => {
      active = false;
      if (pollTimerRef.current !== null) window.clearTimeout(pollTimerRef.current);
      if (scanTimerRef.current !== null) window.clearTimeout(scanTimerRef.current);
    };
  }, []);

  const pollWifiStatus = (delayMs = 800, remaining = 25) => {
    if (pollTimerRef.current !== null) window.clearTimeout(pollTimerRef.current);
    if (remaining <= 0) return;
    pollTimerRef.current = window.setTimeout(async () => {
      try {
        const next = await getWifi();
        applyLoadedStatus(next, false);
        const busy =
          next.state === "STA_TESTING" ||
          next.state === "TRANSITION_TO_STA" ||
          next.state === "SWITCHING_TO_AP" ||
          next.staTest.status === "TESTING";
        if (busy) {
          pollWifiStatus(900, remaining - 1);
        }
      } catch {
        // Expected briefly if the ESP32 drops AP to finish switching to LAN.
        pollWifiStatus(1500, remaining - 1);
      }
    }, delayMs);
  };

  const pollScanResults = (remaining = 20) => {
    if (scanTimerRef.current !== null) window.clearTimeout(scanTimerRef.current);
    if (remaining <= 0) {
      setScanning(false);
      setScanMessage("Scan timed out. Please try again.");
      return;
    }
    scanTimerRef.current = window.setTimeout(async () => {
      try {
        const res = await getWifiScan();
        if (res.status === "SCANNING") {
          pollScanResults(remaining - 1);
          return;
        }
        setScanning(false);
        setNetworks(res.networks);
        setScanMessage(
          res.networks.length === 0
            ? "No networks found."
            : `Found ${res.networks.length} network${res.networks.length === 1 ? "" : "s"}.`,
        );
      } catch (err) {
        setScanning(false);
        setScanMessage(err instanceof Error ? err.message : "Scan failed.");
      }
    }, 600);
  };

  const handleScan = async () => {
    setScanning(true);
    setScanMessage("Scanning nearby 2.4 GHz networks…");
    try {
      await startWifiScan();
      pollScanResults();
    } catch (err) {
      setScanning(false);
      setScanMessage(err instanceof Error ? err.message : "Could not start scan.");
    }
  };

  const handleSubmit = async (event: Event) => {
    event.preventDefault();
    setNotice(null);

    const validationErrors = validateWifiForm({
      mode,
      apSsid,
      apPassword,
      clearApPassword,
      staSsid,
      staPassword,
      clearStaPassword,
      hostname,
    });
    setErrors(validationErrors);

    const firstErrorField = Object.keys(validationErrors)[0];
    if (firstErrorField) {
      document.getElementById(`wifi-${firstErrorField}`)?.focus();
      return;
    }

    const patch: WifiConfigPatch = {
      mode,
      apSsid,
      hostname: hostname.toLowerCase(),
    };
    if (clearApPassword) {
      patch.clearApPassword = true;
    } else if (apPassword.length > 0) {
      patch.apPassword = apPassword;
    }
    if (mode === "STA") {
      patch.staSsid = staSsid;
      if (clearStaPassword) {
        patch.clearStaPassword = true;
      } else if (staPassword.length > 0) {
        patch.staPassword = staPassword;
      }
    }

    setSubmitting(true);
    try {
      const resp = await saveWifiConfig(patch);
      setApPassword("");
      setStaPassword("");
      setClearApPassword(false);
      setClearStaPassword(false);
      setNotice({
        tone: resp.action === "TEST_STA" ? "warn" : "ok",
        text: resp.message,
      });
      const latest = await getWifi();
      applyLoadedStatus(latest, false);
      pollWifiStatus(600);
    } catch (err) {
      setNotice({
        tone: "danger",
        text: err instanceof Error ? err.message : "Failed to save Wi-Fi settings.",
      });
    } finally {
      setSubmitting(false);
    }
  };

  const handleResetConfirm = async () => {
    setSubmitting(true);
    setNotice(null);
    try {
      const resp = await resetWifiConfig();
      setMode("AP");
      setApSsid(resp.apSsid);
      setApPassword("");
      setClearApPassword(false);
      setStaSsid("");
      setStaPassword("");
      setClearStaPassword(false);
      setHostname("opendraft");
      setErrors({});
      setNotice({ tone: "warn", text: resp.message });
      pollWifiStatus(700, 10);
    } catch (err) {
      setNotice({
        tone: "danger",
        text: err instanceof Error ? err.message : "Reset failed.",
      });
    } finally {
      setSubmitting(false);
    }
  };

  const handleDialogClose = () => {
    const dialog = resetDialogRef.current;
    if (!dialog) return;
    const choice = dialog.returnValue;
    dialog.returnValue = "";
    if (choice === "reset") {
      void handleResetConfirm();
    }
  };

  const staTest = status?.staTest;

  return (
    <div class="stack" role="tabpanel" id="panel-wifi" aria-labelledby="tab-wifi">
      {status?.state === "AP_FALLBACK" && (
        <output class="banner" data-tone="warn">
          <strong>Fallback Access Point active.</strong> Could not reach{" "}
          <strong>{status.staSsid || "saved Wi-Fi"}</strong>. Update credentials below or keep using
          Standalone AP mode. The controller retries your saved network every 60 seconds when no
          clients are connected to this AP.
        </output>
      )}

      {staTest && staTest.status !== "IDLE" && (
        <output
          class="banner"
          data-tone={
            staTest.status === "SUCCEEDED" ? "ok" : staTest.status === "FAILED" ? "danger" : "warn"
          }
          aria-live="polite"
        >
          {staTest.status === "TESTING" && (
            <>
              Testing connection to <strong>{staTest.targetSsid}</strong> while keeping this Access
              Point online…
            </>
          )}
          {staTest.status === "SUCCEEDED" && (
            <>
              Connected to <strong>{staTest.targetSsid}</strong>! New IP:{" "}
              <strong>{staTest.ip}</strong>. This Access Point will close shortly — open{" "}
              <a href={`http://${status.hostname}.local/`}>http://{status.hostname}.local/</a> or{" "}
              <a href={`http://${staTest.ip}/`}>http://{staTest.ip}/</a> on your LAN.
            </>
          )}
          {staTest.status === "FAILED" && (
            <>
              Could not join <strong>{staTest.targetSsid}</strong>: {staTest.error}
            </>
          )}
        </output>
      )}

      {notice && (
        <output class="banner" data-tone={notice.tone} aria-live="polite">
          {notice.text}
        </output>
      )}

      {status && (
        <section class="card" aria-labelledby="network-status-heading">
          <h2 id="network-status-heading" class="card-title">
            Network Status
          </h2>
          <dl class="kv-grid">
            <div class="kv">
              <dt>Wi-Fi State</dt>
              <dd>{wifiStateLabel(status.state)}</dd>
            </div>
            <div class="kv">
              <dt>Network SSID</dt>
              <dd>{(status.state === "STA_CONNECTED" ? status.staSsid : status.apSsid) || "—"}</dd>
            </div>
            <div class="kv">
              <dt>IP Address</dt>
              <dd>{status.ip || "—"}</dd>
            </div>
            <div class="kv">
              <dt>mDNS Address</dt>
              <dd>{status.hostname}.local</dd>
            </div>
            <div class="kv">
              <dt>{status.state === "STA_CONNECTED" ? "Signal Strength" : "AP Clients"}</dt>
              <dd>
                {status.state === "STA_CONNECTED"
                  ? `${status.rssi} dBm (${signalBars(status.rssi)})`
                  : String(status.apClients)}
              </dd>
            </div>
          </dl>
        </section>
      )}

      <form class="stack" onSubmit={handleSubmit} noValidate aria-labelledby="wifi-form-heading">
        <section class="card">
          <h2 id="wifi-form-heading" class="card-title">
            Wi-Fi Configuration
          </h2>
          <p class="card-subtitle">
            Run standalone as its own Access Point or join your home 2.4 GHz Wi-Fi network.
          </p>

          <fieldset class="fieldset">
            <legend>Wi-Fi Mode</legend>
            <div class="mode-options">
              <label class="mode-option">
                <input
                  type="radio"
                  name="mode"
                  value="AP"
                  checked={mode === "AP"}
                  onChange={() => setMode("AP")}
                />
                <div>
                  <strong>Standalone Access Point</strong>
                  <span>Connect directly to the ESP32 at 192.168.4.1.</span>
                </div>
              </label>

              <label class="mode-option">
                <input
                  type="radio"
                  name="mode"
                  value="STA"
                  checked={mode === "STA"}
                  onChange={() => setMode("STA")}
                />
                <div>
                  <strong>Join Existing Wi-Fi</strong>
                  <span>Connect to your home router with automatic AP fallback.</span>
                </div>
              </label>
            </div>
          </fieldset>
        </section>

        {mode === "STA" && (
          <section class="card" aria-labelledby="sta-section-heading">
            <div class="scan-header">
              <h2 id="sta-section-heading" class="card-title">
                Home Wi-Fi Network
              </h2>
              <button type="button" class="btn" onClick={handleScan} disabled={scanning}>
                {scanning ? "Scanning…" : "Scan Networks"}
              </button>
            </div>
            {scanMessage && (
              <output class="hint" aria-live="polite">
                {scanMessage}
              </output>
            )}

            {networks.length > 0 && (
              <ul class="scan-list" aria-label="Nearby Wi-Fi networks">
                {networks.map((net) => (
                  <li key={net.ssid}>
                    <button
                      type="button"
                      class="scan-item"
                      aria-pressed={staSsid === net.ssid}
                      onClick={() => {
                        setStaSsid(net.ssid);
                        setErrors((prev) => ({ ...prev, staSsid: undefined }));
                      }}
                    >
                      <span>{net.ssid}</span>
                      <span class="scan-meta">
                        {net.secure ? "Locked" : "Open"} · {signalBars(net.rssi)} ({net.rssi} dBm)
                      </span>
                    </button>
                  </li>
                ))}
              </ul>
            )}

            <div class="field">
              <label for="wifi-staSsid">Network Name (SSID)</label>
              <span id="staSsid-hint" class="hint">
                Select a scanned network above or enter a hidden SSID manually.
              </span>
              <input
                type="text"
                id="wifi-staSsid"
                name="staSsid"
                value={staSsid}
                onInput={(e) => {
                  setStaSsid((e.currentTarget as HTMLInputElement).value);
                  setErrors((prev) => ({ ...prev, staSsid: undefined }));
                }}
                maxLength={32}
                required
                autoCorrect="off"
                autoCapitalize="none"
                spellcheck={false}
                aria-invalid={errors.staSsid ? "true" : "false"}
                aria-describedby={errors.staSsid ? "staSsid-hint staSsid-error" : "staSsid-hint"}
              />
              {errors.staSsid && (
                <p id="staSsid-error" class="error-msg">
                  <span role="img" aria-label="Error">
                    !
                  </span>{" "}
                  {errors.staSsid}
                </p>
              )}
            </div>

            <div class="field">
              <label for="wifi-staPassword">Wi-Fi Password</label>
              <span id="staPassword-hint" class="hint">
                {status?.hasStaPassword
                  ? "A password is saved. Leave blank to keep it, or enter a new one."
                  : "Leave blank for an open network, or enter 8–63 characters."}
              </span>
              <div class="input-row">
                <PasswordInput
                  id="wifi-staPassword"
                  name="staPassword"
                  value={staPassword}
                  visible={showStaPassword}
                  disabled={clearStaPassword}
                  invalid={Boolean(errors.staPassword)}
                  describedBy={
                    errors.staPassword ? "staPassword-hint staPassword-error" : "staPassword-hint"
                  }
                  onValueChange={(value) => {
                    setStaPassword(value);
                    setErrors((prev) => ({ ...prev, staPassword: undefined }));
                  }}
                />
                <button
                  type="button"
                  class="btn"
                  aria-pressed={showStaPassword}
                  aria-label={showStaPassword ? "Hide Wi-Fi password" : "Show Wi-Fi password"}
                  onClick={() => setShowStaPassword((v) => !v)}
                >
                  {showStaPassword ? "Hide" : "Show"}
                </button>
              </div>
              {errors.staPassword && (
                <p id="staPassword-error" class="error-msg">
                  <span role="img" aria-label="Error">
                    !
                  </span>{" "}
                  {errors.staPassword}
                </p>
              )}
              {status?.hasStaPassword && (
                <label class="checkbox-row">
                  <input
                    type="checkbox"
                    checked={clearStaPassword}
                    onChange={(e) => {
                      const checked = (e.currentTarget as HTMLInputElement).checked;
                      setClearStaPassword(checked);
                      if (checked) setStaPassword("");
                    }}
                  />
                  Remove saved Wi-Fi password (open network)
                </label>
              )}
            </div>
          </section>
        )}

        <section class="card" aria-labelledby="ap-section-heading">
          <h2 id="ap-section-heading" class="card-title">
            Access Point &amp; Device Name
          </h2>
          <p class="card-subtitle">
            Used in Standalone AP mode, automatic fallback mode, and mDNS discovery.
          </p>

          <div class="field">
            <label for="wifi-apSsid">Access Point SSID</label>
            <span id="apSsid-hint" class="hint">
              1 to 32 characters (default: opendraft).
            </span>
            <input
              type="text"
              id="wifi-apSsid"
              name="apSsid"
              value={apSsid}
              onInput={(e) => {
                setApSsid((e.currentTarget as HTMLInputElement).value);
                setErrors((prev) => ({ ...prev, apSsid: undefined }));
              }}
              maxLength={32}
              required
              autoCorrect="off"
              autoCapitalize="none"
              spellcheck={false}
              aria-invalid={errors.apSsid ? "true" : "false"}
              aria-describedby={errors.apSsid ? "apSsid-hint apSsid-error" : "apSsid-hint"}
            />
            {errors.apSsid && (
              <p id="apSsid-error" class="error-msg">
                <span role="img" aria-label="Error">
                  !
                </span>{" "}
                {errors.apSsid}
              </p>
            )}
          </div>

          <div class="field">
            <label for="wifi-apPassword">Access Point Password (optional)</label>
            <span id="apPassword-hint" class="hint">
              {status?.hasApPassword
                ? "WPA2 password is set. Leave blank to keep it."
                : "Empty keeps the AP open. Enter 8–63 characters to require WPA2."}
            </span>
            <div class="input-row">
              <PasswordInput
                id="wifi-apPassword"
                name="apPassword"
                value={apPassword}
                visible={showApPassword}
                disabled={clearApPassword}
                invalid={Boolean(errors.apPassword)}
                describedBy={
                  errors.apPassword ? "apPassword-hint apPassword-error" : "apPassword-hint"
                }
                onValueChange={(value) => {
                  setApPassword(value);
                  setErrors((prev) => ({ ...prev, apPassword: undefined }));
                }}
              />
              <button
                type="button"
                class="btn"
                aria-pressed={showApPassword}
                aria-label={showApPassword ? "Hide AP password" : "Show AP password"}
                onClick={() => setShowApPassword((v) => !v)}
              >
                {showApPassword ? "Hide" : "Show"}
              </button>
            </div>
            {errors.apPassword && (
              <p id="apPassword-error" class="error-msg">
                <span role="img" aria-label="Error">
                  !
                </span>{" "}
                {errors.apPassword}
              </p>
            )}
            {status?.hasApPassword && (
              <label class="checkbox-row">
                <input
                  type="checkbox"
                  checked={clearApPassword}
                  onChange={(e) => {
                    const checked = (e.currentTarget as HTMLInputElement).checked;
                    setClearApPassword(checked);
                    if (checked) setApPassword("");
                  }}
                />
                Remove AP password (open Access Point)
              </label>
            )}
          </div>

          <div class="field">
            <label for="wifi-hostname">mDNS Hostname</label>
            <span id="hostname-hint" class="hint">
              Reachable at http://{hostname.toLowerCase() || "opendraft"}.local
            </span>
            <input
              type="text"
              id="wifi-hostname"
              name="hostname"
              value={hostname}
              onInput={(e) => {
                setHostname((e.currentTarget as HTMLInputElement).value);
                setErrors((prev) => ({ ...prev, hostname: undefined }));
              }}
              maxLength={32}
              required
              autoCorrect="off"
              autoCapitalize="none"
              spellcheck={false}
              aria-invalid={errors.hostname ? "true" : "false"}
              aria-describedby={errors.hostname ? "hostname-hint hostname-error" : "hostname-hint"}
            />
            {errors.hostname && (
              <p id="hostname-error" class="error-msg">
                <span role="img" aria-label="Error">
                  !
                </span>{" "}
                {errors.hostname}
              </p>
            )}
          </div>

          <div class="btn-row">
            <button type="submit" class="btn btn-primary" disabled={submitting}>
              {submitting
                ? "Applying…"
                : mode === "STA"
                  ? "Test & Save Wi-Fi"
                  : "Save Access Point Settings"}
            </button>
          </div>
        </section>
      </form>

      <section class="card card-danger" aria-labelledby="danger-heading">
        <h2 id="danger-heading" class="card-title">
          Reset Wi-Fi Settings
        </h2>
        <p class="card-subtitle">
          Forgets saved Wi-Fi credentials and restores the default open Access Point (
          <strong>opendraft</strong>). You can also hold the onboard <strong>BOOT</strong> button (
          <code>GPIO9</code>) for 5 seconds.
        </p>
        <button
          type="button"
          class="btn btn-danger"
          disabled={submitting}
          onClick={() => resetDialogRef.current?.showModal()}
        >
          Forget Wi-Fi &amp; Reset to Open AP
        </button>
      </section>

      <dialog ref={resetDialogRef} aria-labelledby="reset-dialog-title" onClose={handleDialogClose}>
        <h1 id="reset-dialog-title">Reset Wi-Fi to default open AP?</h1>
        <p>
          Saved Wi-Fi credentials, AP password, and custom hostname will be cleared. Future fan and
          ANT+ settings are preserved.
        </p>
        <form method="dialog" class="dialog-actions">
          <button type="submit" value="cancel" class="btn">
            Cancel
          </button>
          <button type="submit" value="reset" class="btn btn-danger">
            Reset Wi-Fi
          </button>
        </form>
      </dialog>
    </div>
  );
}
