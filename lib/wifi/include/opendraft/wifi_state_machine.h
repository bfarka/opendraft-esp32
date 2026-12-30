#pragma once

#include <opendraft/wifi_config.h>

#include <cstdint>

namespace opendraft {

inline constexpr size_t kMaxIpStrLen = 16;
inline constexpr size_t kMaxWifiErrorLen = 64;

enum class WifiRuntimeState : uint8_t {
  kApStandalone = 0,
  kStaConnecting,
  kStaConnected,
  kApFallback,
  kStaTesting,
  kTransitionToSta,
  kSwitchingToAp,
};

enum class StaTestStatus : uint8_t {
  kIdle = 0,
  kTesting,
  kSucceeded,
  kFailed,
};

struct StaTestState {
  StaTestStatus status = StaTestStatus::kIdle;
  char target_ssid[kMaxSsidLen + 1] = {};
  char ip[kMaxIpStrLen] = {};
  char error[kMaxWifiErrorLen] = {};
};

struct WifiTimingConfig {
  uint32_t sta_boot_timeout_ms = 20000;
  uint32_t sta_test_timeout_ms = 15000;
  uint32_t sta_retry_interval_ms = 60000;
  uint32_t transition_to_sta_grace_ms = 4000;
  uint32_t switch_to_ap_grace_ms = 1500;
};

struct WifiHardwareSnapshot {
  uint8_t ap_clients = 0;
  int8_t rssi = 0;
  char sta_ip[kMaxIpStrLen] = {};
};

struct WifiActions {
  bool start_ap = false;
  bool start_sta = false;
  bool start_ap_sta_test = false;
  bool stop_ap_keep_sta = false;
  bool persist_config = false;
  bool reset_config_store = false;
  bool start_dns = false;
  bool stop_dns = false;
  bool restart_mdns = false;
  bool stop_mdns = false;
};

const char* wifiRuntimeStateName(WifiRuntimeState state);
const char* staTestStatusName(StaTestStatus status);
bool isApActiveState(WifiRuntimeState state);

class WifiStateMachine {
 public:
  explicit WifiStateMachine(const WifiTimingConfig& timing = WifiTimingConfig{});

  WifiActions begin(const WifiConfig& initial_config, uint32_t now_ms);
  WifiActions requestConfigUpdate(const WifiConfig& next_config, uint32_t now_ms, bool* accepted,
                                  const char** reject_reason);
  WifiActions requestResetToAp(uint32_t now_ms, bool immediate = false);
  WifiActions onStaConnected(const char* ip, uint32_t now_ms);
  WifiActions onStaFailed(const char* reason, uint32_t now_ms);
  WifiActions onStaDisconnected(uint32_t now_ms);
  WifiActions tick(uint32_t now_ms, const WifiHardwareSnapshot& hw);

  WifiRuntimeState state() const { return state_; }
  const WifiConfig& activeConfig() const { return active_config_; }
  const WifiConfig& candidateConfig() const { return candidate_config_; }
  const StaTestState& staTest() const { return sta_test_; }
  const char* currentIp() const { return current_ip_; }

 private:
  WifiTimingConfig timing_;
  WifiRuntimeState state_ = WifiRuntimeState::kApStandalone;
  WifiRuntimeState prev_state_ = WifiRuntimeState::kApStandalone;
  WifiConfig active_config_ = defaultWifiConfig();
  WifiConfig prev_config_ = defaultWifiConfig();
  WifiConfig candidate_config_ = defaultWifiConfig();
  StaTestState sta_test_{};
  char current_ip_[kMaxIpStrLen] = {};
  uint32_t state_entered_ms_ = 0;
  uint32_t last_retry_ms_ = 0;
};

}  // namespace opendraft
