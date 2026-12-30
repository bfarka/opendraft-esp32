import { describe, expect, it } from "vitest";
import {
  signalBars,
  validateApPassword,
  validateHostname,
  validateSsid,
  validateStaPassword,
  validateWifiForm,
} from "./validation";

describe("validation helpers", () => {
  it("validates SSID boundaries and control characters", () => {
    expect(validateSsid("", "SSID")).not.toBeNull();
    expect(validateSsid("OpenDraft", "SSID")).toBeNull();
    expect(validateSsid("a".repeat(32), "SSID")).toBeNull();
    expect(validateSsid("a".repeat(33), "SSID")).not.toBeNull();
    expect(validateSsid("bad\nname", "SSID")).not.toBeNull();
  });

  it("validates AP and STA passwords", () => {
    expect(validateApPassword("")).toBeNull();
    expect(validateApPassword("1234567")).not.toBeNull();
    expect(validateApPassword("12345678")).toBeNull();
    expect(validateApPassword("a".repeat(64))).not.toBeNull();

    expect(validateStaPassword("")).toBeNull();
    expect(validateStaPassword("short")).not.toBeNull();
    expect(validateStaPassword("a".repeat(64))).toBeNull(); // valid hex PSK
    expect(validateStaPassword("g".repeat(64))).not.toBeNull();
  });

  it("validates hostname DNS label rules", () => {
    expect(validateHostname("opendraft")).toBeNull();
    expect(validateHostname("PainCave-1")).toBeNull();
    expect(validateHostname("")).not.toBeNull();
    expect(validateHostname("-bad")).not.toBeNull();
    expect(validateHostname("bad-")).not.toBeNull();
    expect(validateHostname("bad_host")).not.toBeNull();
  });

  it("validates complete form values based on mode", () => {
    const okAp = validateWifiForm({
      mode: "AP",
      apSsid: "opendraft",
      apPassword: "",
      clearApPassword: false,
      staSsid: "",
      staPassword: "",
      clearStaPassword: false,
      hostname: "opendraft",
    });
    expect(Object.keys(okAp)).toHaveLength(0);

    const badSta = validateWifiForm({
      mode: "STA",
      apSsid: "opendraft",
      apPassword: "",
      clearApPassword: false,
      staSsid: "",
      staPassword: "short",
      clearStaPassword: false,
      hostname: "-bad",
    });
    expect(badSta.staSsid).toBeDefined();
    expect(badSta.staPassword).toBeDefined();
    expect(badSta.hostname).toBeDefined();
  });

  it("classifies signal bars", () => {
    expect(signalBars(-45)).toBe("Excellent");
    expect(signalBars(-62)).toBe("Good");
    expect(signalBars(-75)).toBe("Fair");
    expect(signalBars(-88)).toBe("Weak");
  });
});
