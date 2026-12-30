#include "nvs_config_store.h"

#include <Preferences.h>

#include <cstring>

namespace opendraft {
namespace {

constexpr const char* kKeyMode = "mode";
constexpr const char* kKeyStaSsid = "sta_ssid";
constexpr const char* kKeyStaPass = "sta_pass";
constexpr const char* kKeyApSsid = "ap_ssid";
constexpr const char* kKeyApPass = "ap_pass";
constexpr const char* kKeyHostname = "host";

}  // namespace

bool NvsWifiConfigStore::load(WifiConfig& out) {
  out = defaultWifiConfig();

  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) {
    return false;
  }

  const uint8_t mode_val = prefs.getUChar(kKeyMode, static_cast<uint8_t>(WifiMode::kAp));
  out.mode = mode_val == static_cast<uint8_t>(WifiMode::kSta) ? WifiMode::kSta : WifiMode::kAp;

  prefs.getString(kKeyStaSsid, out.sta_ssid, sizeof(out.sta_ssid));
  prefs.getString(kKeyStaPass, out.sta_password, sizeof(out.sta_password));
  if (prefs.getString(kKeyApSsid, out.ap_ssid, sizeof(out.ap_ssid)) == 0) {
    std::strcpy(out.ap_ssid, kDefaultApSsid);
  }
  prefs.getString(kKeyApPass, out.ap_password, sizeof(out.ap_password));
  if (prefs.getString(kKeyHostname, out.hostname, sizeof(out.hostname)) == 0) {
    std::strcpy(out.hostname, kDefaultHostname);
  }
  prefs.end();

  if (!validateWifiConfig(out).ok()) {
    out = defaultWifiConfig();
    return false;
  }
  return true;
}

bool NvsWifiConfigStore::save(const WifiConfig& cfg) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    return false;
  }

  bool ok = prefs.putUChar(kKeyMode, static_cast<uint8_t>(cfg.mode)) == sizeof(uint8_t);
  ok = prefs.putString(kKeyStaSsid, cfg.sta_ssid) == std::strlen(cfg.sta_ssid) && ok;
  ok = prefs.putString(kKeyStaPass, cfg.sta_password) == std::strlen(cfg.sta_password) && ok;
  ok = prefs.putString(kKeyApSsid, cfg.ap_ssid) == std::strlen(cfg.ap_ssid) && ok;
  ok = prefs.putString(kKeyApPass, cfg.ap_password) == std::strlen(cfg.ap_password) && ok;
  ok = prefs.putString(kKeyHostname, cfg.hostname) == std::strlen(cfg.hostname) && ok;
  prefs.end();
  return ok;
}

bool NvsWifiConfigStore::reset() {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    return false;
  }
  const bool ok = prefs.clear();
  prefs.end();
  return ok;
}

}  // namespace opendraft
