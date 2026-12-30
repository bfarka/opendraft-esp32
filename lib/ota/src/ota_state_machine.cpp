#include "opendraft/ota_state_machine.h"

#include <opendraft/semver.h>

#include <cstring>

namespace opendraft {
namespace {

void copyStr(char* dst, size_t dst_size, const char* src) {
  if (dst == nullptr || dst_size == 0) {
    return;
  }
  if (src == nullptr) {
    dst[0] = '\0';
    return;
  }
  const size_t len = std::strlen(src);
  const size_t n = len < (dst_size - 1) ? len : (dst_size - 1);
  if (n > 0) {
    std::memcpy(dst, src, n);
  }
  dst[n] = '\0';
}

bool timeReached(uint32_t now_ms, uint32_t target_ms) {
  return static_cast<int32_t>(now_ms - target_ms) >= 0;
}

}  // namespace

const char* otaStateName(OtaState state) {
  switch (state) {
    case OtaState::kIdle:
      return "IDLE";
    case OtaState::kChecking:
      return "CHECKING";
    case OtaState::kUpToDate:
      return "UP_TO_DATE";
    case OtaState::kUpdateAvailable:
      return "UPDATE_AVAILABLE";
    case OtaState::kDownloading:
      return "DOWNLOADING";
    case OtaState::kUploading:
      return "UPLOADING";
    case OtaState::kVerifying:
      return "VERIFYING";
    case OtaState::kRebooting:
      return "REBOOTING";
    case OtaState::kError:
      return "ERROR";
  }
  return "IDLE";
}

bool isOtaFlashingState(OtaState state) {
  return state == OtaState::kDownloading || state == OtaState::kUploading ||
         state == OtaState::kVerifying;
}

OtaStateMachine::OtaStateMachine(const OtaTimingConfig& timing) : timing_(timing) {}

void OtaStateMachine::begin(const char* current_version, const char* active_slot,
                            const OtaConfig& cfg, uint32_t /*now_ms*/) {
  state_ = OtaState::kIdle;
  config_ = cfg;
  manifest_ = OtaManifest{};
  copyStr(current_version_, sizeof(current_version_), current_version);
  copyStr(active_slot_, sizeof(active_slot_), active_slot);
  last_error_[0] = '\0';
  update_available_ = false;
  checked_once_ = false;
  session_check_scheduled_ = false;
  prev_sta_connected_ = false;
  check_due_ = false;
  next_check_at_ms_ = 0;
  last_check_at_ms_ = 0;
  reboot_pending_ = false;
  reboot_triggered_ = false;
  reboot_at_ms_ = 0;
  bytes_written_ = 0;
  total_bytes_ = 0;
}

bool OtaStateMachine::isBusy() const {
  return state_ == OtaState::kChecking || state_ == OtaState::kDownloading ||
         state_ == OtaState::kUploading || state_ == OtaState::kVerifying ||
         state_ == OtaState::kRebooting;
}

bool OtaStateMachine::isBannerVisible() const {
  if (!update_available_ || manifest_.version[0] == '\0') {
    return false;
  }
  if (state_ == OtaState::kDownloading || state_ == OtaState::kUploading ||
      state_ == OtaState::kVerifying || state_ == OtaState::kRebooting) {
    return false;
  }
  if (config_.skipped_version[0] != '\0' &&
      std::strcmp(config_.skipped_version, manifest_.version) == 0) {
    return false;
  }
  return true;
}

uint8_t OtaStateMachine::computeProgressPercent() const {
  if (state_ == OtaState::kVerifying || state_ == OtaState::kRebooting) {
    return 100U;
  }
  if (total_bytes_ == 0) {
    return 0U;
  }
  const uint64_t pct = (static_cast<uint64_t>(bytes_written_) * 100ULL) / total_bytes_;
  return static_cast<uint8_t>(pct > 100ULL ? 100ULL : pct);
}

void OtaStateMachine::setError(const char* error) {
  copyStr(last_error_, sizeof(last_error_), error != nullptr ? error : "OTA error");
}

OtaActions OtaStateMachine::tick(uint32_t now_ms, bool sta_connected, bool /*fan_running*/) {
  OtaActions actions{};

  if (reboot_pending_ && !reboot_triggered_ && timeReached(now_ms, reboot_at_ms_)) {
    reboot_triggered_ = true;
    actions.reboot_device = true;
    return actions;
  }

  if (sta_connected && !prev_sta_connected_) {
    if (config_.auto_check && !checked_once_ && !check_due_ && !session_check_scheduled_ &&
        !isBusy()) {
      check_due_ = true;
      session_check_scheduled_ = true;
      next_check_at_ms_ = now_ms + timing_.initial_check_delay_ms;
    }
  }
  prev_sta_connected_ = sta_connected;

  if (sta_connected && config_.auto_check && check_due_ && !isBusy() &&
      timeReached(now_ms, next_check_at_ms_)) {
    check_due_ = false;
    state_ = OtaState::kChecking;
    last_error_[0] = '\0';
    actions.start_manifest_check = true;
  }

  return actions;
}

OtaActions OtaStateMachine::requestManualCheck(uint32_t /*now_ms*/, bool sta_connected,
                                               bool* accepted, const char** error_out) {
  OtaActions actions{};
  if (!sta_connected) {
    if (accepted != nullptr) {
      *accepted = false;
    }
    if (error_out != nullptr) {
      *error_out = "Connect to Wi-Fi (STA mode) to check for updates";
    }
    return actions;
  }
  if (isBusy()) {
    if (accepted != nullptr) {
      *accepted = false;
    }
    if (error_out != nullptr) {
      *error_out = "OTA operation already in progress";
    }
    return actions;
  }

  check_due_ = false;
  state_ = OtaState::kChecking;
  last_error_[0] = '\0';
  actions.start_manifest_check = true;
  if (accepted != nullptr) {
    *accepted = true;
  }
  if (error_out != nullptr) {
    *error_out = "";
  }
  return actions;
}

OtaActions OtaStateMachine::requestGithubInstall(uint32_t /*now_ms*/, bool sta_connected,
                                                 bool fan_running, bool* accepted,
                                                 const char** error_out) {
  OtaActions actions{};
  auto reject = [accepted, error_out](const char* msg) {
    if (accepted != nullptr) {
      *accepted = false;
    }
    if (error_out != nullptr) {
      *error_out = msg;
    }
    return OtaActions{};
  };

  if (isBusy()) {
    return reject("OTA operation already in progress");
  }
  if (fan_running) {
    return reject("Stop the fan before installing firmware");
  }
  if (!sta_connected) {
    return reject("Connect to Wi-Fi (STA mode) to download updates");
  }
  if (!update_available_ || manifest_.version[0] == '\0') {
    return reject("No update available to install");
  }

  state_ = OtaState::kDownloading;
  last_error_[0] = '\0';
  bytes_written_ = 0;
  total_bytes_ = manifest_.firmware_size;
  actions.start_github_download = true;
  if (accepted != nullptr) {
    *accepted = true;
  }
  if (error_out != nullptr) {
    *error_out = "";
  }
  return actions;
}

bool OtaStateMachine::requestManualUploadStart(uint32_t total_bytes, bool fan_running,
                                               const char** error_out) {
  auto reject = [error_out](const char* msg) {
    if (error_out != nullptr) {
      *error_out = msg;
    }
    return false;
  };

  if (isBusy()) {
    return reject("OTA operation already in progress");
  }
  if (fan_running) {
    return reject("Stop the fan before uploading firmware");
  }
  if (total_bytes == 0 || total_bytes > kMaxOtaPartitionBytes) {
    return reject("Firmware file size is invalid or exceeds 1984 KB OTA slot");
  }

  state_ = OtaState::kUploading;
  last_error_[0] = '\0';
  bytes_written_ = 0;
  total_bytes_ = total_bytes;
  if (error_out != nullptr) {
    *error_out = "";
  }
  return true;
}

void OtaStateMachine::onManifestCheckSucceeded(const OtaManifest& next_manifest, uint32_t now_ms) {
  checked_once_ = true;
  last_check_at_ms_ = now_ms;
  manifest_ = next_manifest;
  last_error_[0] = '\0';

  if (isNewerVersion(current_version_, next_manifest.version)) {
    update_available_ = true;
    state_ = OtaState::kUpdateAvailable;
  } else {
    update_available_ = false;
    state_ = OtaState::kUpToDate;
  }

  if (config_.auto_check) {
    check_due_ = true;
    next_check_at_ms_ = now_ms + timing_.check_interval_ms;
  }
}

void OtaStateMachine::onManifestCheckFailed(const char* error, uint32_t now_ms) {
  last_check_at_ms_ = now_ms;
  setError(error != nullptr && error[0] != '\0' ? error : "Failed to check for updates");
  state_ = OtaState::kError;

  if (config_.auto_check) {
    check_due_ = true;
    next_check_at_ms_ = now_ms + timing_.error_retry_delay_ms;
  }
}

void OtaStateMachine::onTransferProgress(uint32_t bytes_written, uint32_t total_bytes) {
  bytes_written_ = bytes_written;
  if (total_bytes > 0) {
    total_bytes_ = total_bytes;
  }
}

void OtaStateMachine::onTransferVerifying() {
  state_ = OtaState::kVerifying;
  if (total_bytes_ > 0) {
    bytes_written_ = total_bytes_;
  }
}

void OtaStateMachine::onTransferSucceeded(uint32_t now_ms) {
  state_ = OtaState::kRebooting;
  last_error_[0] = '\0';
  if (total_bytes_ > 0) {
    bytes_written_ = total_bytes_;
  }
  reboot_pending_ = true;
  reboot_triggered_ = false;
  reboot_at_ms_ = now_ms + timing_.reboot_delay_ms;
}

void OtaStateMachine::onTransferFailed(const char* error, uint32_t /*now_ms*/) {
  setError(error != nullptr && error[0] != '\0' ? error : "Firmware update failed");
  bytes_written_ = 0;
  total_bytes_ = 0;
  state_ = OtaState::kError;
}

OtaActions OtaStateMachine::skipAvailableVersion() {
  OtaActions actions{};
  if (manifest_.version[0] != '\0' &&
      std::strcmp(config_.skipped_version, manifest_.version) != 0) {
    copyStr(config_.skipped_version, sizeof(config_.skipped_version), manifest_.version);
    actions.persist_config = true;
  }
  return actions;
}

OtaActions OtaStateMachine::setAutoCheck(bool enabled, uint32_t now_ms, bool sta_connected) {
  OtaActions actions{};
  if (config_.auto_check == enabled) {
    return actions;
  }
  config_.auto_check = enabled;
  actions.persist_config = true;

  if (enabled) {
    if (sta_connected && !isBusy()) {
      check_due_ = true;
      if (!checked_once_ && !session_check_scheduled_) {
        session_check_scheduled_ = true;
        next_check_at_ms_ = now_ms + timing_.initial_check_delay_ms;
      } else {
        next_check_at_ms_ = now_ms + timing_.check_interval_ms;
      }
    }
  } else {
    check_due_ = false;
  }
  return actions;
}

OtaSummaryView OtaStateMachine::summaryView() const {
  OtaSummaryView view{};
  view.state = state_;
  view.update_available = update_available_;
  view.banner_visible = isBannerVisible();
  copyStr(view.latest_version, sizeof(view.latest_version), manifest_.version);
  view.progress_percent = computeProgressPercent();
  return view;
}

OtaStatusView OtaStateMachine::statusView(uint32_t now_ms, bool sta_connected,
                                          bool fan_running) const {
  OtaStatusView view{};
  view.state = state_;
  copyStr(view.current_version, sizeof(view.current_version), current_version_);
  copyStr(view.active_slot, sizeof(view.active_slot), active_slot_);
  view.auto_check = config_.auto_check;
  copyStr(view.skipped_version, sizeof(view.skipped_version), config_.skipped_version);
  view.update_available = update_available_;
  view.banner_visible = isBannerVisible();
  view.fan_running = fan_running;
  view.can_install = update_available_ && sta_connected && !fan_running && !isBusy();
  copyStr(view.latest_version, sizeof(view.latest_version), manifest_.version);
  copyStr(view.release_notes, sizeof(view.release_notes), manifest_.notes);
  copyStr(view.release_url, sizeof(view.release_url), manifest_.release_url);
  view.firmware_size = manifest_.firmware_size;
  view.bytes_written = bytes_written_;
  view.total_bytes = total_bytes_;
  view.progress_percent = computeProgressPercent();
  copyStr(view.last_error, sizeof(view.last_error), last_error_);
  view.checked_once = checked_once_;
  view.last_check_age_ms = checked_once_ ? (now_ms - last_check_at_ms_) : 0U;
  return view;
}

}  // namespace opendraft
