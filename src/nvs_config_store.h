#pragma once

#include <opendraft/wifi_config.h>

namespace opendraft {

class NvsWifiConfigStore : public WifiConfigStore {
 public:
  static constexpr const char* kNamespace = "od_wifi";

  bool load(WifiConfig& out) override;
  bool save(const WifiConfig& cfg) override;
  bool reset() override;
};

}  // namespace opendraft
