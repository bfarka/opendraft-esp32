#include "ota_manager.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#include <Arduino.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_system.h>
#include <psa/crypto.h>
#pragma GCC diagnostic pop

#include <cctype>
#include <cstdio>
#include <cstring>

namespace opendraft {
namespace {

constexpr uint32_t kWorkerStackBytes = 10240;
constexpr UBaseType_t kWorkerPriority = 3;
constexpr int kHttpTimeoutMs = 15000;
constexpr int kHttpRxBufSize = 2048;
constexpr int kHttpTxBufSize = 2048;
constexpr size_t kMaxManifestBytes = 2048;
constexpr size_t kMaxRedirects = 5;
constexpr size_t kMaxUrlBufLen = 1536;
constexpr size_t kDownloadChunkSize = 4096;
constexpr uint32_t kProgressUpdateStepBytes = 32768U;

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

bool equalsIgnoreCase(const char* a, const char* b) {
  if (a == nullptr || b == nullptr) {
    return false;
  }
  while (*a != '\0' && *b != '\0') {
    if (std::tolower(static_cast<unsigned char>(*a)) !=
        std::tolower(static_cast<unsigned char>(*b))) {
      return false;
    }
    ++a;
    ++b;
  }
  return *a == '\0' && *b == '\0';
}

void bytesToLowerHex(const uint8_t* in, size_t len, char* out) {
  static constexpr char kHex[] = "0123456789abcdef";
  for (size_t i = 0; i < len; ++i) {
    out[i * 2] = kHex[(in[i] >> 4) & 0x0F];
    out[i * 2 + 1] = kHex[in[i] & 0x0F];
  }
  out[len * 2] = '\0';
}

struct RedirectCaptureCtx {
  char location[kMaxUrlBufLen] = {};
  bool truncated = false;
};

// Exclusive to the single-instance ota_worker task (guarded by worker_running_).
RedirectCaptureCtx s_redirect_cap{};
char s_current_url[kMaxUrlBufLen] = {};
char s_resolved_url[kMaxUrlBufLen] = {};
char s_manifest_body[kMaxManifestBytes + 1] = {};
uint8_t s_download_chunk[kDownloadChunkSize] = {};

esp_err_t onHttpEvent(esp_http_client_event_t* evt) {
  if (evt == nullptr || evt->user_data == nullptr) {
    return ESP_OK;
  }
  if (evt->event_id == HTTP_EVENT_ON_HEADER && evt->header_key != nullptr &&
      evt->header_value != nullptr && equalsIgnoreCase(evt->header_key, "Location")) {
    auto* cap = static_cast<RedirectCaptureCtx*>(evt->user_data);
    const size_t val_len = std::strlen(evt->header_value);
    if (val_len >= sizeof(cap->location)) {
      cap->truncated = true;
      cap->location[0] = '\0';
    } else {
      std::memcpy(cap->location, evt->header_value, val_len + 1);
    }
  }
  return ESP_OK;
}

bool isRedirectStatus(int status) {
  return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

bool openAllowedHttpsStream(const char* initial_url, esp_http_client_handle_t& client_out,
                            int& status_out, const char** error_out) {
  client_out = nullptr;
  status_out = 0;
  std::memset(s_current_url, 0, sizeof(s_current_url));
  copyStr(s_current_url, sizeof(s_current_url), initial_url);

  for (size_t hop = 0; hop <= kMaxRedirects; ++hop) {
    if (!isAllowedOtaRedirectUrl(s_current_url)) {
      *error_out = "Blocked redirect to untrusted host";
      return false;
    }

    s_redirect_cap = RedirectCaptureCtx{};
    esp_http_client_config_t cfg{};
    cfg.url = s_current_url;
    cfg.method = HTTP_METHOD_GET;
    cfg.timeout_ms = kHttpTimeoutMs;
    cfg.buffer_size = kHttpRxBufSize;
    cfg.buffer_size_tx = kHttpTxBufSize;
    cfg.disable_auto_redirect = true;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.event_handler = onHttpEvent;
    cfg.user_data = &s_redirect_cap;

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (client == nullptr) {
      *error_out = "Failed to initialize HTTPS client";
      return false;
    }

    esp_http_client_set_header(client, "User-Agent", "opendraft-esp32-ota");
    esp_http_client_set_header(client, "Accept-Encoding", "identity");

    const esp_err_t open_err = esp_http_client_open(client, 0);
    if (open_err != ESP_OK) {
      esp_http_client_cleanup(client);
      *error_out = "HTTPS connection failed";
      return false;
    }

    const int64_t hdr_res = esp_http_client_fetch_headers(client);
    if (hdr_res < 0) {
      esp_http_client_close(client);
      esp_http_client_cleanup(client);
      *error_out = "Failed to read HTTPS response headers";
      return false;
    }

    const int status = esp_http_client_get_status_code(client);
    if (isRedirectStatus(status)) {
      esp_http_client_close(client);
      esp_http_client_cleanup(client);
      if (hop == kMaxRedirects) {
        *error_out = "Too many HTTPS redirects";
        return false;
      }
      if (s_redirect_cap.truncated || s_redirect_cap.location[0] == '\0') {
        *error_out = "Invalid or truncated redirect URL";
        return false;
      }
      if (s_redirect_cap.location[0] == '/') {
        std::memset(s_resolved_url, 0, sizeof(s_resolved_url));
        const int n = std::snprintf(s_resolved_url, sizeof(s_resolved_url), "https://github.com%s",
                                    s_redirect_cap.location);
        if (n <= 0 || static_cast<size_t>(n) >= sizeof(s_resolved_url)) {
          *error_out = "Redirect URL too long";
          return false;
        }
        copyStr(s_current_url, sizeof(s_current_url), s_resolved_url);
      } else {
        copyStr(s_current_url, sizeof(s_current_url), s_redirect_cap.location);
      }
      continue;
    }

    if (status != 200) {
      esp_http_client_close(client);
      esp_http_client_cleanup(client);
      *error_out = status == 404 ? "Release asset not found (404)" : "Unexpected HTTP status";
      return false;
    }

    client_out = client;
    status_out = status;
    return true;
  }

  *error_out = "Too many HTTPS redirects";
  return false;
}

}  // namespace

void OtaManager::begin(const char* current_version, uint32_t now_ms) {
  mutex_ = xSemaphoreCreateMutex();
  OtaConfig cfg = defaultOtaConfig();
  store_.load(cfg);

  const esp_partition_t* running = esp_ota_get_running_partition();
  const char* slot = running != nullptr ? running->label : "unknown";
  sm_.begin(current_version, slot, cfg, now_ms);
  Serial.printf("[ota] initialized version=%s slot=%s auto_check=%s\n", current_version, slot,
                cfg.auto_check ? "on" : "off");
}

void OtaManager::confirmRunningAppIfHealthy() {
  const esp_partition_t* running = esp_ota_get_running_partition();
  if (running == nullptr) {
    return;
  }
  esp_ota_img_states_t img_state = ESP_OTA_IMG_UNDEFINED;
  const esp_err_t st_err = esp_ota_get_state_partition(running, &img_state);
  if (st_err == ESP_OK && img_state == ESP_OTA_IMG_PENDING_VERIFY) {
    const esp_err_t mark_err = esp_ota_mark_app_valid_cancel_rollback();
    if (mark_err == ESP_OK) {
      Serial.printf("[ota] marked partition %s valid (rollback cancelled)\n", running->label);
    } else {
      Serial.printf("[ota] failed to mark partition %s valid (err=%d)\n", running->label,
                    static_cast<int>(mark_err));
    }
  }
}

void OtaManager::tick(uint32_t now_ms, bool sta_connected, bool fan_running) {
  OtaActions actions{};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  last_sta_connected_ = sta_connected;
  last_fan_running_ = fan_running;
  actions = sm_.tick(now_ms, sta_connected, fan_running);
  xSemaphoreGive(mutex_);

  applyActions(actions);
}

void OtaManager::applyActions(const OtaActions& actions) {
  if (actions.persist_config) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    const OtaConfig cfg = sm_.config();
    xSemaphoreGive(mutex_);
    store_.save(cfg);
  }

