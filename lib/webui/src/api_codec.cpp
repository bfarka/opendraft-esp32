#include "opendraft/api_codec.h"

#include <opendraft/json_lite.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace opendraft {
namespace {

void copyStr(char* dst, size_t dst_size, const char* src) {
  if (dst == nullptr || dst_size == 0) {
    return;
  }
  if (src == nullptr) {
    dst[0] = '\0';
    return;
  }
  const size_t len = std::strlen(src);
  const size_t to_copy = len < (dst_size - 1) ? len : (dst_size - 1);
  if (to_copy > 0) {
    std::memcpy(dst, src, to_copy);
  }
  dst[to_copy] = '\0';
}

bool equalsIgnoreCase(const char* a, const char* b) {
  if (a == nullptr || b == nullptr) {
    return false;
  }
  while (*a != '\0' && *b != '\0') {
    if (std::tolower(static_cast<unsigned char>(*a)) !=
        std::tolower(static_cast<unsigned char>(*b))) {
      return false;
    }
    ++a;
    ++b;
  }
  return *a == '\0' && *b == '\0';
}

struct PatchDecodeContext {
  WifiConfigPatch* patch;
  const char* error;
};

bool onWifiPatchField(const char* key, JsonValueType type, const char* str_val, bool bool_val,
                      int32_t /*int_val*/, void* ctx) {
  auto* d = static_cast<PatchDecodeContext*>(ctx);
  if (std::strcmp(key, "mode") == 0) {
    if (type != JsonValueType::kString) {
      d->error = "mode must be \"AP\" or \"STA\"";
      return false;
    }
    if (std::strcmp(str_val, "AP") == 0) {
      d->patch->has_mode = true;
      d->patch->mode = WifiMode::kAp;
      return true;
    }
    if (std::strcmp(str_val, "STA") == 0) {
      d->patch->has_mode = true;
      d->patch->mode = WifiMode::kSta;
      return true;
    }
    d->error = "mode must be \"AP\" or \"STA\"";
    return false;
  }

  if (std::strcmp(key, "hostname") == 0) {
    if (type != JsonValueType::kString) {
      d->error = "hostname must be a string";
      return false;
    }
    d->patch->has_hostname = true;
    copyStr(d->patch->hostname, sizeof(d->patch->hostname), str_val);
    return true;
  }

  if (std::strcmp(key, "apSsid") == 0) {
    if (type != JsonValueType::kString) {
      d->error = "apSsid must be a string";
      return false;
    }
    d->patch->has_ap_ssid = true;
    copyStr(d->patch->ap_ssid, sizeof(d->patch->ap_ssid), str_val);
    return true;
  }

  if (std::strcmp(key, "apPassword") == 0) {
    if (type != JsonValueType::kString) {
      d->error = "apPassword must be a string";
      return false;
    }
    d->patch->has_ap_password = true;
    copyStr(d->patch->ap_password, sizeof(d->patch->ap_password), str_val);
    return true;
  }

  if (std::strcmp(key, "clearApPassword") == 0) {
    if (type != JsonValueType::kBool) {
      d->error = "clearApPassword must be a boolean";
      return false;
    }
    d->patch->clear_ap_password = bool_val;
    return true;
  }

  if (std::strcmp(key, "staSsid") == 0) {
    if (type != JsonValueType::kString) {
      d->error = "staSsid must be a string";
      return false;
    }
    d->patch->has_sta_ssid = true;
    copyStr(d->patch->sta_ssid, sizeof(d->patch->sta_ssid), str_val);
    return true;
  }

  if (std::strcmp(key, "staPassword") == 0) {
    if (type != JsonValueType::kString) {
      d->error = "staPassword must be a string";
      return false;
    }
    d->patch->has_sta_password = true;
    copyStr(d->patch->sta_password, sizeof(d->patch->sta_password), str_val);
    return true;
  }

  if (std::strcmp(key, "clearStaPassword") == 0) {
    if (type != JsonValueType::kBool) {
      d->error = "clearStaPassword must be a boolean";
      return false;
    }
    d->patch->clear_sta_password = bool_val;
    return true;
  }

  // Ignore unknown fields gracefully for forward compatibility.
  return true;
}

bool finishWriter(const JsonWriter& w, size_t* out_len) {
  if (w.overflowed()) {
    return false;
  }
  if (out_len != nullptr) {
    *out_len = w.length();
  }
  return true;
}

}  // namespace

