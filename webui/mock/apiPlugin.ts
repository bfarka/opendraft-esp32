import type { Plugin } from "vite";

interface MiddlewareReq {
  url?: string;
  method?: string;
  on(event: "data", listener: (chunk: unknown) => void): void;
  on(event: "end", listener: () => void): void;
  on(event: "error", listener: (err: unknown) => void): void;
}

interface MiddlewareRes {
  statusCode: number;
  setHeader(name: string, value: string): void;
  end(data?: string): void;
}

interface MockWifiConfig {
  mode: "AP" | "STA";
  state:
    | "AP_STANDALONE"
    | "STA_CONNECTING"
    | "STA_CONNECTED"
    | "AP_FALLBACK"
    | "STA_TESTING"
    | "TRANSITION_TO_STA"
    | "SWITCHING_TO_AP";
  hostname: string;
  apSsid: string;
  apPassword: string;
  staSsid: string;
  staPassword: string;
  ip: string;
  apIp: string;
  rssi: number;
  apClients: number;
  staTest: {
    status: "IDLE" | "TESTING" | "SUCCEEDED" | "FAILED";
    targetSsid: string;
    ip: string;
    error: string;
  };
}

const SAMPLE_NETWORKS = [
  { ssid: "PainCave-2.4G", rssi: -46, secure: true, channel: 6 },
  { ssid: "HomeWiFi", rssi: -58, secure: true, channel: 1 },
  { ssid: "GarageGuest", rssi: -71, secure: false, channel: 11 },
  { ssid: "OfflineNet", rssi: -79, secure: true, channel: 3 },
  { ssid: "NeighborAP", rssi: -86, secure: true, channel: 6 },
];

function sendJson(res: MiddlewareRes, status: number, payload: unknown): void {
  res.statusCode = status;
  res.setHeader("Content-Type", "application/json; charset=utf-8");
  res.setHeader("Cache-Control", "no-store");
  res.end(JSON.stringify(payload));
}

function readBody(req: MiddlewareReq): Promise<Record<string, unknown>> {
  return new Promise((resolve, reject) => {
    let raw = "";
    req.on("data", (chunk) => {
      raw += String(chunk);
    });
    req.on("end", () => {
      if (!raw.trim()) {
        resolve({});
        return;
      }
      try {
        resolve(JSON.parse(raw) as Record<string, unknown>);
      } catch (err) {
        reject(err);
      }
    });
    req.on("error", reject);
  });
}

