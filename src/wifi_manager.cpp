#include "wifi_manager.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_wifi.h>
#pragma GCC diagnostic pop

#include <cstdio>
#include <cstring>

namespace opendraft {
namespace {

constexpr uint16_t kDnsPort = 53;
WifiManager* g_event_target = nullptr;

// Shared event state written by WiFi event task and drained by loopTask.
portMUX_TYPE g_event_mux = portMUX_INITIALIZER_UNLOCKED;
bool g_evt_got_ip = false;
char g_evt_ip[kMaxIpStrLen] = {};
bool g_evt_disconnected = false;
uint8_t g_evt_reason = 0;

void onArduinoWifiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  if (g_event_target == nullptr) {
    return;
  }
  if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    const IPAddress ip(info.got_ip.ip_info.ip.addr);
    char ip_buf[kMaxIpStrLen] = {};
    std::snprintf(ip_buf, sizeof(ip_buf), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    portENTER_CRITICAL(&g_event_mux);
    g_evt_got_ip = true;
    std::strncpy(g_evt_ip, ip_buf, sizeof(g_evt_ip) - 1);
    g_evt_ip[sizeof(g_evt_ip) - 1] = '\0';
    portEXIT_CRITICAL(&g_event_mux);
  } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    portENTER_CRITICAL(&g_event_mux);
    g_evt_disconnected = true;
    g_evt_reason = info.wifi_sta_disconnected.reason;
    portEXIT_CRITICAL(&g_event_mux);
  }
}

void copyStr(char* dst, size_t dst_size, const char* src) {
  if (dst == nullptr || dst_size == 0) {
    return;
  }
  if (src == nullptr) {
    dst[0] = '\0';
    return;
  }
  const size_t len = std::strlen(src);
  const size_t n = len < (dst_size - 1) ? len : (dst_size - 1);
  if (n > 0) {
    std::memcpy(dst, src, n);
  }
  dst[n] = '\0';
}

}  // namespace

WifiManager::WifiManager(int status_led_pin, int boot_button_pin)
    : status_led_pin_(status_led_pin), boot_button_pin_(boot_button_pin) {}

const char* WifiManager::disconnectReasonToText(uint8_t reason) {
  switch (reason) {
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_AUTH_EXPIRE:
      return "Authentication failed — check password";
    case WIFI_REASON_NO_AP_FOUND:
      return "Network not found";
    case WIFI_REASON_ASSOC_FAIL:
      return "Association failed";
    default:
      return "Connection failed";
  }
}

void WifiManager::begin(uint32_t now_ms) {
  mutex_ = xSemaphoreCreateMutex();
  g_event_target = this;

  pinMode(boot_button_pin_, INPUT_PULLUP);
  reset_button_.begin(digitalRead(boot_button_pin_) == LOW, now_ms);

  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.onEvent(onArduinoWifiEvent);

  WifiConfig initial = defaultWifiConfig();
  if (!store_.load(initial)) {
    Serial.println("[wifi] no valid saved config; using default open AP");
  }

  const WifiActions actions = sm_.begin(initial, now_ms);
  applyActions(actions, now_ms);
  updateLed(now_ms, false);
}

