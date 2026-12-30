#pragma once

#include <opendraft/ota_state_machine.h>
#include <opendraft/wifi_config.h>
#include <opendraft/wifi_state_machine.h>

#include <cstddef>
#include <cstdint>

namespace opendraft {

inline constexpr size_t kMaxScanNetworks = 20;

struct WifiScanEntry {
  char ssid[kMaxSsidLen + 1] = {};
  int8_t rssi = 0;
  bool secure = false;
  uint8_t channel = 0;
};

enum class WifiScanStatus : uint8_t {
  kIdle = 0,
  kScanning,
  kDone,
};

struct WifiScanList {
  WifiScanStatus status = WifiScanStatus::kIdle;
  WifiScanEntry entries[kMaxScanNetworks] = {};
  size_t count = 0;
};

struct DeviceStateView {
  const char* version = "";
  uint32_t uptime_ms = 0;
  WifiConfig wifi_config = defaultWifiConfig();
  WifiRuntimeState wifi_state = WifiRuntimeState::kApStandalone;
  WifiHardwareSnapshot hw{};
  const char* active_ip = kApIpAddress;
  OtaSummaryView ota{};
};

const char* wifiScanStatusName(WifiScanStatus status);

void insertScanNetwork(WifiScanList& list, const char* ssid, int8_t rssi, bool secure,
                       uint8_t channel);

bool encodeDeviceStateJson(const DeviceStateView& view, char* out, size_t cap, size_t* out_len);

bool encodeWifiStatusJson(const WifiConfig& cfg, WifiRuntimeState state,
                          const WifiHardwareSnapshot& hw, const StaTestState& sta_test,
                          const char* active_ip, char* out, size_t cap, size_t* out_len);

bool encodeWifiScanJson(const WifiScanList& list, char* out, size_t cap, size_t* out_len);

bool encodeActionResponseJson(bool ok, const char* action, const char* message, const char* ap_ssid,
                              const char* ap_ip, char* out, size_t cap, size_t* out_len);

bool encodeErrorJson(const char* error, char* out, size_t cap, size_t* out_len);

bool encodeOtaStatusJson(const OtaStatusView& view, char* out, size_t cap, size_t* out_len);

bool decodeOtaConfigPatchJson(const char* body, size_t len, bool& has_auto_check, bool& auto_check,
                              const char** error_out);

bool decodeWifiConfigPatchJson(const char* body, size_t len, WifiConfigPatch& out,
                               const char** error_out);

bool isCaptivePortalProbePath(const char* uri);

bool shouldRedirectCaptivePortal(bool ap_active, const char* host, const char* ap_ip,
                                 const char* hostname);

}  // namespace opendraft
