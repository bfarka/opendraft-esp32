import type {
  ActionResponseDto,
  DeviceStateDto,
  WifiConfigPatch,
  WifiScanDto,
  WifiStatusDto,
} from "./types";

export class ApiError extends Error {
  readonly status: number;

  constructor(status: number, message: string) {
    super(message);
    this.name = "ApiError";
    this.status = status;
  }
}

async function requestJson<T>(url: string, init?: RequestInit, timeoutMs = 6000): Promise<T> {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), timeoutMs);
  try {
    const res = await fetch(url, {
      ...init,
      headers: {
        ...(init?.body ? { "Content-Type": "application/json" } : {}),
        ...(init?.headers ?? {}),
      },
      signal: controller.signal,
    });
    const text = await res.text();
    const data = text ? (JSON.parse(text) as Record<string, unknown>) : {};
    if (!res.ok) {
      const msg = typeof data.error === "string" ? data.error : `Request failed (${res.status})`;
      throw new ApiError(res.status, msg);
    }
    return data as T;
  } finally {
    clearTimeout(timer);
  }
}

export function getState(): Promise<DeviceStateDto> {
  return requestJson<DeviceStateDto>("/api/state");
}

export function getWifi(): Promise<WifiStatusDto> {
  return requestJson<WifiStatusDto>("/api/wifi");
}

export function startWifiScan(): Promise<ActionResponseDto> {
  return requestJson<ActionResponseDto>("/api/wifi/scan", { method: "POST" });
}

export function getWifiScan(): Promise<WifiScanDto> {
  return requestJson<WifiScanDto>("/api/wifi/scan");
}

export function saveWifiConfig(patch: WifiConfigPatch): Promise<ActionResponseDto> {
  return requestJson<ActionResponseDto>("/api/wifi", {
    method: "POST",
    body: JSON.stringify(patch),
  });
}

export function resetWifiConfig(): Promise<ActionResponseDto> {
  return requestJson<ActionResponseDto>("/api/wifi/reset", { method: "POST" });
}