void WifiManager::tick(uint32_t now_ms, bool ota_flashing) {
  // 1. Hardware BOOT button (GPIO9) 5-second Wi-Fi-only reset.
  const bool pressed = digitalRead(boot_button_pin_) == LOW;
  if (reset_button_.update(pressed, now_ms)) {
    Serial.println("[wifi] BOOT button held 5s — resetting Wi-Fi to default open AP");
    WifiActions rst_actions{};
    xSemaphoreTake(mutex_, portMAX_DELAY);
    pending_config_update_ = false;
    pending_http_reset_ = false;
    rst_actions = sm_.requestResetToAp(now_ms, /*immediate=*/true);
    xSemaphoreGive(mutex_);
    applyActions(rst_actions, now_ms);
  }

  // 2. Drain Wi-Fi event flags recorded by Arduino WiFi event task.
  bool got_ip = false;
  char ip_buf[kMaxIpStrLen] = {};
  bool disconnected = false;
  uint8_t reason = 0;
  portENTER_CRITICAL(&g_event_mux);
  if (g_evt_got_ip) {
    got_ip = true;
    copyStr(ip_buf, sizeof(ip_buf), g_evt_ip);
    g_evt_got_ip = false;
  }
  if (g_evt_disconnected) {
    disconnected = true;
    reason = g_evt_reason;
    g_evt_disconnected = false;
  }
  portEXIT_CRITICAL(&g_event_mux);

  // 3. Process pending HTTP requests and state machine events under mutex.
  WifiActions pending_actions{};
  bool run_pending = false;
  bool run_reset = false;
  WifiConfig next_cfg{};

  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (pending_http_reset_) {
    pending_http_reset_ = false;
    run_reset = true;
  } else if (pending_config_update_) {
    pending_config_update_ = false;
    next_cfg = pending_config_;
    run_pending = true;
  }
  xSemaphoreGive(mutex_);

  if (run_reset) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    pending_actions = sm_.requestResetToAp(now_ms, /*immediate=*/false);
    xSemaphoreGive(mutex_);
    applyActions(pending_actions, now_ms);
  } else if (run_pending) {
    bool accepted = false;
    const char* reject = nullptr;
    xSemaphoreTake(mutex_, portMAX_DELAY);
    pending_actions = sm_.requestConfigUpdate(next_cfg, now_ms, &accepted, &reject);
    xSemaphoreGive(mutex_);
    if (accepted) {
      applyActions(pending_actions, now_ms);
    }
  }

  if (got_ip) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    const WifiActions a = sm_.onStaConnected(ip_buf, now_ms);
    xSemaphoreGive(mutex_);
    applyActions(a, now_ms);
  }

  if (disconnected) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    const WifiRuntimeState st = sm_.state();
    WifiActions a{};
    if (st == WifiRuntimeState::kStaTesting) {
      a = sm_.onStaFailed(disconnectReasonToText(reason), now_ms);
    } else if (st == WifiRuntimeState::kStaConnecting) {
      // Keep retrying during boot timeout unless auth explicitly failed.
      if (reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT) {
        a = sm_.onStaFailed(disconnectReasonToText(reason), now_ms);
      }
    } else if (st == WifiRuntimeState::kStaConnected) {
      a = sm_.onStaDisconnected(now_ms);
    }
    xSemaphoreGive(mutex_);
    applyActions(a, now_ms);
  }

  // 4. Advance timers & fallback retry.
  WifiHardwareSnapshot hw{};
  hw.ap_clients = static_cast<uint8_t>(WiFi.softAPgetStationNum());
  hw.rssi = WiFi.status() == WL_CONNECTED ? static_cast<int8_t>(WiFi.RSSI()) : 0;

  xSemaphoreTake(mutex_, portMAX_DELAY);
  const WifiActions tick_actions = sm_.tick(now_ms, hw);
  xSemaphoreGive(mutex_);
  applyActions(tick_actions, now_ms);

  // 5. Async Wi-Fi scan progression & DNS captive portal.
  handleScanTick();
  if (dns_running_) {
    dns_server_.processNextRequest();
  }

  // 6. RGB status LED.
  updateLed(now_ms, ota_flashing);
}

void WifiManager::applyActions(const WifiActions& actions, uint32_t /*now_ms*/) {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const WifiConfig active = sm_.activeConfig();
  const WifiConfig candidate = sm_.candidateConfig();
  const WifiRuntimeState state = sm_.state();
  xSemaphoreGive(mutex_);

  if (actions.reset_config_store) {
    store_.reset();
    store_.save(active);
  } else if (actions.persist_config) {
    store_.save(active);
  }

  if (actions.start_ap_sta_test) {
    startApStaTestLocked(candidate);
  } else if (actions.start_ap) {
    startApLocked(active);
  } else if (actions.start_sta) {
    startStaLocked(active);
  } else if (actions.stop_ap_keep_sta) {
    stopApKeepStaLocked();
  }

  if (actions.start_dns) {
    startDnsIfNeeded();
  } else if (actions.stop_dns) {
    stopDnsIfNeeded();
  }

  if (actions.stop_mdns && mdns_running_) {
    MDNS.end();
    mdns_running_ = false;
  } else if (actions.restart_mdns) {
    restartMdns(active.hostname);
  }

  if (actions.start_ap || actions.start_sta || actions.start_ap_sta_test ||
      actions.stop_ap_keep_sta) {
    Serial.printf("[wifi] state=%s ip=%s host=%s.local\n", wifiRuntimeStateName(state),
                  sm_.currentIp(), active.hostname);
  }
}

void WifiManager::startApLocked(const WifiConfig& cfg) {
  scan_temporarily_enabled_sta_ = false;
  WiFi.disconnect(false, false);
  WiFi.mode(WIFI_AP);
  const char* pass = cfg.ap_password[0] != '\0' ? cfg.ap_password : nullptr;
  WiFi.softAP(cfg.ap_ssid, pass);
  Serial.printf("[wifi] AP started ssid=%s open=%s ip=%s\n", cfg.ap_ssid,
                pass == nullptr ? "yes" : "no", kApIpAddress);
}

