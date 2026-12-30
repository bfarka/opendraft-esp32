#include "opendraft/status_led.h"

namespace opendraft {

RgbColor computeWifiLedColor(WifiRuntimeState state, bool reset_holding, uint32_t now_ms,
                             bool ota_flashing) {
  if (reset_holding) {
    const bool phase = ((now_ms / 100U) % 2U) == 0U;
    return phase ? RgbColor{32, 0, 0} : RgbColor{24, 24, 24};
  }

  if (ota_flashing) {
    const uint32_t pos = now_ms % 1200U;
    const uint32_t tri = pos < 600U ? pos : (1200U - pos);  // 0..600
    const auto r = static_cast<uint8_t>((24U * (600U - tri)) / 600U);
    const auto g = static_cast<uint8_t>((26U * tri) / 600U);
    return RgbColor{r, g, 32};
  }

  switch (state) {
    case WifiRuntimeState::kApStandalone:
      return RgbColor{0, 10, 28};

    case WifiRuntimeState::kApFallback: {
      const bool blue_phase = ((now_ms / 800U) % 2U) == 0U;
      return blue_phase ? RgbColor{0, 10, 28} : RgbColor{28, 14, 0};
    }

    case WifiRuntimeState::kStaConnecting:
    case WifiRuntimeState::kStaTesting:
    case WifiRuntimeState::kTransitionToSta:
    case WifiRuntimeState::kSwitchingToAp: {
      const uint32_t pos = now_ms % 1000U;
      const uint32_t tri = pos < 500U ? pos : (1000U - pos);  // 0..500
      const auto r = static_cast<uint8_t>(6U + (tri * 22U) / 500U);
      const auto g = static_cast<uint8_t>(3U + (tri * 13U) / 500U);
      return RgbColor{r, g, 0};
    }

    case WifiRuntimeState::kStaConnected:
      return RgbColor{0, 24, 6};
  }

  return RgbColor{0, 0, 0};
}

}  // namespace opendraft
