#pragma once

#include <DNSServer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <opendraft/api_codec.h>
#include <opendraft/reset_button.h>
#include <opendraft/status_led.h>
#include <opendraft/wifi_config.h>
#include <opendraft/wifi_state_machine.h>

#include "nvs_config_store.h"

namespace opendraft {

struct WifiStatusSnapshot {
  WifiConfig config = defaultWifiConfig();
  WifiRuntimeState state = WifiRuntimeState::kApStandalone;
  WifiHardwareSnapshot hw{};
  StaTestState sta_test{};
  char active_ip[kMaxIpStrLen] = {};
};

enum class ConfigSubmitStatus : uint8_t {
  kAcceptedImmediate = 0,
  kAcceptedTesting,
  kInvalidInput,
  kBusy,
};

struct ConfigSubmitResult {
  ConfigSubmitStatus status = ConfigSubmitStatus::kInvalidInput;
  const char* message = "";
  char ap_ssid[kMaxSsidLen + 1] = {};
};

class WifiManager {
 public:
  WifiManager(int status_led_pin, int boot_button_pin);

  void begin(uint32_t now_ms);
  void tick(uint32_t now_ms, bool ota_flashing = false);

  // Thread-safe methods callable from esp_http_server (httpd task).
  DeviceStateView getDeviceStateSnapshot(const char* version, uint32_t now_ms) const;
  WifiStatusSnapshot getWifiStatusSnapshot() const;
  bool isApActive() const;
  bool isStaConnected() const;
  bool requestScan();
  WifiScanList getScanSnapshot() const;
  ConfigSubmitResult submitConfigPatch(const WifiConfigPatch& patch);
  void requestResetToAp();

  // Read-only diagnostics for serial heartbeat.
  void formatSummary(char* out, size_t out_size) const;

 private:
  void applyActions(const WifiActions& actions, uint32_t now_ms);
  void startApLocked(const WifiConfig& cfg);
  static void startStaLocked(const WifiConfig& cfg);
  static void startApStaTestLocked(const WifiConfig& cfg);
  static void stopApKeepStaLocked();
  void startDnsIfNeeded();
  void stopDnsIfNeeded();
  void restartMdns(const char* hostname);
  void handleScanTick();
  void updateLed(uint32_t now_ms, bool ota_flashing);

  static const char* disconnectReasonToText(uint8_t reason);

  int status_led_pin_;
  int boot_button_pin_;

  mutable SemaphoreHandle_t mutex_ = nullptr;
  NvsWifiConfigStore store_;
  WifiStateMachine sm_;
  ResetButtonMonitor reset_button_;
  DNSServer dns_server_;

  bool dns_running_ = false;
  bool mdns_running_ = false;
  bool scan_pending_ = false;
  bool scan_active_ = false;
  bool scan_temporarily_enabled_sta_ = false;
  WifiScanList scan_results_{};

  bool pending_config_update_ = false;
  WifiConfig pending_config_ = defaultWifiConfig();
  bool pending_http_reset_ = false;

  // Written by WiFi.onEvent callback, drained in tick().
  bool event_got_ip_ = false;
  char event_ip_[kMaxIpStrLen] = {};
  bool event_disconnected_ = false;
  uint8_t event_disconnect_reason_ = 0;

  RgbColor last_led_color_{255, 255, 255};
  bool led_initialized_ = false;
};

}  // namespace opendraft
