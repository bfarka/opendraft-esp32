#pragma once

#include <cstddef>
#include <cstdint>

namespace opendraft {

inline constexpr size_t kMaxSsidLen = 32;
inline constexpr size_t kMaxPasswordLen = 64;
inline constexpr size_t kMinWpa2PasswordLen = 8;
inline constexpr size_t kMaxWpa2PassphraseLen = 63;
inline constexpr size_t kMaxHostnameLen = 32;

inline constexpr const char* kDefaultApSsid = "opendraft";
inline constexpr const char* kDefaultHostname = "opendraft";
inline constexpr const char* kApIpAddress = "192.168.4.1";

enum class WifiMode : uint8_t {
  kAp = 0,
  kSta = 1,
};

struct WifiConfig {
  WifiMode mode = WifiMode::kAp;
  char sta_ssid[kMaxSsidLen + 1] = {};
  char sta_password[kMaxPasswordLen + 1] = {};
  char ap_ssid[kMaxSsidLen + 1] = {};
  char ap_password[kMaxPasswordLen + 1] = {};
  char hostname[kMaxHostnameLen + 1] = {};
};

struct WifiConfigPatch {
  bool has_mode = false;
  WifiMode mode = WifiMode::kAp;

  bool has_sta_ssid = false;
  char sta_ssid[kMaxSsidLen + 1] = {};

  bool has_sta_password = false;
  char sta_password[kMaxPasswordLen + 1] = {};
  bool clear_sta_password = false;

  bool has_ap_ssid = false;
  char ap_ssid[kMaxSsidLen + 1] = {};

  bool has_ap_password = false;
  char ap_password[kMaxPasswordLen + 1] = {};
  bool clear_ap_password = false;

  bool has_hostname = false;
  char hostname[kMaxHostnameLen + 1] = {};
};

enum class ConfigError : uint8_t {
  kNone = 0,
  kInvalidApSsid,
  kInvalidApPassword,
  kInvalidStaSsid,
  kInvalidStaPassword,
  kInvalidHostname,
};

struct ConfigValidationResult {
  ConfigError error = ConfigError::kNone;
  const char* message = "";

  bool ok() const { return error == ConfigError::kNone; }
};

WifiConfig defaultWifiConfig();

bool isValidSsid(const char* ssid);
bool isValidApPassword(const char* password);
bool isValidStaPassword(const char* password);
bool normalizeAndValidateHostname(const char* input, char* out, size_t out_size);

ConfigValidationResult validateWifiConfig(const WifiConfig& cfg);
ConfigValidationResult applyWifiConfigPatch(const WifiConfig& current, const WifiConfigPatch& patch,
                                            WifiConfig& out);

class WifiConfigStore {
 public:
  virtual ~WifiConfigStore() = default;
  virtual bool load(WifiConfig& out) = 0;
  virtual bool save(const WifiConfig& cfg) = 0;
  virtual bool reset() = 0;
};

}  // namespace opendraft
