import type {
  ActionResponseDto,
  DeviceStateDto,
  OtaConfigPatch,
  OtaStatusDto,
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

export function getOta(): Promise<OtaStatusDto> {
  return requestJson<OtaStatusDto>("/api/ota");
}

export function checkOtaUpdates(): Promise<ActionResponseDto> {
  return requestJson<ActionResponseDto>("/api/ota/check", { method: "POST" });
}

export function installOtaUpdate(): Promise<ActionResponseDto> {
  return requestJson<ActionResponseDto>("/api/ota/install", { method: "POST" });
}

export function skipOtaVersion(): Promise<ActionResponseDto> {
  return requestJson<ActionResponseDto>("/api/ota/skip", { method: "POST" });
}

export function saveOtaConfig(patch: OtaConfigPatch): Promise<ActionResponseDto> {
  return requestJson<ActionResponseDto>("/api/ota/config", {
    method: "POST",
    body: JSON.stringify(patch),
  });
}

export function uploadOtaFirmware(
  file: File,
  onProgress?: (percent: number) => void,
): Promise<ActionResponseDto> {
  return new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest();
    xhr.open("POST", "/api/ota/upload");
    xhr.setRequestHeader("Content-Type", "application/octet-stream");
    xhr.timeout = 120000;

    xhr.upload.onprogress = (event) => {
      if (event.lengthComputable && event.total > 0) {
        onProgress?.(Math.min(100, Math.round((event.loaded / event.total) * 100)));
      }
    };

    xhr.onload = () => {
      let data: Record<string, unknown> = {};
      try {
        data = xhr.responseText ? (JSON.parse(xhr.responseText) as Record<string, unknown>) : {};
      } catch {
        reject(new ApiError(xhr.status, "Invalid server response"));
        return;
      }
      if (xhr.status >= 200 && xhr.status < 300) {
        resolve(data as unknown as ActionResponseDto);
      } else {
        const msg = typeof data.error === "string" ? data.error : `Upload failed (${xhr.status})`;
        reject(new ApiError(xhr.status, msg));
      }
    };

    xhr.onerror = () => reject(new ApiError(0, "Network error during firmware upload"));
    xhr.ontimeout = () => reject(new ApiError(0, "Firmware upload timed out"));
    xhr.send(file);
  });
}
