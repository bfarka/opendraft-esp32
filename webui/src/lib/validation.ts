import type { WifiMode } from "../api/types";

const encoder = new TextEncoder();

export function utf8Length(value: string): number {
  return encoder.encode(value).length;
}

export function validateSsid(value: string, label: string): string | null {
  const len = utf8Length(value);
  if (len === 0 || len > 32) {
    return `${label} must be 1 to 32 bytes.`;
  }
  for (let i = 0; i < value.length; i += 1) {
    const code = value.charCodeAt(i);
    if (code < 0x20 || code === 0x7f) {
      return `${label} cannot contain control characters.`;
    }
  }
  return null;
}

function isPrintableAscii(value: string): boolean {
  for (let i = 0; i < value.length; i += 1) {
    const code = value.charCodeAt(i);
    if (code < 0x20 || code > 0x7e) {
      return false;
    }
  }
  return true;
}

export function validateApPassword(value: string): string | null {
  if (value.length === 0) {
    return null;
  }
  if (value.length < 8 || value.length > 63 || !isPrintableAscii(value)) {
    return "AP password must be empty (open) or 8 to 63 printable ASCII characters.";
  }
  return null;
}

export function validateStaPassword(value: string): string | null {
  if (value.length === 0) {
    return null;
  }
  if (value.length === 64 && /^[0-9a-fA-F]{64}$/.test(value)) {
    return null;
  }
  if (value.length < 8 || value.length > 63 || !isPrintableAscii(value)) {
    return "Wi-Fi password must be empty (open), 8 to 63 printable ASCII characters, or a 64-char hex PSK.";
  }
  return null;
}

export function validateHostname(value: string): string | null {
  const normalized = value.toLowerCase();
  if (normalized.length === 0 || normalized.length > 32) {
    return "Hostname must be 1 to 32 characters.";
  }
  if (!/^[a-z0-9](?:[a-z0-9-]*[a-z0-9])?$/.test(normalized)) {
    return "Use lowercase letters, digits, or hyphens (cannot start or end with a hyphen).";
  }
  return null;
}

export interface WifiFormValues {
  mode: WifiMode;
  apSsid: string;
  apPassword: string;
  clearApPassword: boolean;
  staSsid: string;
  staPassword: string;
  clearStaPassword: boolean;
  hostname: string;
}

export interface WifiFormErrors {
  apSsid?: string;
  apPassword?: string;
  staSsid?: string;
  staPassword?: string;
  hostname?: string;
}

export function validateWifiForm(values: WifiFormValues): WifiFormErrors {
  const errors: WifiFormErrors = {};

  const apSsidErr = validateSsid(values.apSsid, "AP SSID");
  if (apSsidErr) errors.apSsid = apSsidErr;

  if (!values.clearApPassword) {
    const apPassErr = validateApPassword(values.apPassword);
    if (apPassErr) errors.apPassword = apPassErr;
  }

  const hostErr = validateHostname(values.hostname);
  if (hostErr) errors.hostname = hostErr;

  if (values.mode === "STA") {
    const staSsidErr = validateSsid(values.staSsid, "Wi-Fi SSID");
    if (staSsidErr) errors.staSsid = staSsidErr;
    if (!values.clearStaPassword) {
      const staPassErr = validateStaPassword(values.staPassword);
      if (staPassErr) errors.staPassword = staPassErr;
    }
  }

  return errors;
}

export function signalBars(rssi: number): string {
  if (rssi >= -55) return "Excellent";
  if (rssi >= -67) return "Good";
  if (rssi >= -78) return "Fair";
  return "Weak";
}