const char* wifiScanStatusName(WifiScanStatus status) {
  switch (status) {
    case WifiScanStatus::kIdle:
      return "IDLE";
    case WifiScanStatus::kScanning:
      return "SCANNING";
    case WifiScanStatus::kDone:
      return "DONE";
  }
  return "IDLE";
}

void insertScanNetwork(WifiScanList& list, const char* ssid, int8_t rssi, bool secure,
                       uint8_t channel) {
  if (ssid == nullptr || ssid[0] == '\0') {
    return;
  }

  // Deduplicate by SSID, keeping the strongest RSSI entry.
  for (size_t i = 0; i < list.count; ++i) {
    if (std::strcmp(list.entries[i].ssid, ssid) == 0) {
      if (rssi > list.entries[i].rssi) {
        list.entries[i].rssi = rssi;
        list.entries[i].secure = secure;
        list.entries[i].channel = channel;
        // Re-sort upward if stronger.
        while (i > 0 && list.entries[i].rssi > list.entries[i - 1].rssi) {
          const WifiScanEntry tmp = list.entries[i - 1];
          list.entries[i - 1] = list.entries[i];
          list.entries[i] = tmp;
          --i;
        }
      }
      return;
    }
  }

  WifiScanEntry entry{};
  copyStr(entry.ssid, sizeof(entry.ssid), ssid);
  entry.rssi = rssi;
  entry.secure = secure;
  entry.channel = channel;

  if (list.count < kMaxScanNetworks) {
    size_t idx = list.count++;
    list.entries[idx] = entry;
    while (idx > 0 && list.entries[idx].rssi > list.entries[idx - 1].rssi) {
      const WifiScanEntry tmp = list.entries[idx - 1];
      list.entries[idx - 1] = list.entries[idx];
      list.entries[idx] = tmp;
      --idx;
    }
    return;
  }

  if (rssi <= list.entries[kMaxScanNetworks - 1].rssi) {
    return;
  }
  size_t idx = kMaxScanNetworks - 1;
  list.entries[idx] = entry;
  while (idx > 0 && list.entries[idx].rssi > list.entries[idx - 1].rssi) {
    const WifiScanEntry tmp = list.entries[idx - 1];
    list.entries[idx - 1] = list.entries[idx];
    list.entries[idx] = tmp;
    --idx;
  }
}

bool encodeDeviceStateJson(const DeviceStateView& view, char* out, size_t cap, size_t* out_len) {
  JsonWriter w(out, cap);
  w.beginObject()
      .fieldString("version", view.version)
      .fieldUint("uptimeMs", view.uptime_ms)
      .key("wifi")
      .beginObject()
      .fieldString("mode", view.wifi_config.mode == WifiMode::kSta ? "STA" : "AP")
      .fieldString("state", wifiRuntimeStateName(view.wifi_state))
      .fieldString("ssid", view.wifi_state == WifiRuntimeState::kStaConnected ||
                                   view.wifi_state == WifiRuntimeState::kStaConnecting
                               ? view.wifi_config.sta_ssid
                               : view.wifi_config.ap_ssid)
      .fieldString("apSsid", view.wifi_config.ap_ssid)
      .fieldString("staSsid", view.wifi_config.sta_ssid)
      .fieldString("hostname", view.wifi_config.hostname)
      .fieldString("ip", view.active_ip)
      .fieldString("apIp", kApIpAddress)
      .fieldInt("rssi", view.hw.rssi)
      .fieldUint("apClients", view.hw.ap_clients)
      .endObject()
      .key("fan")
      .beginObject()
      .fieldBool("available", false)
      .fieldBool("running", false)
      .fieldString("mode", "AUTO")
      .fieldUint("speed", 0)
      .endObject()
      .key("hr")
      .beginObject()
      .fieldBool("available", false)
      .fieldString("status", "UNAVAILABLE")
      .fieldUint("bpm", 0)
      .fieldUint("deviceId", 0)
      .endObject()
      .key("ota")
      .beginObject()
      .fieldString("state", otaStateName(view.ota.state))
      .fieldBool("updateAvailable", view.ota.update_available)
      .fieldBool("bannerVisible", view.ota.banner_visible)
      .fieldString("latestVersion", view.ota.latest_version)
      .fieldUint("progress", view.ota.progress_percent)
      .endObject()
      .endObject();
  return finishWriter(w, out_len);
}

