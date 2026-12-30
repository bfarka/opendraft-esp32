#pragma once

#include <opendraft/ota_config.h>

namespace opendraft {

class NvsOtaConfigStore : public OtaConfigStore {
 public:
  static constexpr const char* kNamespace = "od_ota";

  bool load(OtaConfig& out) override;
  bool save(const OtaConfig& cfg) override;
};

}  // namespace opendraft