  if (actions.start_manifest_check) {
    if (!spawnWorker(WorkerMode::kCheckManifest)) {
      xSemaphoreTake(mutex_, portMAX_DELAY);
      sm_.onManifestCheckFailed("Out of memory starting OTA check task", millis());
      xSemaphoreGive(mutex_);
    }
  } else if (actions.start_github_download) {
    if (!spawnWorker(WorkerMode::kDownloadFirmware)) {
      xSemaphoreTake(mutex_, portMAX_DELAY);
      sm_.onTransferFailed("Out of memory starting OTA download task", millis());
      xSemaphoreGive(mutex_);
    }
  }

  if (actions.reboot_device) {
    Serial.println("[ota] rebooting into newly flashed firmware slot");
    Serial.flush();
    esp_restart();
  }
}

bool OtaManager::spawnWorker(WorkerMode mode) {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  if (worker_running_) {
    xSemaphoreGive(mutex_);
    return false;
  }
  worker_mode_ = mode;
  worker_running_ = true;
  xSemaphoreGive(mutex_);

  const BaseType_t ok =
      xTaskCreate(workerTaskEntry, "ota_worker", kWorkerStackBytes, this, kWorkerPriority, nullptr);
  if (ok != pdPASS) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    worker_running_ = false;
    worker_mode_ = WorkerMode::kNone;
    xSemaphoreGive(mutex_);
    return false;
  }
  return true;
}

