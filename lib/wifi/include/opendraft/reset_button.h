#pragma once

#include <cstdint>

namespace opendraft {

class ResetButtonMonitor {
 public:
  static constexpr uint32_t kDefaultDebounceMs = 50;
  static constexpr uint32_t kDefaultHoldDurationMs = 5000;

  explicit ResetButtonMonitor(uint32_t hold_duration_ms = kDefaultHoldDurationMs,
                              uint32_t debounce_ms = kDefaultDebounceMs);

  void begin(bool pressed_at_boot, uint32_t now_ms);
  bool update(bool pressed, uint32_t now_ms);

  bool isHolding() const { return stable_pressed_ && !locked_out_ && !triggered_; }
  uint8_t holdProgressPercent(uint32_t now_ms) const;

 private:
  uint32_t hold_duration_ms_;
  uint32_t debounce_ms_;
  bool raw_pressed_ = false;
  bool stable_pressed_ = false;
  bool locked_out_ = false;
  bool triggered_ = false;
  uint32_t last_raw_change_ms_ = 0;
  uint32_t press_started_ms_ = 0;
};

}  // namespace opendraft
