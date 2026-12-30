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