bool encodeWifiStatusJson(const WifiConfig& cfg, WifiRuntimeState state,
                          const WifiHardwareSnapshot& hw, const StaTestState& sta_test,
                          const char* active_ip, char* out, size_t cap, size_t* out_len) {
  JsonWriter w(out, cap);
  w.beginObject()
      .fieldString("mode", cfg.mode == WifiMode::kSta ? "STA" : "AP")
      .fieldString("state", wifiRuntimeStateName(state))
      .fieldString("hostname", cfg.hostname)
      .fieldString("apSsid", cfg.ap_ssid)
      .fieldBool("hasApPassword", cfg.ap_password[0] != '\0')
      .fieldString("staSsid", cfg.sta_ssid)
      .fieldBool("hasStaPassword", cfg.sta_password[0] != '\0')
      .fieldString("ip", active_ip)
      .fieldString("apIp", kApIpAddress)
      .fieldInt("rssi", hw.rssi)
      .fieldUint("apClients", hw.ap_clients)
      .key("staTest")
      .beginObject()
      .fieldString("status", staTestStatusName(sta_test.status))
      .fieldString("targetSsid", sta_test.target_ssid)
      .fieldString("ip", sta_test.ip)
      .fieldString("error", sta_test.error)
      .endObject()
      .endObject();
  return finishWriter(w, out_len);
}

bool encodeWifiScanJson(const WifiScanList& list, char* out, size_t cap, size_t* out_len) {
  JsonWriter w(out, cap);
  w.beginObject()
      .fieldString("status", wifiScanStatusName(list.status))
      .key("networks")
      .beginArray();
  const size_t count = list.count <= kMaxScanNetworks ? list.count : kMaxScanNetworks;
  for (size_t i = 0; i < count; ++i) {
    const WifiScanEntry& e = list.entries[i];
    w.beginObject()
        .fieldString("ssid", e.ssid)
        .fieldInt("rssi", e.rssi)
        .fieldBool("secure", e.secure)
        .fieldUint("channel", e.channel)
        .endObject();
  }
  w.endArray().endObject();
  return finishWriter(w, out_len);
}

bool encodeActionResponseJson(bool ok, const char* action, const char* message, const char* ap_ssid,
                              const char* ap_ip, char* out, size_t cap, size_t* out_len) {
  JsonWriter w(out, cap);
  w.beginObject()
      .fieldBool("ok", ok)
      .fieldString("action", action)
      .fieldString("message", message)
      .fieldString("apSsid", ap_ssid)
      .fieldString("apIp", ap_ip)
      .endObject();
  return finishWriter(w, out_len);
}

bool encodeErrorJson(const char* error, char* out, size_t cap, size_t* out_len) {
  JsonWriter w(out, cap);
  w.beginObject().fieldBool("ok", false).fieldString("error", error).endObject();
  return finishWriter(w, out_len);
}

