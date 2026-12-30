#pragma once

#include <opendraft/ota_config.h>
#include <opendraft/ota_manifest.h>

#include <cstdint>

namespace opendraft {

enum class OtaState : uint8_t {
  kIdle = 0,
  kChecking,
  kUpToDate,
  kUpdateAvailable,
  kDownloading,
  kUploading,
  kVerifying,
  kRebooting,
  kError,
};

const char* otaStateName(OtaState state);

bool isOtaFlashingState(OtaState state);

struct OtaTimingConfig {
  uint32_t initial_check_delay_ms = 20000U;
  uint32_t check_interval_ms = 6UL * 3600UL * 1000UL;
  uint32_t error_retry_delay_ms = 15UL * 60UL * 1000UL;
  uint32_t reboot_delay_ms = 1500U;
};

struct OtaActions {
  bool start_manifest_check = false;
  bool start_github_download = false;
  bool persist_config = false;
  bool reboot_device = false;
};

struct OtaSummaryView {
  OtaState state = OtaState::kIdle;
  bool update_available = false;
  bool banner_visible = false;
  char latest_version[kMaxVersionStrLen + 1] = {};
  uint8_t progress_percent = 0;
};

struct OtaStatusView {
  OtaState state = OtaState::kIdle;
  char current_version[kMaxVersionStrLen + 1] = {};
  char active_slot[16] = {};
  bool auto_check = true;
  char skipped_version[kMaxVersionStrLen + 1] = {};
  bool update_available = false;
  bool banner_visible = false;
  bool can_install = false;
  bool fan_running = false;
  char latest_version[kMaxVersionStrLen + 1] = {};
  char release_notes[208] = {};
  char release_url[160] = {};
  uint32_t firmware_size = 0;
  uint32_t bytes_written = 0;
  uint32_t total_bytes = 0;
  uint8_t progress_percent = 0;
  char last_error[96] = {};
  bool checked_once = false;
  uint32_t last_check_age_ms = 0;
};

class OtaStateMachine {
 public:
  explicit OtaStateMachine(const OtaTimingConfig& timing = OtaTimingConfig{});

  void begin(const char* current_version, const char* active_slot, const OtaConfig& cfg,
             uint32_t now_ms);

  OtaActions tick(uint32_t now_ms, bool sta_connected, bool fan_running);

  OtaActions requestManualCheck(uint32_t now_ms, bool sta_connected, bool* accepted,
                                const char** error_out);

  OtaActions requestGithubInstall(uint32_t now_ms, bool sta_connected, bool fan_running,
                                  bool* accepted, const char** error_out);

  bool requestManualUploadStart(uint32_t total_bytes, bool fan_running, const char** error_out);

  void onManifestCheckSucceeded(const OtaManifest& next_manifest, uint32_t now_ms);
  void onManifestCheckFailed(const char* error, uint32_t now_ms);

  void onTransferProgress(uint32_t bytes_written, uint32_t total_bytes);
  void onTransferVerifying();
  void onTransferSucceeded(uint32_t now_ms);
  void onTransferFailed(const char* error, uint32_t now_ms);

  OtaActions skipAvailableVersion();
  OtaActions setAutoCheck(bool enabled, uint32_t now_ms, bool sta_connected);

  OtaState state() const { return state_; }
  const OtaConfig& config() const { return config_; }
  const OtaManifest& manifest() const { return manifest_; }
  bool updateAvailable() const { return update_available_; }
  bool isBannerVisible() const;

  OtaSummaryView summaryView() const;
  OtaStatusView statusView(uint32_t now_ms, bool sta_connected, bool fan_running) const;

 private:
  bool isBusy() const;
  uint8_t computeProgressPercent() const;
  void setError(const char* error);

  OtaTimingConfig timing_;
  OtaState state_ = OtaState::kIdle;
  OtaConfig config_ = defaultOtaConfig();
  OtaManifest manifest_{};

  char current_version_[kMaxVersionStrLen + 1] = {};
  char active_slot_[16] = {};
  char last_error_[96] = {};

  bool update_available_ = false;
  bool checked_once_ = false;
  bool session_check_scheduled_ = false;
  bool prev_sta_connected_ = false;
  bool check_due_ = false;
  uint32_t next_check_at_ms_ = 0;
  uint32_t last_check_at_ms_ = 0;

  bool reboot_pending_ = false;
  bool reboot_triggered_ = false;
  uint32_t reboot_at_ms_ = 0;

  uint32_t bytes_written_ = 0;
  uint32_t total_bytes_ = 0;
};

}  // namespace opendraft