export function mockApiPlugin(): Plugin {
  const bootTime = Date.now();
  let scanStatus: "IDLE" | "SCANNING" | "DONE" = "IDLE";
  let scanTimer: ReturnType<typeof setTimeout> | null = null;
  let testTimer: ReturnType<typeof setTimeout> | null = null;
  let switchTimer: ReturnType<typeof setTimeout> | null = null;

  const state: MockWifiConfig = {
    mode: "AP",
    state: "AP_STANDALONE",
    hostname: "opendraft",
    apSsid: "opendraft",
    apPassword: "",
    staSsid: "",
    staPassword: "",
    ip: "192.168.4.1",
    apIp: "192.168.4.1",
    rssi: 0,
    apClients: 1,
    staTest: {
      status: "IDLE",
      targetSsid: "",
      ip: "",
      error: "",
    },
  };

  function wifiDto() {
    return {
      mode: state.mode,
      state: state.state,
      hostname: state.hostname,
      apSsid: state.apSsid,
      hasApPassword: state.apPassword.length > 0,
      staSsid: state.staSsid,
      hasStaPassword: state.staPassword.length > 0,
      ip: state.ip,
      apIp: state.apIp,
      rssi: state.rssi,
      apClients: state.apClients,
      staTest: state.staTest,
    };
  }

  return {
    name: "opendraft-mock-api",
    configureServer(server) {
      server.middlewares.use(async (rawReq, rawRes, next) => {
        const req = rawReq as unknown as MiddlewareReq;
        const res = rawRes as unknown as MiddlewareRes;
        const url = req.url?.split("?")[0] ?? "";
        if (!url.startsWith("/api/")) {
          next();
          return;
        }

        if (req.method === "GET" && url === "/api/state") {
          sendJson(res, 200, {
            version: "0.1.0-dev",
            uptimeMs: Date.now() - bootTime,
            wifi: {
              mode: state.mode,
              state: state.state,
              ssid: state.state === "STA_CONNECTED" ? state.staSsid : state.apSsid,
              apSsid: state.apSsid,
              staSsid: state.staSsid,
              hostname: state.hostname,
              ip: state.ip,
              apIp: state.apIp,
              rssi: state.rssi,
              apClients: state.apClients,
            },
            fan: { available: false, running: false, mode: "AUTO", speed: 0 },
            hr: { available: false, status: "UNAVAILABLE", bpm: 0, deviceId: 0 },
          });
          return;
        }

        if (req.method === "GET" && url === "/api/wifi") {
          sendJson(res, 200, wifiDto());
          return;
        }

        if (req.method === "POST" && url === "/api/wifi/scan") {
          scanStatus = "SCANNING";
          if (scanTimer) clearTimeout(scanTimer);
          scanTimer = setTimeout(() => {
            scanStatus = "DONE";
          }, 900);
          sendJson(res, 202, {
            ok: true,
            action: "SCAN_STARTED",
            message: "Scanning nearby networks",
            apSsid: state.apSsid,
            apIp: state.apIp,
          });
          return;
        }

        if (req.method === "GET" && url === "/api/wifi/scan") {
          sendJson(res, 200, {
            status: scanStatus,
            networks: scanStatus === "DONE" ? SAMPLE_NETWORKS : [],
          });
          return;
        }

        if (req.method === "POST" && url === "/api/wifi/reset") {
          if (testTimer) clearTimeout(testTimer);
          if (switchTimer) clearTimeout(switchTimer);
          state.mode = "AP";
          state.state = "SWITCHING_TO_AP";
          state.apSsid = "opendraft";
          state.apPassword = "";
          state.staSsid = "";
          state.staPassword = "";
          state.hostname = "opendraft";
          state.staTest = { status: "IDLE", targetSsid: "", ip: "", error: "" };
          switchTimer = setTimeout(() => {
            state.state = "AP_STANDALONE";
            state.ip = state.apIp;
            state.rssi = 0;
            state.apClients = 1;
          }, 1200);
          sendJson(res, 200, {
            ok: true,
            action: "RESET_AP",
            message: "Resetting Wi-Fi back to open Access Point opendraft",
            apSsid: state.apSsid,
            apIp: state.apIp,
          });
          return;
        }

        if (req.method === "POST" && url === "/api/wifi") {
          try {
            const body = await readBody(req);
            const nextMode = body.mode === "STA" || body.mode === "AP" ? body.mode : state.mode;
            const nextHostname =
              typeof body.hostname === "string" ? body.hostname.toLowerCase() : state.hostname;
            const nextApSsid = typeof body.apSsid === "string" ? body.apSsid : state.apSsid;
            const nextStaSsid = typeof body.staSsid === "string" ? body.staSsid : state.staSsid;

            const nextApPassword =
              body.clearApPassword === true
                ? ""
                : typeof body.apPassword === "string" && body.apPassword.length > 0
                  ? body.apPassword
                  : state.apPassword;

            const nextStaPassword =
              body.clearStaPassword === true
                ? ""
                : typeof body.staPassword === "string" && body.staPassword.length > 0
                  ? body.staPassword
                  : state.staPassword;

            if (!nextApSsid || nextApSsid.length > 32) {
              sendJson(res, 400, { ok: false, error: "AP SSID must be 1 to 32 characters" });
              return;
            }
            if (nextMode === "STA" && !nextStaSsid) {
              sendJson(res, 400, { ok: false, error: "Wi-Fi SSID is required in STA mode" });
              return;
            }

            state.hostname = nextHostname;
            state.apSsid = nextApSsid;
            state.apPassword = nextApPassword;

            if (nextMode === "AP") {
              if (switchTimer) clearTimeout(switchTimer);
              state.mode = "AP";
              state.state = "SWITCHING_TO_AP";
              state.staTest = { status: "IDLE", targetSsid: "", ip: "", error: "" };
              switchTimer = setTimeout(() => {
                state.state = "AP_STANDALONE";
                state.ip = state.apIp;
                state.rssi = 0;
              }, 1000);
              sendJson(res, 200, {
                ok: true,
                action: "SWITCH_AP",
                message: `Applying Access Point ${state.apSsid}`,
                apSsid: state.apSsid,
                apIp: state.apIp,
              });
              return;
            }

            const prevState = state.state;
            state.state = "STA_TESTING";
            state.staTest = {
              status: "TESTING",
              targetSsid: nextStaSsid,
              ip: "",
              error: "",
            };
            if (testTimer) clearTimeout(testTimer);
            testTimer = setTimeout(() => {
              if (nextStaPassword === "wrong") {
                state.state = prevState === "STA_CONNECTED" ? "STA_CONNECTED" : "AP_STANDALONE";
                state.staTest = {
                  status: "FAILED",
                  targetSsid: nextStaSsid,
                  ip: "",
                  error: "Authentication failed — check password",
                };
                return;
              }
              if (nextStaSsid === "OfflineNet") {
                state.state = prevState === "STA_CONNECTED" ? "STA_CONNECTED" : "AP_STANDALONE";
                state.staTest = {
                  status: "FAILED",
                  targetSsid: nextStaSsid,
                  ip: "",
                  error: "Network not found",
                };
                return;
              }
              state.mode = "STA";
              state.staSsid = nextStaSsid;
              state.staPassword = nextStaPassword;
              state.state = "TRANSITION_TO_STA";
              state.ip = "192.168.1.42";
              state.rssi = -52;
              state.staTest = {
                status: "SUCCEEDED",
                targetSsid: nextStaSsid,
                ip: "192.168.1.42",
                error: "",
              };
              switchTimer = setTimeout(() => {
                state.state = "STA_CONNECTED";
                state.apClients = 0;
              }, 2500);
            }, 1800);

            sendJson(res, 202, {
              ok: true,
              action: "TEST_STA",
              message: `Testing connection to ${nextStaSsid}`,
              apSsid: state.apSsid,
              apIp: state.apIp,
            });
            return;
          } catch {
            sendJson(res, 400, { ok: false, error: "Invalid JSON payload" });
            return;
          }
        }

        sendJson(res, 404, { ok: false, error: "Not found" });
      });
    },
  };
}
