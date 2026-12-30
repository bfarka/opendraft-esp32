#pragma once

#include <opendraft/wifi_state_machine.h>

#include <cstdint>

namespace opendraft {

struct RgbColor {
  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;

  bool operator==(const RgbColor& other) const {
    return r == other.r && g == other.g && b == other.b;
  }
  bool operator!=(const RgbColor& other) const { return !(*this == other); }
};

RgbColor computeWifiLedColor(WifiRuntimeState state, bool reset_holding, uint32_t now_ms,
                             bool ota_flashing = false);

}  // namespace opendraft