bool encodeOtaStatusJson(const OtaStatusView& view, char* out, size_t cap, size_t* out_len) {
  JsonWriter w(out, cap);
  w.beginObject()
      .fieldString("state", otaStateName(view.state))
      .fieldString("currentVersion", view.current_version)
      .fieldString("activeSlot", view.active_slot)
      .fieldBool("autoCheck", view.auto_check)
      .fieldString("skippedVersion", view.skipped_version)
      .fieldBool("updateAvailable", view.update_available)
      .fieldBool("bannerVisible", view.banner_visible)
      .fieldBool("canInstall", view.can_install)
      .fieldBool("fanRunning", view.fan_running)
      .fieldString("latestVersion", view.latest_version)
      .fieldString("releaseNotes", view.release_notes)
      .fieldString("releaseUrl", view.release_url)
      .fieldUint("firmwareSize", view.firmware_size)
      .fieldUint("bytesWritten", view.bytes_written)
      .fieldUint("totalBytes", view.total_bytes)
      .fieldUint("progress", view.progress_percent)
      .fieldString("lastError", view.last_error)
      .fieldBool("checkedOnce", view.checked_once)
      .fieldUint("lastCheckAgeMs", view.last_check_age_ms)
      .endObject();
  return finishWriter(w, out_len);
}

namespace {

struct OtaPatchDecodeCtx {
  bool has_auto_check = false;
  bool auto_check = true;
  const char* error = "Invalid JSON payload";
};

bool onOtaConfigField(const char* key, JsonValueType type, const char* /*str_val*/, bool bool_val,
                      int32_t /*int_val*/, void* ctx) {
  auto* d = static_cast<OtaPatchDecodeCtx*>(ctx);
  if (std::strcmp(key, "autoCheck") == 0) {
    if (type != JsonValueType::kBool) {
      d->error = "autoCheck must be a boolean";
      return false;
    }
    d->has_auto_check = true;
    d->auto_check = bool_val;
    return true;
  }
  return true;
}

}  // namespace

bool decodeOtaConfigPatchJson(const char* body, size_t len, bool& has_auto_check, bool& auto_check,
                              const char** error_out) {
  OtaPatchDecodeCtx ctx{};
  if (!parseFlatJsonObject(body, len, onOtaConfigField, &ctx)) {
    if (error_out != nullptr) {
      *error_out = ctx.error;
    }
    return false;
  }
  has_auto_check = ctx.has_auto_check;
  auto_check = ctx.auto_check;
  if (error_out != nullptr) {
    *error_out = "";
  }
  return true;
}

bool decodeWifiConfigPatchJson(const char* body, size_t len, WifiConfigPatch& out,
                               const char** error_out) {
  out = WifiConfigPatch{};
  PatchDecodeContext ctx{&out, "Invalid JSON payload"};
  if (!parseFlatJsonObject(body, len, onWifiPatchField, &ctx)) {
    if (error_out != nullptr) {
      *error_out = ctx.error;
    }
    return false;
  }
  if (error_out != nullptr) {
    *error_out = "";
  }
  return true;
}

bool isCaptivePortalProbePath(const char* uri) {
  if (uri == nullptr) {
    return false;
  }
  static constexpr const char* kProbePaths[] = {
      "/generate_204",    "/gen_204",  "/hotspot-detect.html", "/library/test/success.html",
      "/connecttest.txt", "/ncsi.txt", "/canonical.html",      "/redirect",
      "/fwlink",
  };
  return std::any_of(std::begin(kProbePaths), std::end(kProbePaths),
                     [uri](const char* path) { return std::strcmp(uri, path) == 0; });
}

bool shouldRedirectCaptivePortal(bool ap_active, const char* host, const char* ap_ip,
                                 const char* hostname) {
  if (!ap_active || host == nullptr || host[0] == '\0' || ap_ip == nullptr) {
    return false;
  }

  // Strip optional :port suffix before matching.
  char bare_host[64] = {};
  const char* colon = std::strchr(host, ':');
  const size_t host_len = colon != nullptr ? static_cast<size_t>(colon - host) : std::strlen(host);
  if (host_len == 0 || host_len >= sizeof(bare_host)) {
    return true;
  }
  std::memcpy(bare_host, host, host_len);
  bare_host[host_len] = '\0';

  if (std::strcmp(bare_host, ap_ip) == 0) {
    return false;
  }

  if (hostname != nullptr && hostname[0] != '\0') {
    char fqdn[kMaxHostnameLen + 8] = {};
    std::snprintf(fqdn, sizeof(fqdn), "%s.local", hostname);
    if (equalsIgnoreCase(bare_host, fqdn)) {
      return false;
    }
  }

  return true;
}

}  // namespace opendraft
