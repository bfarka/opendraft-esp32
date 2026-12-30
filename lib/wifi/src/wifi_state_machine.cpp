#include "opendraft/wifi_state_machine.h"

#include <cstring>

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

bool sameStaCredentials(const WifiConfig& a, const WifiConfig& b) {
  return std::strcmp(a.sta_ssid, b.sta_ssid) == 0 &&
         std::strcmp(a.sta_password, b.sta_password) == 0;
}

}  // namespace

const char* wifiRuntimeStateName(WifiRuntimeState state) {
  switch (state) {
    case WifiRuntimeState::kApStandalone:
      return "AP_STANDALONE";
    case WifiRuntimeState::kStaConnecting:
      return "STA_CONNECTING";
    case WifiRuntimeState::kStaConnected:
      return "STA_CONNECTED";
    case WifiRuntimeState::kApFallback:
      return "AP_FALLBACK";
    case WifiRuntimeState::kStaTesting:
      return "STA_TESTING";
    case WifiRuntimeState::kTransitionToSta:
      return "TRANSITION_TO_STA";
    case WifiRuntimeState::kSwitchingToAp:
      return "SWITCHING_TO_AP";
  }
  return "AP_STANDALONE";
}

const char* staTestStatusName(StaTestStatus status) {
  switch (status) {
    case StaTestStatus::kIdle:
      return "IDLE";
    case StaTestStatus::kTesting:
      return "TESTING";
    case StaTestStatus::kSucceeded:
      return "SUCCEEDED";
    case StaTestStatus::kFailed:
      return "FAILED";
  }
  return "IDLE";
}

bool isApActiveState(WifiRuntimeState state) {
  return state == WifiRuntimeState::kApStandalone || state == WifiRuntimeState::kApFallback ||
         state == WifiRuntimeState::kStaTesting || state == WifiRuntimeState::kTransitionToSta;
}

WifiStateMachine::WifiStateMachine(const WifiTimingConfig& timing) : timing_(timing) {
  copyStr(current_ip_, sizeof(current_ip_), kApIpAddress);
}

WifiActions WifiStateMachine::begin(const WifiConfig& initial_config, uint32_t now_ms) {
  WifiActions actions{};
  active_config_ = initial_config;
  prev_config_ = initial_config;
  candidate_config_ = initial_config;
  sta_test_ = StaTestState{};
  state_entered_ms_ = now_ms;
  last_retry_ms_ = now_ms;

  if (active_config_.mode == WifiMode::kSta && active_config_.sta_ssid[0] != '\0') {
    state_ = WifiRuntimeState::kStaConnecting;
    prev_state_ = WifiRuntimeState::kStaConnecting;
    current_ip_[0] = '\0';
    actions.start_sta = true;
    actions.stop_dns = true;
  } else {
    state_ = WifiRuntimeState::kApStandalone;
    prev_state_ = WifiRuntimeState::kApStandalone;
    copyStr(current_ip_, sizeof(current_ip_), kApIpAddress);
    actions.start_ap = true;
    actions.start_dns = true;
    actions.restart_mdns = true;
  }
  return actions;
}

WifiActions WifiStateMachine::requestConfigUpdate(const WifiConfig& next_config, uint32_t now_ms,
                                                  bool* accepted, const char** reject_reason) {
  WifiActions actions{};
  if (accepted != nullptr) {
    *accepted = false;
  }
  if (reject_reason != nullptr) {
    *reject_reason = "";
  }

  if (state_ == WifiRuntimeState::kStaTesting || state_ == WifiRuntimeState::kTransitionToSta ||
      state_ == WifiRuntimeState::kSwitchingToAp) {
    if (reject_reason != nullptr) {
      *reject_reason = "Wi-Fi transition already in progress";
    }
    return actions;
  }

  if (accepted != nullptr) {
    *accepted = true;
  }

  if (next_config.mode == WifiMode::kSta) {
    if (state_ == WifiRuntimeState::kStaConnected &&
        sameStaCredentials(active_config_, next_config)) {
      const bool hostname_changed = std::strcmp(active_config_.hostname, next_config.hostname) != 0;
      active_config_ = next_config;
      actions.persist_config = true;
      if (hostname_changed) {
        actions.restart_mdns = true;
      }
      return actions;
    }

    prev_state_ = state_;
    prev_config_ = active_config_;
    candidate_config_ = next_config;
    state_ = WifiRuntimeState::kStaTesting;
    state_entered_ms_ = now_ms;

    sta_test_ = StaTestState{};
    sta_test_.status = StaTestStatus::kTesting;
    copyStr(sta_test_.target_ssid, sizeof(sta_test_.target_ssid), next_config.sta_ssid);

    actions.start_ap_sta_test = true;
    actions.start_dns = true;
    return actions;
  }

  // Switching to or updating Standalone AP mode: persist immediately and wait briefly so the
  // HTTP response finishes cleanly before changing the radio state.
  active_config_ = next_config;
  candidate_config_ = next_config;
  sta_test_ = StaTestState{};
  state_ = WifiRuntimeState::kSwitchingToAp;
  state_entered_ms_ = now_ms;
  actions.persist_config = true;
  return actions;
}

WifiActions WifiStateMachine::requestResetToAp(uint32_t now_ms, bool immediate) {
  WifiActions actions{};
  active_config_ = defaultWifiConfig();
  prev_config_ = active_config_;
  candidate_config_ = active_config_;
  sta_test_ = StaTestState{};
  state_entered_ms_ = now_ms;
  last_retry_ms_ = now_ms;
  actions.reset_config_store = true;

  if (immediate) {
    state_ = WifiRuntimeState::kApStandalone;
    prev_state_ = WifiRuntimeState::kApStandalone;
    copyStr(current_ip_, sizeof(current_ip_), kApIpAddress);
    actions.start_ap = true;
    actions.start_dns = true;
    actions.restart_mdns = true;
  } else {
    state_ = WifiRuntimeState::kSwitchingToAp;
  }
  return actions;
}

