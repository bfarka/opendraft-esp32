#pragma once

#include <cstddef>

namespace opendraft {

inline constexpr size_t kMaxVersionStrLen = 32;

struct OtaConfig {
  bool auto_check = true;
  char skipped_version[kMaxVersionStrLen + 1] = {};
};

OtaConfig defaultOtaConfig();

bool isValidVersionString(const char* ver);

class OtaConfigStore {
 public:
  virtual ~OtaConfigStore() = default;
  virtual bool load(OtaConfig& out) = 0;
  virtual bool save(const OtaConfig& cfg) = 0;
};

}  // namespace opendraft