void OtaManager::workerTaskEntry(void* arg) {
  auto* self = static_cast<OtaManager*>(arg);
  xSemaphoreTake(self->mutex_, portMAX_DELAY);
  const WorkerMode mode = self->worker_mode_;
  xSemaphoreGive(self->mutex_);

  if (mode == WorkerMode::kCheckManifest) {
    self->runManifestCheckWorker();
  } else if (mode == WorkerMode::kDownloadFirmware) {
    self->runGithubDownloadWorker();
  }

  xSemaphoreTake(self->mutex_, portMAX_DELAY);
  self->worker_running_ = false;
  self->worker_mode_ = WorkerMode::kNone;
  xSemaphoreGive(self->mutex_);
  vTaskDelete(nullptr);
}

void OtaManager::runManifestCheckWorker() {
  esp_http_client_handle_t client = nullptr;
  int status = 0;
  const char* err = "Manifest check failed";

  if (!openAllowedHttpsStream(kOtaManifestUrl, client, status, &err)) {
    Serial.printf("[ota] check failed: %s\n", err);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onManifestCheckFailed(err, millis());
    xSemaphoreGive(mutex_);
    return;
  }

  std::memset(s_manifest_body, 0, sizeof(s_manifest_body));
  size_t total = 0;
  bool overflow = false;
  while (true) {
    const int remaining = static_cast<int>(kMaxManifestBytes - total);
    const int n =
        esp_http_client_read(client, s_manifest_body + total, remaining > 0 ? remaining : 1);
    if (n < 0) {
      err = "Network error reading manifest";
      esp_http_client_close(client);
      esp_http_client_cleanup(client);
      xSemaphoreTake(mutex_, portMAX_DELAY);
      sm_.onManifestCheckFailed(err, millis());
      xSemaphoreGive(mutex_);
      return;
    }
    if (n == 0) {
      break;
    }
    if (remaining == 0) {
      overflow = true;
      break;
    }
    total += static_cast<size_t>(n);
  }
  s_manifest_body[total] = '\0';
  esp_http_client_close(client);
  esp_http_client_cleanup(client);

  if (overflow || total == 0) {
    err = overflow ? "Manifest exceeds 2048-byte limit" : "Empty manifest response";
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onManifestCheckFailed(err, millis());
    xSemaphoreGive(mutex_);
    return;
  }

  OtaManifest manifest{};
  if (!parseOtaManifestJson(s_manifest_body, total, manifest, &err)) {
    Serial.printf("[ota] invalid manifest: %s\n", err);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onManifestCheckFailed(err, millis());
    xSemaphoreGive(mutex_);
    return;
  }

  Serial.printf("[ota] manifest ok: latest=%s size=%lu\n", manifest.version,
                static_cast<unsigned long>(manifest.firmware_size));
  xSemaphoreTake(mutex_, portMAX_DELAY);
  sm_.onManifestCheckSucceeded(manifest, millis());
  xSemaphoreGive(mutex_);
}

