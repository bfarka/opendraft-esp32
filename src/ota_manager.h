#pragma once

#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <opendraft/ota_config.h>
#include <opendraft/ota_manifest.h>
#include <opendraft/ota_state_machine.h>

#include <cstddef>
#include <cstdint>

#include "nvs_ota_config_store.h"

namespace opendraft {

struct OtaActionResult {
  bool accepted = false;
  bool not_modified = false;
  const char* message = "";
};

class OtaManager {
 public:
  OtaManager() = default;

  void begin(const char* current_version, uint32_t now_ms);
  static void confirmRunningAppIfHealthy();
  void tick(uint32_t now_ms, bool sta_connected, bool fan_running);

  // Thread-safe methods callable from esp_http_server (httpd task).
  OtaSummaryView getSummarySnapshot() const;
  OtaStatusView getStatusSnapshot(uint32_t now_ms, bool sta_connected, bool fan_running) const;
  bool isFlashing() const;

  OtaActionResult requestManualCheck(uint32_t now_ms, bool sta_connected);
  OtaActionResult requestGithubInstall(uint32_t now_ms, bool sta_connected, bool fan_running);
  OtaActionResult skipAvailableVersion();
  OtaActionResult setAutoCheck(bool enabled, uint32_t now_ms, bool sta_connected);

  // Streaming manual .bin upload (called sequentially from httpd POST /api/ota/upload).
  bool beginManualUpload(uint32_t total_bytes, bool fan_running, const char** error_out);
  bool writeManualUploadChunk(const uint8_t* data, size_t len, const char** error_out);
  bool finishManualUpload(uint32_t now_ms, const char** error_out);
  void abortManualUpload(const char* reason, uint32_t now_ms);

 private:
  enum class WorkerMode : uint8_t {
    kNone = 0,
    kCheckManifest,
    kDownloadFirmware,
  };

  void applyActions(const OtaActions& actions);
  bool spawnWorker(WorkerMode mode);
  static void workerTaskEntry(void* arg);
  void runManifestCheckWorker();
  void runGithubDownloadWorker();

  mutable SemaphoreHandle_t mutex_ = nullptr;
  NvsOtaConfigStore store_;
  OtaStateMachine sm_;
  WorkerMode worker_mode_ = WorkerMode::kNone;
  bool worker_running_ = false;
  bool last_sta_connected_ = false;
  bool last_fan_running_ = false;

  // Manual streaming upload state (owned by httpd upload handler while state == kUploading).
  esp_ota_handle_t upload_ota_handle_ = 0;
  const esp_partition_t* upload_partition_ = nullptr;
  bool upload_active_ = false;
  bool upload_header_checked_ = false;
  uint8_t upload_header_buf_[24] = {};
  size_t upload_header_len_ = 0;
  uint32_t upload_bytes_written_ = 0;
  uint32_t upload_total_bytes_ = 0;
};

}  // namespace opendraft