void WifiManager::startStaLocked(const WifiConfig& cfg) {
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(cfg.hostname);
  const char* pass = cfg.sta_password[0] != '\0' ? cfg.sta_password : nullptr;
  WiFi.begin(cfg.sta_ssid, pass);
  Serial.printf("[wifi] STA connecting ssid=%s host=%s.local\n", cfg.sta_ssid, cfg.hostname);
}

void WifiManager::startApStaTestLocked(const WifiConfig& cfg) {
  WiFi.mode(WIFI_AP_STA);
  const char* ap_pass = cfg.ap_password[0] != '\0' ? cfg.ap_password : nullptr;
  WiFi.softAP(cfg.ap_ssid, ap_pass);
  WiFi.setHostname(cfg.hostname);
  const char* sta_pass = cfg.sta_password[0] != '\0' ? cfg.sta_password : nullptr;
  WiFi.begin(cfg.sta_ssid, sta_pass);
  Serial.printf("[wifi] AP+STA testing ssid=%s\n", cfg.sta_ssid);
}

void WifiManager::stopApKeepStaLocked() {
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  Serial.println("[wifi] AP stopped; STA active");
}

void WifiManager::startDnsIfNeeded() {
  if (!dns_running_) {
    IPAddress ap_ip(192, 168, 4, 1);
    dns_server_.setErrorReplyCode(DNSReplyCode::NoError);
    dns_server_.start(kDnsPort, "*", ap_ip);
    dns_running_ = true;
  }
}

void WifiManager::stopDnsIfNeeded() {
  if (dns_running_) {
    dns_server_.stop();
    dns_running_ = false;
  }
}

void WifiManager::restartMdns(const char* hostname) {
  if (mdns_running_) {
    MDNS.end();
    mdns_running_ = false;
  }
  if (hostname != nullptr && hostname[0] != '\0' && MDNS.begin(hostname)) {
    MDNS.addService("http", "tcp", 80);
    mdns_running_ = true;
    Serial.printf("[wifi] mDNS active: http://%s.local/\n", hostname);
  }
}

void WifiManager::handleScanTick() {
  bool should_start = false;
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (scan_pending_ && !scan_active_) {
    scan_pending_ = false;
    should_start = true;
  }
  xSemaphoreGive(mutex_);

  if (should_start) {
    const wifi_mode_t cur = WiFi.getMode();
    if (cur == WIFI_AP) {
      WiFi.mode(WIFI_AP_STA);
      scan_temporarily_enabled_sta_ = true;
    } else {
      scan_temporarily_enabled_sta_ = false;
    }
    const int16_t ret = WiFi.scanNetworks(true, false);
    if (ret == WIFI_SCAN_RUNNING) {
      scan_active_ = true;
    } else {
      xSemaphoreTake(mutex_, portMAX_DELAY);
      scan_results_.status = WifiScanStatus::kDone;
      scan_results_.count = 0;
      xSemaphoreGive(mutex_);
      if (scan_temporarily_enabled_sta_) {
        scan_temporarily_enabled_sta_ = false;
        WiFi.mode(WIFI_AP);
      }
    }
    return;
  }

  if (!scan_active_) {
    return;
  }

  const int16_t count = WiFi.scanComplete();
  if (count == WIFI_SCAN_RUNNING) {
    return;
  }

  scan_active_ = false;
  WifiScanList list{};
  list.status = WifiScanStatus::kDone;
  if (count > 0) {
    for (int16_t i = 0; i < count; ++i) {
      const String ssid = WiFi.SSID(i);
      const int8_t rssi = static_cast<int8_t>(WiFi.RSSI(i));
      const bool secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
      const uint8_t channel = static_cast<uint8_t>(WiFi.channel(i));
      insertScanNetwork(list, ssid.c_str(), rssi, secure, channel);
    }
  }
  WiFi.scanDelete();

  xSemaphoreTake(mutex_, portMAX_DELAY);
  scan_results_ = list;
  const WifiRuntimeState st = sm_.state();
  xSemaphoreGive(mutex_);

  if (scan_temporarily_enabled_sta_) {
    scan_temporarily_enabled_sta_ = false;
    if (st == WifiRuntimeState::kApStandalone || st == WifiRuntimeState::kApFallback) {
      WiFi.mode(WIFI_AP);
    }
  }
}

void WifiManager::updateLed(uint32_t now_ms, bool ota_flashing) {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const WifiRuntimeState st = sm_.state();
  xSemaphoreGive(mutex_);

  const RgbColor color = computeWifiLedColor(st, reset_button_.isHolding(), now_ms, ota_flashing);
  if (!led_initialized_ || color != last_led_color_) {
    rgbLedWrite(static_cast<uint8_t>(status_led_pin_), color.r, color.g, color.b);
    last_led_color_ = color;
    led_initialized_ = true;
  }
}