void OtaManager::runGithubDownloadWorker() {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const OtaManifest manifest = sm_.manifest();
  xSemaphoreGive(mutex_);

  esp_http_client_handle_t client = nullptr;
  int status = 0;
  const char* err = "Firmware download failed";

  if (!openAllowedHttpsStream(manifest.firmware_url, client, status, &err)) {
    Serial.printf("[ota] download open failed: %s\n", err);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed(err, millis());
    xSemaphoreGive(mutex_);
    return;
  }

  const esp_partition_t* update_part = esp_ota_get_next_update_partition(nullptr);
  if (update_part == nullptr || manifest.firmware_size > update_part->size) {
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed("No compatible OTA partition available", millis());
    xSemaphoreGive(mutex_);
    return;
  }

  esp_ota_handle_t ota_handle = 0;
  const esp_err_t begin_err = esp_ota_begin(update_part, OTA_WITH_SEQUENTIAL_WRITES, &ota_handle);
  if (begin_err != ESP_OK) {
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed("Failed to begin OTA flash write", millis());
    xSemaphoreGive(mutex_);
    return;
  }

  if (psa_crypto_init() != PSA_SUCCESS) {
    esp_ota_abort(ota_handle);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed("Failed to initialize SHA-256 engine", millis());
    xSemaphoreGive(mutex_);
    return;
  }

  psa_hash_operation_t hash_op = PSA_HASH_OPERATION_INIT;
  if (psa_hash_setup(&hash_op, PSA_ALG_SHA_256) != PSA_SUCCESS) {
    esp_ota_abort(ota_handle);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed("Failed to start SHA-256 hash", millis());
    xSemaphoreGive(mutex_);
    return;
  }

  auto fail_cleanup = [&](const char* msg) {
    Serial.printf("[ota] github update failed: %s\n", msg);
    psa_hash_abort(&hash_op);
    esp_ota_abort(ota_handle);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed(msg, millis());
    xSemaphoreGive(mutex_);
  };

  std::memset(s_download_chunk, 0, sizeof(s_download_chunk));
  uint8_t header_buf[24] = {};
  size_t header_len = 0;
  bool header_checked = false;
  uint32_t written = 0;
  uint32_t last_reported = 0;

  while (true) {
    const int n = esp_http_client_read(client, reinterpret_cast<char*>(s_download_chunk),
                                       sizeof(s_download_chunk));
    if (n < 0) {
      fail_cleanup("Network error during firmware download");
      return;
    }
    if (n == 0) {
      break;
    }

    const auto ulen = static_cast<size_t>(n);
    if (written + ulen > manifest.firmware_size) {
      fail_cleanup("Downloaded firmware exceeds manifest size");
      return;
    }

    if (!header_checked) {
      const size_t need = sizeof(header_buf) - header_len;
      const size_t take = ulen < need ? ulen : need;
      std::memcpy(header_buf + header_len, s_download_chunk, take);
      header_len += take;
      if (header_len == sizeof(header_buf)) {
        const char* hdr_err = nullptr;
        if (!validateEsp32C6ImageHeader(header_buf, header_len, &hdr_err)) {
          fail_cleanup(hdr_err);
          return;
        }
        header_checked = true;
      }
    }

    if (esp_ota_write(ota_handle, s_download_chunk, ulen) != ESP_OK) {
      fail_cleanup("Flash write error during OTA update");
      return;
    }
    if (psa_hash_update(&hash_op, s_download_chunk, ulen) != PSA_SUCCESS) {
      fail_cleanup("SHA-256 update failed");
      return;
    }

    written += static_cast<uint32_t>(ulen);
    if (written - last_reported >= kProgressUpdateStepBytes || written == manifest.firmware_size) {
      last_reported = written;
      xSemaphoreTake(mutex_, portMAX_DELAY);
      sm_.onTransferProgress(written, manifest.firmware_size);
      xSemaphoreGive(mutex_);
    }
  }

  esp_http_client_close(client);
  esp_http_client_cleanup(client);

  if (!header_checked || written != manifest.firmware_size) {
    psa_hash_abort(&hash_op);
    esp_ota_abort(ota_handle);
    Serial.printf("[ota] size mismatch: got=%lu expected=%lu\n",
                  static_cast<unsigned long>(written),
                  static_cast<unsigned long>(manifest.firmware_size));
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed("Incomplete firmware download (size mismatch)", millis());
    xSemaphoreGive(mutex_);
    return;
  }

  xSemaphoreTake(mutex_, portMAX_DELAY);
  sm_.onTransferVerifying();
  xSemaphoreGive(mutex_);

  uint8_t digest[32] = {};
  size_t digest_len = 0;
  if (psa_hash_finish(&hash_op, digest, sizeof(digest), &digest_len) != PSA_SUCCESS ||
      digest_len != sizeof(digest)) {
    esp_ota_abort(ota_handle);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed("Failed to finalize SHA-256 digest", millis());
    xSemaphoreGive(mutex_);
    return;
  }

  char hex_digest[65] = {};
  bytesToLowerHex(digest, sizeof(digest), hex_digest);
  if (!equalsIgnoreCase(hex_digest, manifest.firmware_sha256)) {
    esp_ota_abort(ota_handle);
    Serial.printf("[ota] SHA-256 mismatch: got=%s expected=%s\n", hex_digest,
                  manifest.firmware_sha256);
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed("SHA-256 verification failed", millis());
    xSemaphoreGive(mutex_);
    return;
  }

  if (esp_ota_end(ota_handle) != ESP_OK) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed("Firmware image validation failed", millis());
    xSemaphoreGive(mutex_);
    return;
  }

  if (esp_ota_set_boot_partition(update_part) != ESP_OK) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed("Failed to select updated boot partition", millis());
    xSemaphoreGive(mutex_);
    return;
  }

  Serial.printf("[ota] update verified! next boot slot=%s version=%s\n", update_part->label,
                manifest.version);
  xSemaphoreTake(mutex_, portMAX_DELAY);
  sm_.onTransferSucceeded(millis());
  xSemaphoreGive(mutex_);
}

