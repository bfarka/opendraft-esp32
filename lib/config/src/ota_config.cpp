#include "opendraft/ota_config.h"

#include <cstring>

namespace opendraft {

OtaConfig defaultOtaConfig() {
  OtaConfig cfg{};
  cfg.auto_check = true;
  cfg.skipped_version[0] = '\0';
  return cfg;
}

bool isValidVersionString(const char* ver) {
  if (ver == nullptr) {
    return false;
  }
  const size_t len = std::strlen(ver);
  if (len == 0 || len > kMaxVersionStrLen) {
    return false;
  }
  for (size_t i = 0; i < len; ++i) {
    const char c = ver[i];
    const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    c == '.' || c == '-' || c == '+';
    if (!ok) {
      return false;
    }
  }
  return true;
}

}  // namespace opendraft