DeviceStateView WifiManager::getDeviceStateSnapshot(const char* version, uint32_t now_ms) const {
  DeviceStateView view{};
  view.version = version;
  view.uptime_ms = now_ms;

  xSemaphoreTake(mutex_, portMAX_DELAY);
  view.wifi_config = sm_.activeConfig();
  view.wifi_state = sm_.state();
  copyStr(view.hw.sta_ip, sizeof(view.hw.sta_ip), sm_.currentIp());
  xSemaphoreGive(mutex_);

  view.hw.ap_clients = static_cast<uint8_t>(WiFi.softAPgetStationNum());
  view.hw.rssi = WiFi.status() == WL_CONNECTED ? static_cast<int8_t>(WiFi.RSSI()) : 0;
  view.active_ip = view.hw.sta_ip;
  return view;
}

WifiStatusSnapshot WifiManager::getWifiStatusSnapshot() const {
  WifiStatusSnapshot snap{};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  snap.config = sm_.activeConfig();
  snap.state = sm_.state();
  snap.sta_test = sm_.staTest();
  copyStr(snap.active_ip, sizeof(snap.active_ip), sm_.currentIp());
  xSemaphoreGive(mutex_);

  snap.hw.ap_clients = static_cast<uint8_t>(WiFi.softAPgetStationNum());
  snap.hw.rssi = WiFi.status() == WL_CONNECTED ? static_cast<int8_t>(WiFi.RSSI()) : 0;
  return snap;
}

bool WifiManager::isApActive() const {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool active = isApActiveState(sm_.state());
  xSemaphoreGive(mutex_);
  return active;
}

bool WifiManager::isStaConnected() const {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool connected = sm_.state() == WifiRuntimeState::kStaConnected;
  xSemaphoreGive(mutex_);
  return connected && WiFi.status() == WL_CONNECTED;
}

bool WifiManager::requestScan() {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (!scan_active_ && !scan_pending_) {
    scan_pending_ = true;
    scan_results_.status = WifiScanStatus::kScanning;
    scan_results_.count = 0;
  }
  xSemaphoreGive(mutex_);
  return true;
}

WifiScanList WifiManager::getScanSnapshot() const {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const WifiScanList copy = scan_results_;
  xSemaphoreGive(mutex_);
  return copy;
}

ConfigSubmitResult WifiManager::submitConfigPatch(const WifiConfigPatch& patch) {
  ConfigSubmitResult result{};

  xSemaphoreTake(mutex_, portMAX_DELAY);
  const WifiRuntimeState st = sm_.state();
  if (st == WifiRuntimeState::kStaTesting || st == WifiRuntimeState::kTransitionToSta ||
      st == WifiRuntimeState::kSwitchingToAp) {
    xSemaphoreGive(mutex_);
    result.status = ConfigSubmitStatus::kBusy;
    result.message = "Wi-Fi transition already in progress";
    return result;
  }

  WifiConfig candidate{};
  const auto val = applyWifiConfigPatch(sm_.activeConfig(), patch, candidate);
  if (!val.ok()) {
    xSemaphoreGive(mutex_);
    result.status = ConfigSubmitStatus::kInvalidInput;
    result.message = val.message;
    return result;
  }

  pending_config_ = candidate;
  pending_config_update_ = true;
  copyStr(result.ap_ssid, sizeof(result.ap_ssid), candidate.ap_ssid);

  const bool will_test_sta =
      candidate.mode == WifiMode::kSta &&
      !(st == WifiRuntimeState::kStaConnected &&
        std::strcmp(sm_.activeConfig().sta_ssid, candidate.sta_ssid) == 0 &&
        std::strcmp(sm_.activeConfig().sta_password, candidate.sta_password) == 0);
  xSemaphoreGive(mutex_);

  if (will_test_sta) {
    result.status = ConfigSubmitStatus::kAcceptedTesting;
    result.message = "Testing Wi-Fi connection while keeping Access Point active";
  } else {
    result.status = ConfigSubmitStatus::kAcceptedImmediate;
    result.message = "Applying Wi-Fi settings";
  }
  return result;
}

void WifiManager::requestResetToAp() {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  pending_config_update_ = false;
  pending_http_reset_ = true;
  xSemaphoreGive(mutex_);
}

void WifiManager::formatSummary(char* out, size_t out_size) const {
  if (out == nullptr || out_size == 0) {
    return;
  }
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const WifiRuntimeState st = sm_.state();
  const char* ip = sm_.currentIp();
  const char* host = sm_.activeConfig().hostname;
  std::snprintf(out, out_size, "wifi=%s ip=%s host=%s.local", wifiRuntimeStateName(st), ip, host);
  xSemaphoreGive(mutex_);
}

}  // namespace opendraft