OtaSummaryView OtaManager::getSummarySnapshot() const {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const OtaSummaryView view = sm_.summaryView();
  xSemaphoreGive(mutex_);
  return view;
}

OtaStatusView OtaManager::getStatusSnapshot(uint32_t now_ms, bool sta_connected,
                                            bool fan_running) const {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const OtaStatusView view = sm_.statusView(now_ms, sta_connected, fan_running);
  xSemaphoreGive(mutex_);
  return view;
}

bool OtaManager::isFlashing() const {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool flashing = isOtaFlashingState(sm_.state());
  xSemaphoreGive(mutex_);
  return flashing;
}

OtaActionResult OtaManager::requestManualCheck(uint32_t now_ms, bool sta_connected) {
  OtaActionResult res{};
  OtaActions actions{};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  actions = sm_.requestManualCheck(now_ms, sta_connected, &res.accepted, &res.message);
  xSemaphoreGive(mutex_);
  if (res.accepted) {
    res.message = "Checking GitHub Releases for updates";
    applyActions(actions);
  }
  return res;
}

OtaActionResult OtaManager::requestGithubInstall(uint32_t now_ms, bool sta_connected,
                                                 bool fan_running) {
  OtaActionResult res{};
  OtaActions actions{};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  actions =
      sm_.requestGithubInstall(now_ms, sta_connected, fan_running, &res.accepted, &res.message);
  xSemaphoreGive(mutex_);
  if (res.accepted) {
    res.message = "Downloading and verifying firmware update";
    applyActions(actions);
  }
  return res;
}

OtaActionResult OtaManager::skipAvailableVersion() {
  OtaActions actions{};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  actions = sm_.skipAvailableVersion();
  xSemaphoreGive(mutex_);
  applyActions(actions);
  OtaActionResult res{};
  res.accepted = true;
  res.message = "Skipped available version";
  return res;
}

OtaActionResult OtaManager::setAutoCheck(bool enabled, uint32_t now_ms, bool sta_connected) {
  OtaActions actions{};
  xSemaphoreTake(mutex_, portMAX_DELAY);
  actions = sm_.setAutoCheck(enabled, now_ms, sta_connected);
  xSemaphoreGive(mutex_);
  applyActions(actions);
  OtaActionResult res{};
  res.accepted = true;
  res.message = enabled ? "Automatic update checks enabled" : "Automatic update checks disabled";
  return res;
}

bool OtaManager::beginManualUpload(uint32_t total_bytes, bool fan_running, const char** error_out) {
  xSemaphoreTake(mutex_, portMAX_DELAY);
  const bool allowed = sm_.requestManualUploadStart(total_bytes, fan_running, error_out);
  xSemaphoreGive(mutex_);
  if (!allowed) {
    return false;
  }

  const esp_partition_t* part = esp_ota_get_next_update_partition(nullptr);
  if (part == nullptr || total_bytes > part->size) {
    abortManualUpload("No compatible OTA partition available", millis());
    if (error_out != nullptr) {
      *error_out = "No compatible OTA partition available";
    }
    return false;
  }

  esp_ota_handle_t handle = 0;
  if (esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK) {
    abortManualUpload("Failed to begin OTA flash write", millis());
    if (error_out != nullptr) {
      *error_out = "Failed to begin OTA flash write";
    }
    return false;
  }

  upload_ota_handle_ = handle;
  upload_partition_ = part;
  upload_active_ = true;
  upload_header_checked_ = false;
  upload_header_len_ = 0;
  upload_bytes_written_ = 0;
  upload_total_bytes_ = total_bytes;
  return true;
}

