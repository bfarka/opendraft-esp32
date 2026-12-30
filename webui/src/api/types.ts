export type WifiMode = "AP" | "STA";

export type WifiRuntimeState =
  | "AP_STANDALONE"
  | "STA_CONNECTING"
  | "STA_CONNECTED"
  | "AP_FALLBACK"
  | "STA_TESTING"
  | "TRANSITION_TO_STA"
  | "SWITCHING_TO_AP";

export type StaTestStatus = "IDLE" | "TESTING" | "SUCCEEDED" | "FAILED";
export type WifiScanStatus = "IDLE" | "SCANNING" | "DONE";

export type OtaState =
  | "IDLE"
  | "CHECKING"
  | "UP_TO_DATE"
  | "UPDATE_AVAILABLE"
  | "DOWNLOADING"
  | "UPLOADING"
  | "VERIFYING"
  | "REBOOTING"
  | "ERROR";

export interface OtaSummaryDto {
  state: OtaState;
  updateAvailable: boolean;
  bannerVisible: boolean;
  latestVersion: string;
  progress: number;
}

export interface OtaStatusDto {
  state: OtaState;
  currentVersion: string;
  activeSlot: string;
  autoCheck: boolean;
  skippedVersion: string;
  updateAvailable: boolean;
  bannerVisible: boolean;
  canInstall: boolean;
  fanRunning: boolean;
  latestVersion: string;
  releaseNotes: string;
  releaseUrl: string;
  firmwareSize: number;
  bytesWritten: number;
  totalBytes: number;
  progress: number;
  lastError: string;
  checkedOnce: boolean;
  lastCheckAgeMs: number;
}

export interface OtaConfigPatch {
  autoCheck?: boolean;
}

export interface DeviceStateDto {
  version: string;
  uptimeMs: number;
  wifi: {
    mode: WifiMode;
    state: WifiRuntimeState;
    ssid: string;
    apSsid: string;
    staSsid: string;
    hostname: string;
    ip: string;
    apIp: string;
    rssi: number;
    apClients: number;
  };
  fan: {
    available: boolean;
    running: boolean;
    mode: "AUTO" | "MANUAL";
    speed: number;
  };
  hr: {
    available: boolean;
    status: string;
    bpm: number;
    deviceId: number;
  };
  ota: OtaSummaryDto;
}

export interface StaTestDto {
  status: StaTestStatus;
  targetSsid: string;
  ip: string;
  error: string;
}

export interface WifiStatusDto {
  mode: WifiMode;
  state: WifiRuntimeState;
  hostname: string;
  apSsid: string;
  hasApPassword: boolean;
  staSsid: string;
  hasStaPassword: boolean;
  ip: string;
  apIp: string;
  rssi: number;
  apClients: number;
  staTest: StaTestDto;
}

export interface WifiScanNetwork {
  ssid: string;
  rssi: number;
  secure: boolean;
  channel: number;
}

export interface WifiScanDto {
  status: WifiScanStatus;
  networks: WifiScanNetwork[];
}

export interface WifiConfigPatch {
  mode?: WifiMode;
  hostname?: string;
  apSsid?: string;
  apPassword?: string;
  clearApPassword?: boolean;
  staSsid?: string;
  staPassword?: string;
  clearStaPassword?: boolean;
}

export interface ActionResponseDto {
  ok: boolean;
  action: string;
  message: string;
  apSsid: string;
  apIp: string;
}
