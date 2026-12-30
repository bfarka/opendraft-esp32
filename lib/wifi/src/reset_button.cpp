#include "opendraft/reset_button.h"

namespace opendraft {

ResetButtonMonitor::ResetButtonMonitor(uint32_t hold_duration_ms, uint32_t debounce_ms)
    : hold_duration_ms_(hold_duration_ms), debounce_ms_(debounce_ms) {}

void ResetButtonMonitor::begin(bool pressed_at_boot, uint32_t now_ms) {
  raw_pressed_ = pressed_at_boot;
  stable_pressed_ = pressed_at_boot;
  locked_out_ = pressed_at_boot;
  triggered_ = false;
  last_raw_change_ms_ = now_ms;
  press_started_ms_ = now_ms;
}

bool ResetButtonMonitor::update(bool pressed, uint32_t now_ms) {
  if (pressed != raw_pressed_) {
    raw_pressed_ = pressed;
    last_raw_change_ms_ = now_ms;
  }

  if (raw_pressed_ != stable_pressed_ && (now_ms - last_raw_change_ms_) >= debounce_ms_) {
    stable_pressed_ = raw_pressed_;
    if (stable_pressed_) {
      press_started_ms_ = now_ms;
      triggered_ = false;
    } else {
      locked_out_ = false;
      triggered_ = false;
    }
  }

  if (stable_pressed_ && !locked_out_ && !triggered_ &&
      (now_ms - press_started_ms_) >= hold_duration_ms_) {
    triggered_ = true;
    return true;
  }

  return false;
}

uint8_t ResetButtonMonitor::holdProgressPercent(uint32_t now_ms) const {
  if (!isHolding() || hold_duration_ms_ == 0) {
    return 0;
  }
  const uint32_t elapsed = now_ms - press_started_ms_;
  if (elapsed >= hold_duration_ms_) {
    return 100;
  }
  return static_cast<uint8_t>((elapsed * 100U) / hold_duration_ms_);
}

}  // namespace opendraft
