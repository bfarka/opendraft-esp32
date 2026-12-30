import { useEffect, useRef, useState } from "preact/hooks";
import {
  checkOtaUpdates,
  getOta,
  getState,
  installOtaUpdate,
  saveOtaConfig,
  skipOtaVersion,
  uploadOtaFirmware,
} from "../api/client";
import type { OtaState, OtaStatusDto } from "../api/types";

const MAX_OTA_BYTES = 0x1f0000; // 1,984 KB

interface UpdatesTabProps {
  staConnected: boolean;
  onStateChanged?: () => void;
}

function formatBytes(bytes: number): string {
  if (bytes <= 0) return "0 KB";
  return `${Math.round(bytes / 1024)} KB`;
}

function otaStateLabel(state: OtaState): string {
  switch (state) {
    case "IDLE":
      return "Idle";
    case "CHECKING":
      return "Checking…";
    case "UP_TO_DATE":
      return "Up to date";
    case "UPDATE_AVAILABLE":
      return "Update available";
    case "DOWNLOADING":
      return "Downloading…";
    case "UPLOADING":
      return "Uploading…";
    case "VERIFYING":
      return "Verifying…";
    case "REBOOTING":
      return "Rebooting…";
    case "ERROR":
      return "Error";
  }
}

export function UpdatesTab({ staConnected, onStateChanged }: UpdatesTabProps) {
  const [ota, setOta] = useState<OtaStatusDto | null>(null);
  const [notice, setNotice] = useState<{ tone: "ok" | "warn" | "danger"; text: string } | null>(
    null,
  );
  const [busyAction, setBusyAction] = useState(false);
  const [selectedFile, setSelectedFile] = useState<File | null>(null);
  const [fileError, setFileError] = useState("");
  const [uploading, setUploading] = useState(false);
  const [uploadPercent, setUploadPercent] = useState(0);
  const [waitingReboot, setWaitingReboot] = useState(false);
  const [rebootTargetVersion, setRebootTargetVersion] = useState("");

  const installDialogRef = useRef<HTMLDialogElement>(null);
  const uploadDialogRef = useRef<HTMLDialogElement>(null);
  const pollTimerRef = useRef<number | null>(null);
  const onStateChangedRef = useRef(onStateChanged);
  onStateChangedRef.current = onStateChanged;

  const stopPolling = () => {
    if (pollTimerRef.current !== null) {
      window.clearTimeout(pollTimerRef.current);
      pollTimerRef.current = null;
    }
  };

  const loadOta = async (): Promise<OtaStatusDto | null> => {
    try {
      const next = await getOta();
      setOta(next);
      onStateChangedRef.current?.();
      return next;
    } catch (err) {
      setNotice({
        tone: "danger",
        text: err instanceof Error ? err.message : "Failed to load firmware update status.",
      });
      return null;
    }
  };

  const startRebootPolling = (targetVersion: string, remaining = 40) => {
    stopPolling();
    setWaitingReboot(true);
    setRebootTargetVersion(targetVersion);
    let sawOffline = false;

    const step = async (left: number) => {
      if (left <= 0) {
        setWaitingReboot(false);
        setNotice({
          tone: "warn",
          text: "Controller is taking longer than expected to reconnect. Refresh the page to check.",
        });
        return;
      }
      try {
        const st = await getState();
        const upgraded =
          (targetVersion && st.version === targetVersion) ||
          (sawOffline && st.ota.state !== "REBOOTING");
        if (upgraded) {
          setWaitingReboot(false);
          setNotice({
            tone: "ok",
            text: `Firmware updated! Controller is back online running v${st.version}.`,
          });
          void loadOta();
          return;
        }
        if (st.ota.state !== "REBOOTING") {
          sawOffline = true;
        }
      } catch {
        sawOffline = true;
      }
      pollTimerRef.current = window.setTimeout(() => {
        void step(left - 1);
      }, 1500);
    };

    pollTimerRef.current = window.setTimeout(() => {
      void step(remaining);
    }, 1500);
  };

  const pollActiveOta = (remaining = 60) => {
    stopPolling();
    if (remaining <= 0) return;
    pollTimerRef.current = window.setTimeout(async () => {
      try {
        const next = await getOta();
        setOta(next);
        onStateChangedRef.current?.();
        if (next.state === "REBOOTING") {
          startRebootPolling(next.latestVersion || rebootTargetVersion);
          return;
        }
        if (
          next.state === "CHECKING" ||
          next.state === "DOWNLOADING" ||
          next.state === "UPLOADING" ||
          next.state === "VERIFYING"
        ) {
          pollActiveOta(remaining - 1);
        }
      } catch {
        pollActiveOta(remaining - 1);
      }
    }, 1000);
  };

  useEffect(() => {
    let active = true;
    const init = async () => {
      try {
        const next = await getOta();
        if (!active) return;
        setOta(next);
        onStateChangedRef.current?.();
        if (next.state === "REBOOTING") {
          setWaitingReboot(true);
          setRebootTargetVersion(next.latestVersion);
          const pollBoot = (left: number, sawOffline: boolean) => {
            if (!active) return;
            if (left <= 0) {
              setWaitingReboot(false);
              setNotice({
                tone: "warn",
                text: "Controller is taking longer than expected to reconnect. Refresh the page to check.",
              });
              return;
            }
            pollTimerRef.current = window.setTimeout(async () => {
              if (!active) return;
              let nextSawOffline = sawOffline;
              try {
                const st = await getState();
                const upgraded =
                  (next.latestVersion && st.version === next.latestVersion) ||
                  (nextSawOffline && st.ota.state !== "REBOOTING");
                if (upgraded) {
                  setWaitingReboot(false);
                  setNotice({
                    tone: "ok",
                    text: `Firmware updated! Controller is back online running v${st.version}.`,
                  });
                  const refreshed = await getOta();
                  if (active) {
                    setOta(refreshed);
                    onStateChangedRef.current?.();
                  }
                  return;
                }
                if (st.ota.state !== "REBOOTING") nextSawOffline = true;
              } catch {
                nextSawOffline = true;
              }
              pollBoot(left - 1, nextSawOffline);
            }, 1500);
          };
          pollBoot(40, false);
        } else if (
          next.state === "CHECKING" ||
          next.state === "DOWNLOADING" ||
          next.state === "UPLOADING" ||
          next.state === "VERIFYING"
        ) {
          const pollBusy = (left: number) => {
            if (!active || left <= 0) return;
            pollTimerRef.current = window.setTimeout(async () => {
              if (!active) return;
              try {
                const updated = await getOta();
                if (!active) return;
                setOta(updated);
                onStateChangedRef.current?.();
                if (
                  updated.state === "CHECKING" ||
                  updated.state === "DOWNLOADING" ||
                  updated.state === "UPLOADING" ||
                  updated.state === "VERIFYING"
                ) {
                  pollBusy(left - 1);
                }
              } catch {
                pollBusy(left - 1);
              }
            }, 1000);
          };
          pollBusy(60);
        }
      } catch (err) {
        if (active) {
          setNotice({
            tone: "danger",
            text: err instanceof Error ? err.message : "Failed to load firmware update status.",
          });
        }
      }
    };
    void init();
    return () => {
      active = false;
      if (pollTimerRef.current !== null) {
        window.clearTimeout(pollTimerRef.current);
        pollTimerRef.current = null;
      }
    };
  }, []);

  const handleCheck = async () => {
    setNotice(null);
    setBusyAction(true);
    try {
      await checkOtaUpdates();
      await loadOta();
      pollActiveOta();
    } catch (err) {
      setNotice({
        tone: "danger",
        text: err instanceof Error ? err.message : "Failed to start update check.",
      });
    } finally {
      setBusyAction(false);
    }
  };

  const handleToggleAutoCheck = async (checked: boolean) => {
    setNotice(null);
    try {
      await saveOtaConfig({ autoCheck: checked });
      await loadOta();
    } catch (err) {
      setNotice({
        tone: "danger",
        text: err instanceof Error ? err.message : "Failed to update auto-check setting.",
      });
    }
  };

  const handleSkip = async () => {
    setNotice(null);
    setBusyAction(true);
    try {
      const res = await skipOtaVersion();
      setNotice({ tone: "ok", text: res.message });
      await loadOta();
    } catch (err) {
      setNotice({
        tone: "danger",
        text: err instanceof Error ? err.message : "Failed to skip version.",
      });
    } finally {
      setBusyAction(false);
    }
  };

  const handleConfirmGithubInstall = async () => {
    installDialogRef.current?.close();
    setNotice(null);
    setBusyAction(true);
    try {
      const target = ota?.latestVersion ?? "";
      setRebootTargetVersion(target);
      await installOtaUpdate();
      await loadOta();
      pollActiveOta();
    } catch (err) {
      setNotice({
        tone: "danger",
        text: err instanceof Error ? err.message : "Failed to start firmware install.",
      });
    } finally {
      setBusyAction(false);
    }
  };

  const handleFileChange = (event: Event) => {
    const input = event.currentTarget as HTMLInputElement;
    const file = input.files?.[0] ?? null;
    setFileError("");
    if (!file) {
      setSelectedFile(null);
      return;
    }
    if (!file.name.toLowerCase().endsWith(".bin")) {
      setSelectedFile(null);
      setFileError("Please select a compiled ESP32-C6 .bin firmware file.");
      return;
    }
    if (file.size === 0 || file.size > MAX_OTA_BYTES) {
      setSelectedFile(null);
      setFileError(`Firmware file must be between 1 byte and ${formatBytes(MAX_OTA_BYTES)}.`);
      return;
    }
    setSelectedFile(file);
  };

  const handleConfirmUpload = async () => {
    uploadDialogRef.current?.close();
    if (!selectedFile) return;
    setNotice(null);
    setUploading(true);
    setUploadPercent(0);
    try {
      await uploadOtaFirmware(selectedFile, (pct) => setUploadPercent(pct));
      setUploadPercent(100);
      setSelectedFile(null);
      startRebootPolling("");
    } catch (err) {
      setNotice({
        tone: "danger",
        text: err instanceof Error ? err.message : "Firmware upload failed.",
      });
    } finally {
      setUploading(false);
    }
  };

  const isTransferActive =
    uploading ||
    waitingReboot ||
    ota?.state === "DOWNLOADING" ||
    ota?.state === "UPLOADING" ||
    ota?.state === "VERIFYING" ||
    ota?.state === "REBOOTING";

  const activeProgress = uploading ? uploadPercent : (ota?.progress ?? 0);
  const fanBlocked = Boolean(ota?.fanRunning);
  const isSkippedLatest =
    Boolean(ota?.updateAvailable) &&
    Boolean(ota?.skippedVersion) &&
    ota?.skippedVersion === ota?.latestVersion;

  return (
    <div class="stack" role="tabpanel" id="panel-updates" aria-labelledby="tab-updates">
      {notice && (
        <output class="banner" data-tone={notice.tone} aria-live="polite">
          {notice.text}
        </output>
      )}

      {ota?.state === "ERROR" && ota.lastError && !isTransferActive && (
        <div class="banner" data-tone="danger" role="alert">
          Last update error: {ota.lastError}
        </div>
      )}

      {fanBlocked && (
        <output class="banner" data-tone="warn">
          Stop the fan before installing or uploading firmware.
        </output>
      )}

      <section class="card" aria-labelledby="firmware-status-heading">
        <div class="scan-header">
          <h2 id="firmware-status-heading" class="card-title">
            Device Firmware
          </h2>
          <span class="badge">{ota ? otaStateLabel(ota.state) : "Loading"}</span>
        </div>

        <dl class="kv-grid">
          <div class="kv">
            <dt>Running Version</dt>
            <dd>{ota ? `v${ota.currentVersion}` : "—"}</dd>
          </div>
          <div class="kv">
            <dt>Active OTA Slot</dt>
            <dd>{ota ? ota.activeSlot : "—"}</dd>
          </div>
        </dl>

        <label class="checkbox-row" htmlFor="ota-auto-check">
          <input
            id="ota-auto-check"
            type="checkbox"
            checked={ota?.autoCheck ?? true}
            disabled={!ota || isTransferActive}
            onChange={(event) =>
              void handleToggleAutoCheck((event.currentTarget as HTMLInputElement).checked)
            }
          />
          <span>Check automatically when connected to Wi-Fi (every 6 hours)</span>
        </label>

        <div class="btn-row">
          <button
            type="button"
            class="btn"
            disabled={!staConnected || busyAction || isTransferActive || ota?.state === "CHECKING"}
            onClick={() => void handleCheck()}
          >
            {ota?.state === "CHECKING" ? "Checking…" : "Check for Updates"}
          </button>
        </div>

        {!staConnected && (
          <p class="hint" style={{ marginBlockStart: "0.55rem", marginBlockEnd: 0 }}>
            Connect to your home Wi-Fi (STA mode) to check GitHub Releases. Manual .bin upload still
            works in AP mode.
          </p>
        )}
      </section>

      {isTransferActive && (
        <section class="card" aria-labelledby="ota-progress-heading">
          <h2 id="ota-progress-heading" class="card-title">
            {waitingReboot || ota?.state === "REBOOTING"
              ? "Rebooting Controller…"
              : ota?.state === "VERIFYING"
                ? "Verifying Firmware…"
                : uploading || ota?.state === "UPLOADING"
                  ? "Uploading Firmware…"
                  : "Downloading Firmware…"}
          </h2>
          <p class="card-subtitle">
            {waitingReboot || ota?.state === "REBOOTING"
              ? "Waiting for the ESP32-C6 to come back online with the new firmware (~15s)."
              : "Do not unplug power while flashing is in progress."}
          </p>
          <progress
            class="progress-bar"
            max={100}
            value={waitingReboot || ota?.state === "REBOOTING" ? 100 : activeProgress}
            aria-label="Firmware update progress"
          />
          <div class="hint" style={{ marginBlockStart: "0.45rem" }}>
            {waitingReboot || ota?.state === "REBOOTING"
              ? "100% — Rebooting…"
              : `${activeProgress}%`}
          </div>
        </section>
      )}

      <section class="card" aria-labelledby="github-release-heading">
        <div class="scan-header">
          <h2 id="github-release-heading" class="card-title">
            GitHub Releases
          </h2>
          {ota?.updateAvailable && <span class="badge">v{ota.latestVersion}</span>}
        </div>

        {ota?.updateAvailable ? (
          <>
            <p class="card-subtitle">
              New firmware available: <strong>v{ota.currentVersion}</strong> →{" "}
              <strong>v{ota.latestVersion}</strong>
              {ota.firmwareSize > 0 ? ` (${formatBytes(ota.firmwareSize)})` : ""}
            </p>
            {ota.releaseNotes && <p class="ota-notes">{ota.releaseNotes}</p>}
            {ota.releaseUrl && (
              <p class="hint">
                <a href={ota.releaseUrl} target="_blank" rel="noopener noreferrer">
                  View release notes on GitHub ↗
                </a>
              </p>
            )}
            {isSkippedLatest && (
              <p class="hint">
                Banner notifications are muted for v{ota.latestVersion}. You can still install it
                here.
              </p>
            )}
            <div class="btn-row">
              <button
                type="button"
                class="btn btn-primary"
                disabled={!ota.canInstall || busyAction || isTransferActive}
                onClick={() => installDialogRef.current?.showModal()}
              >
                Update Now
              </button>
              {!isSkippedLatest && (
                <button
                  type="button"
                  class="btn"
                  disabled={busyAction || isTransferActive}
                  onClick={() => void handleSkip()}
                >
                  Skip v{ota.latestVersion}
                </button>
              )}
            </div>
          </>
        ) : (
          <p class="card-subtitle" style={{ marginBlockEnd: 0 }}>
            {ota?.checkedOnce
              ? `You are up to date (v${ota.currentVersion}).`
              : "No update check completed yet."}
          </p>
        )}
      </section>

      <section class="card" aria-labelledby="manual-upload-heading">
        <h2 id="manual-upload-heading" class="card-title">
          Manual Firmware Upload (.bin)
        </h2>
        <p class="card-subtitle">
          Flash a local ESP32-C6 OTA image directly (works offline in AP mode; allows downgrades,
          reinstalls, and -dev builds). Do not upload .factory.bin merged images.
        </p>

        <div class="file-input-row">
          <label class="visually-hidden" htmlFor="ota-file-input">
            Select ESP32-C6 firmware .bin file
          </label>
          <input
            id="ota-file-input"
            type="file"
            accept=".bin,application/octet-stream"
            disabled={isTransferActive || fanBlocked}
            onChange={handleFileChange}
          />
          {selectedFile && (
            <span class="hint">
              {selectedFile.name} ({formatBytes(selectedFile.size)})
            </span>
          )}
          {fileError && (
            <p class="error-msg" role="alert">
              {fileError}
            </p>
          )}
        </div>

        <div class="btn-row">
          <button
            type="button"
            class="btn"
            disabled={!selectedFile || isTransferActive || fanBlocked}
            onClick={() => uploadDialogRef.current?.showModal()}
          >
            Upload &amp; Flash
          </button>
        </div>
      </section>

      <dialog ref={installDialogRef} aria-labelledby="confirm-install-title">
        <h1 id="confirm-install-title">Install v{ota?.latestVersion}?</h1>
        <p>
          Do not unplug power during the update. The firmware will be verified via SHA-256 and the
          fan controller will reboot (~15 seconds).
        </p>
        <div class="dialog-actions">
          <button type="button" class="btn" onClick={() => installDialogRef.current?.close()}>
            Cancel
          </button>
          <button
            type="button"
            class="btn btn-primary"
            onClick={() => void handleConfirmGithubInstall()}
          >
            Confirm Update
          </button>
        </div>
      </dialog>

      <dialog ref={uploadDialogRef} aria-labelledby="confirm-upload-title">
        <h1 id="confirm-upload-title">Flash {selectedFile?.name}?</h1>
        <p>
          Do not unplug power while uploading and flashing. The ESP32-C6 will validate the image
          header and reboot (~15 seconds).
        </p>
        <div class="dialog-actions">
          <button type="button" class="btn" onClick={() => uploadDialogRef.current?.close()}>
            Cancel
          </button>
          <button type="button" class="btn btn-primary" onClick={() => void handleConfirmUpload()}>
            Flash Firmware
          </button>
        </div>
      </dialog>
    </div>
  );
}