WifiActions WifiStateMachine::onStaConnected(const char* ip, uint32_t now_ms) {
  WifiActions actions{};
  if (state_ == WifiRuntimeState::kStaConnecting) {
    state_ = WifiRuntimeState::kStaConnected;
    state_entered_ms_ = now_ms;
    copyStr(current_ip_, sizeof(current_ip_), ip);
    actions.stop_dns = true;
    actions.restart_mdns = true;
  } else if (state_ == WifiRuntimeState::kStaTesting) {
    active_config_ = candidate_config_;
    state_ = WifiRuntimeState::kTransitionToSta;
    state_entered_ms_ = now_ms;
    copyStr(current_ip_, sizeof(current_ip_), ip);
    sta_test_.status = StaTestStatus::kSucceeded;
    copyStr(sta_test_.ip, sizeof(sta_test_.ip), ip);
    sta_test_.error[0] = '\0';
    actions.persist_config = true;
    actions.restart_mdns = true;
  }
  return actions;
}

WifiActions WifiStateMachine::onStaFailed(const char* reason, uint32_t now_ms) {
  WifiActions actions{};
  const char* msg = (reason != nullptr && reason[0] != '\0') ? reason : "Connection failed";

  if (state_ == WifiRuntimeState::kStaTesting) {
    sta_test_.status = StaTestStatus::kFailed;
    sta_test_.ip[0] = '\0';
    copyStr(sta_test_.error, sizeof(sta_test_.error), msg);
    active_config_ = prev_config_;
    state_entered_ms_ = now_ms;
    last_retry_ms_ = now_ms;

    if (prev_state_ == WifiRuntimeState::kStaConnected) {
      state_ = WifiRuntimeState::kStaConnecting;
      actions.start_sta = true;
      actions.stop_dns = true;
    } else if (prev_state_ == WifiRuntimeState::kApFallback) {
      state_ = WifiRuntimeState::kApFallback;
      copyStr(current_ip_, sizeof(current_ip_), kApIpAddress);
      actions.start_ap = true;
      actions.start_dns = true;
    } else {
      state_ = WifiRuntimeState::kApStandalone;
      copyStr(current_ip_, sizeof(current_ip_), kApIpAddress);
      actions.start_ap = true;
      actions.start_dns = true;
    }
  } else if (state_ == WifiRuntimeState::kStaConnecting) {
    state_ = WifiRuntimeState::kApFallback;
    state_entered_ms_ = now_ms;
    last_retry_ms_ = now_ms;
    copyStr(current_ip_, sizeof(current_ip_), kApIpAddress);
    actions.start_ap = true;
    actions.start_dns = true;
    actions.restart_mdns = true;
  }
  return actions;
}

WifiActions WifiStateMachine::onStaDisconnected(uint32_t now_ms) {
  WifiActions actions{};
  if (state_ == WifiRuntimeState::kStaConnected) {
    state_ = WifiRuntimeState::kStaConnecting;
    state_entered_ms_ = now_ms;
    current_ip_[0] = '\0';
    actions.start_sta = true;
  }
  return actions;
}

WifiActions WifiStateMachine::tick(uint32_t now_ms, const WifiHardwareSnapshot& hw) {
  WifiActions actions{};

  switch (state_) {
    case WifiRuntimeState::kStaConnecting:
      if (now_ms - state_entered_ms_ >= timing_.sta_boot_timeout_ms) {
        return onStaFailed("Connection timed out", now_ms);
      }
      break;

    case WifiRuntimeState::kStaTesting:
      if (now_ms - state_entered_ms_ >= timing_.sta_test_timeout_ms) {
        return onStaFailed("Connection timed out", now_ms);
      }
      break;

    case WifiRuntimeState::kApFallback:
      if (hw.ap_clients == 0 && active_config_.mode == WifiMode::kSta &&
          active_config_.sta_ssid[0] != '\0' &&
          now_ms - last_retry_ms_ >= timing_.sta_retry_interval_ms) {
        last_retry_ms_ = now_ms;
        state_ = WifiRuntimeState::kStaConnecting;
        state_entered_ms_ = now_ms;
        current_ip_[0] = '\0';
        actions.start_sta = true;
        actions.stop_dns = true;
      }
      break;

    case WifiRuntimeState::kTransitionToSta:
      if (now_ms - state_entered_ms_ >= timing_.transition_to_sta_grace_ms) {
        state_ = WifiRuntimeState::kStaConnected;
        state_entered_ms_ = now_ms;
        actions.stop_ap_keep_sta = true;
        actions.stop_dns = true;
      }
      break;

    case WifiRuntimeState::kSwitchingToAp:
      if (now_ms - state_entered_ms_ >= timing_.switch_to_ap_grace_ms) {
        state_ = WifiRuntimeState::kApStandalone;
        state_entered_ms_ = now_ms;
        copyStr(current_ip_, sizeof(current_ip_), kApIpAddress);
        actions.start_ap = true;
        actions.start_dns = true;
        actions.restart_mdns = true;
      }
      break;

    case WifiRuntimeState::kApStandalone:
    case WifiRuntimeState::kStaConnected:
      break;
  }

  return actions;
}

}  // namespace opendraft
