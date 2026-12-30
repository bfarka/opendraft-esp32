#include "opendraft/wifi_config.h"

#include <cstring>

namespace opendraft {
namespace {

void copyStringBounded(char* dst, size_t dst_size, const char* src) {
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

bool isPrintableAscii(char ch) {
  const auto c = static_cast<unsigned char>(ch);
  return c >= 0x20 && c <= 0x7E;
}

bool isHexDigit(char ch) {
  return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
}

bool isLowerAsciiHostnameChar(char ch) {
  return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-';
}

bool isAllPrintableAscii(const char* str, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    if (!isPrintableAscii(str[i])) {
      return false;
    }
  }
  return true;
}

bool isValidWpa2Passphrase(const char* password, size_t len) {
  if (len < kMinWpa2PasswordLen || len > kMaxWpa2PassphraseLen) {
    return false;
  }
  return isAllPrintableAscii(password, len);
}

bool isValidWpa2HexPsk(const char* password, size_t len) {
  if (len != kMaxPasswordLen) {
    return false;
  }
  for (size_t i = 0; i < len; ++i) {
    if (!isHexDigit(password[i])) {
      return false;
    }
  }
  return true;
}

}  // namespace

WifiConfig defaultWifiConfig() {
  WifiConfig cfg{};
  cfg.mode = WifiMode::kAp;
  copyStringBounded(cfg.ap_ssid, sizeof(cfg.ap_ssid), kDefaultApSsid);
  copyStringBounded(cfg.hostname, sizeof(cfg.hostname), kDefaultHostname);
  return cfg;
}

bool isValidSsid(const char* ssid) {
  if (ssid == nullptr) {
    return false;
  }
  const size_t len = std::strlen(ssid);
  if (len == 0 || len > kMaxSsidLen) {
    return false;
  }
  for (size_t i = 0; i < len; ++i) {
    const auto c = static_cast<unsigned char>(ssid[i]);
    if (c < 0x20 || c == 0x7F) {
      return false;
    }
  }
  return true;
}

bool isValidApPassword(const char* password) {
  if (password == nullptr) {
    return false;
  }
  const size_t len = std::strlen(password);
  if (len == 0) {
    return true;
  }
  return isValidWpa2Passphrase(password, len);
}

bool isValidStaPassword(const char* password) {
  if (password == nullptr) {
    return false;
  }
  const size_t len = std::strlen(password);
  if (len == 0) {
    return true;
  }
  return isValidWpa2Passphrase(password, len) || isValidWpa2HexPsk(password, len);
}

bool normalizeAndValidateHostname(const char* input, char* out, size_t out_size) {
  if (input == nullptr || out == nullptr || out_size < 2) {
    return false;
  }
  const size_t len = std::strlen(input);
  if (len == 0 || len > kMaxHostnameLen || len >= out_size) {
    return false;
  }

  for (size_t i = 0; i < len; ++i) {
    char c = input[i];
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
    if (!isLowerAsciiHostnameChar(c)) {
      return false;
    }
    if ((i == 0 || i == len - 1) && c == '-') {
      return false;
    }
    out[i] = c;
  }
  out[len] = '\0';
  return true;
}

ConfigValidationResult validateWifiConfig(const WifiConfig& cfg) {
  if (!isValidSsid(cfg.ap_ssid)) {
    return {ConfigError::kInvalidApSsid, "AP SSID must be 1 to 32 valid characters"};
  }
  if (!isValidApPassword(cfg.ap_password)) {
    return {ConfigError::kInvalidApPassword,
            "AP password must be empty (open) or 8 to 63 printable ASCII characters"};
  }
  char normalized_host[kMaxHostnameLen + 1] = {};
  if (!normalizeAndValidateHostname(cfg.hostname, normalized_host, sizeof(normalized_host)) ||
      std::strcmp(normalized_host, cfg.hostname) != 0) {
    return {ConfigError::kInvalidHostname,
            "Hostname must be 1 to 32 lowercase letters, digits, or hyphens (no leading/trailing "
            "hyphen)"};
  }
  if (cfg.mode == WifiMode::kSta) {
    if (!isValidSsid(cfg.sta_ssid)) {
      return {ConfigError::kInvalidStaSsid, "Wi-Fi SSID must be 1 to 32 valid characters"};
    }
    if (!isValidStaPassword(cfg.sta_password)) {
      return {ConfigError::kInvalidStaPassword,
              "Wi-Fi password must be empty (open), 8 to 63 printable ASCII characters, or a "
              "64-char hex PSK"};
    }
  } else if (cfg.sta_ssid[0] != '\0' && !isValidStaPassword(cfg.sta_password)) {
    return {ConfigError::kInvalidStaPassword,
            "Wi-Fi password must be empty (open), 8 to 63 printable ASCII characters, or a "
            "64-char hex PSK"};
  }
  return {ConfigError::kNone, ""};
}

ConfigValidationResult applyWifiConfigPatch(const WifiConfig& current, const WifiConfigPatch& patch,
                                            WifiConfig& out) {
  out = current;

  if (patch.has_mode) {
    out.mode = patch.mode;
  }

  if (patch.has_ap_ssid) {
    copyStringBounded(out.ap_ssid, sizeof(out.ap_ssid), patch.ap_ssid);
  }
  if (patch.clear_ap_password) {
    out.ap_password[0] = '\0';
  } else if (patch.has_ap_password && patch.ap_password[0] != '\0') {
    copyStringBounded(out.ap_password, sizeof(out.ap_password), patch.ap_password);
  }

  if (patch.has_sta_ssid) {
    copyStringBounded(out.sta_ssid, sizeof(out.sta_ssid), patch.sta_ssid);
  }
  if (patch.clear_sta_password) {
    out.sta_password[0] = '\0';
  } else if (patch.has_sta_password && patch.sta_password[0] != '\0') {
    copyStringBounded(out.sta_password, sizeof(out.sta_password), patch.sta_password);
  }

  if (patch.has_hostname) {
    char normalized[kMaxHostnameLen + 1] = {};
    if (!normalizeAndValidateHostname(patch.hostname, normalized, sizeof(normalized))) {
      return {ConfigError::kInvalidHostname,
              "Hostname must be 1 to 32 lowercase letters, digits, or hyphens (no leading/trailing "
              "hyphen)"};
    }
    copyStringBounded(out.hostname, sizeof(out.hostname), normalized);
  }

  return validateWifiConfig(out);
}

}  // namespace opendraft