bool OtaManager::writeManualUploadChunk(const uint8_t* data, size_t len, const char** error_out) {
  if (!upload_active_) {
    if (error_out != nullptr) {
      *error_out = "Upload session is not active";
    }
    return false;
  }
  if (len == 0) {
    return true;
  }
  if (upload_bytes_written_ + len > upload_total_bytes_) {
    if (error_out != nullptr) {
      *error_out = "Upload exceeds declared Content-Length";
    }
    return false;
  }

  if (!upload_header_checked_) {
    const size_t need = sizeof(upload_header_buf_) - upload_header_len_;
    const size_t take = len < need ? len : need;
    std::memcpy(upload_header_buf_ + upload_header_len_, data, take);
    upload_header_len_ += take;
    if (upload_header_len_ == sizeof(upload_header_buf_)) {
      const char* hdr_err = nullptr;
      if (!validateEsp32C6ImageHeader(upload_header_buf_, upload_header_len_, &hdr_err)) {
        if (error_out != nullptr) {
          *error_out = hdr_err;
        }
        return false;
      }
      upload_header_checked_ = true;
    }
  }

  if (esp_ota_write(upload_ota_handle_, data, len) != ESP_OK) {
    if (error_out != nullptr) {
      *error_out = "Flash write error during manual upload";
    }
    return false;
  }

  upload_bytes_written_ += static_cast<uint32_t>(len);
  xSemaphoreTake(mutex_, portMAX_DELAY);
  sm_.onTransferProgress(upload_bytes_written_, upload_total_bytes_);
  xSemaphoreGive(mutex_);
  return true;
}

bool OtaManager::finishManualUpload(uint32_t now_ms, const char** error_out) {
  if (!upload_active_) {
    if (error_out != nullptr) {
      *error_out = "Upload session is not active";
    }
    return false;
  }
  if (!upload_header_checked_ || upload_bytes_written_ != upload_total_bytes_) {
    if (error_out != nullptr) {
      *error_out = "Incomplete firmware upload";
    }
    abortManualUpload("Incomplete firmware upload", now_ms);
    return false;
  }

  xSemaphoreTake(mutex_, portMAX_DELAY);
  sm_.onTransferVerifying();
  xSemaphoreGive(mutex_);

  const esp_err_t end_err = esp_ota_end(upload_ota_handle_);
  upload_ota_handle_ = 0;
  upload_active_ = false;
  if (end_err != ESP_OK) {
    const char* msg = "Firmware image validation failed";
    if (error_out != nullptr) {
      *error_out = msg;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed(msg, now_ms);
    xSemaphoreGive(mutex_);
    return false;
  }

  if (esp_ota_set_boot_partition(upload_partition_) != ESP_OK) {
    const char* msg = "Failed to select uploaded boot partition";
    if (error_out != nullptr) {
      *error_out = msg;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    sm_.onTransferFailed(msg, now_ms);
    xSemaphoreGive(mutex_);
    return false;
  }

  Serial.printf("[ota] manual upload verified! next boot slot=%s bytes=%lu\n",
                upload_partition_->label, static_cast<unsigned long>(upload_bytes_written_));
  xSemaphoreTake(mutex_, portMAX_DELAY);
  sm_.onTransferSucceeded(now_ms);
  xSemaphoreGive(mutex_);
  return true;
}

void OtaManager::abortManualUpload(const char* reason, uint32_t now_ms) {
  if (upload_active_) {
    esp_ota_abort(upload_ota_handle_);
    upload_ota_handle_ = 0;
    upload_partition_ = nullptr;
    upload_active_ = false;
  }
  xSemaphoreTake(mutex_, portMAX_DELAY);
  sm_.onTransferFailed(reason, now_ms);
  xSemaphoreGive(mutex_);
}

}  // namespace opendraft
