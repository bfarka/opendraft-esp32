#include "http_server.h"

#include <opendraft/api_codec.h>
#include <opendraft/ota_manifest.h>
#include <opendraft/version.h>
#include <opendraft/webui_assets_gen.h>

#include <cstring>

namespace opendraft {
namespace {

constexpr size_t kMaxRequestBodyBytes = 1024;
constexpr size_t kJsonResponseBufSize = 2048;
constexpr size_t kUploadChunkSize = 2048;

bool hasFileExtension(const char* path) {
  const char* slash = std::strrchr(path, '/');
  const char* name = slash != nullptr ? slash + 1 : path;
  return std::strchr(name, '.') != nullptr;
}

const webui::EmbeddedAsset* findAsset(const char* uri) {
  const char* lookup =
      (uri == nullptr || uri[0] == '\0' || std::strcmp(uri, "/") == 0) ? "/index.html" : uri;
  for (size_t i = 0; i < webui::kEmbeddedAssetCount; ++i) {
    if (std::strcmp(webui::kEmbeddedAssets[i].uri, lookup) == 0) {
      return &webui::kEmbeddedAssets[i];
    }
  }
  return nullptr;
}

void stripQuery(const char* uri, char* out, size_t out_size) {
  if (out == nullptr || out_size == 0) {
    return;
  }
  if (uri == nullptr) {
    out[0] = '\0';
    return;
  }
  const char* q = std::strchr(uri, '?');
  const size_t len = q != nullptr ? static_cast<size_t>(q - uri) : std::strlen(uri);
  const size_t n = len < (out_size - 1) ? len : (out_size - 1);
  if (n > 0) {
    std::memcpy(out, uri, n);
  }
  out[n] = '\0';
}

HttpServer* serverFromReq(httpd_req_t* req) { return static_cast<HttpServer*>(req->user_ctx); }

}  // namespace

HttpServer::HttpServer(WifiManager& wifi, OtaManager& ota) : wifi_(wifi), ota_(ota) {}

esp_err_t HttpServer::sendJson(httpd_req_t* req, const char* status, const char* body, size_t len) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "application/json; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, body, static_cast<ssize_t>(len));
}

esp_err_t HttpServer::sendError(httpd_req_t* req, const char* status, const char* message) {
  char buf[256] = {};
  size_t len = 0;
  encodeErrorJson(message, buf, sizeof(buf), &len);
  return sendJson(req, status, buf, len);
}

esp_err_t HttpServer::handleGetState(httpd_req_t* req) {
  const HttpServer* self = serverFromReq(req);
  DeviceStateView view = self->wifi_.getDeviceStateSnapshot(firmwareVersion(), millis());
  view.ota = self->ota_.getSummarySnapshot();
  char buf[1024] = {};
  size_t len = 0;
  if (!encodeDeviceStateJson(view, buf, sizeof(buf), &len)) {
    return sendError(req, "500 Internal Server Error", "Response encoding overflow");
  }
  return sendJson(req, "200 OK", buf, len);
}

esp_err_t HttpServer::handleGetWifi(httpd_req_t* req) {
  const HttpServer* self = serverFromReq(req);
  const WifiStatusSnapshot snap = self->wifi_.getWifiStatusSnapshot();
  char buf[768] = {};
  size_t len = 0;
  if (!encodeWifiStatusJson(snap.config, snap.state, snap.hw, snap.sta_test, snap.active_ip, buf,
                            sizeof(buf), &len)) {
    return sendError(req, "500 Internal Server Error", "Response encoding overflow");
  }
  return sendJson(req, "200 OK", buf, len);
}

esp_err_t HttpServer::handlePostWifi(httpd_req_t* req) {
  if (req->content_len == 0 || req->content_len > kMaxRequestBodyBytes) {
    return sendError(req, "400 Bad Request", "Invalid request body size");
  }

  char body[kMaxRequestBodyBytes + 1] = {};
  size_t received = 0;
  while (received < req->content_len) {
    const int n = httpd_req_recv(req, body + received, req->content_len - received);
    if (n <= 0) {
      if (n == HTTPD_SOCK_ERR_TIMEOUT) {
        continue;
      }
      return sendError(req, "400 Bad Request", "Failed to read request body");
    }
    received += static_cast<size_t>(n);
  }
  body[received] = '\0';

  WifiConfigPatch patch{};
  const char* err = nullptr;
  if (!decodeWifiConfigPatchJson(body, received, patch, &err)) {
    return sendError(req, "400 Bad Request", err);
  }

  HttpServer* self = serverFromReq(req);
  const ConfigSubmitResult res = self->wifi_.submitConfigPatch(patch);
  if (res.status == ConfigSubmitStatus::kInvalidInput) {
    return sendError(req, "400 Bad Request", res.message);
  }
  if (res.status == ConfigSubmitStatus::kBusy) {
    return sendError(req, "409 Conflict", res.message);
  }

  char out[384] = {};
  size_t len = 0;
  const bool testing = res.status == ConfigSubmitStatus::kAcceptedTesting;
  const char* action = testing ? "TEST_STA" : "APPLY_WIFI";
  const char* status = testing ? "202 Accepted" : "200 OK";
  encodeActionResponseJson(true, action, res.message, res.ap_ssid, kApIpAddress, out, sizeof(out),
                           &len);
  return sendJson(req, status, out, len);
}

esp_err_t HttpServer::handlePostScan(httpd_req_t* req) {
  HttpServer* self = serverFromReq(req);
  self->wifi_.requestScan();
  const WifiStatusSnapshot snap = self->wifi_.getWifiStatusSnapshot();
  char out[256] = {};
  size_t len = 0;
  encodeActionResponseJson(true, "SCAN_STARTED", "Scanning nearby networks", snap.config.ap_ssid,
                           kApIpAddress, out, sizeof(out), &len);
  return sendJson(req, "202 Accepted", out, len);
}

esp_err_t HttpServer::handleGetScan(httpd_req_t* req) {
  const HttpServer* self = serverFromReq(req);
  const WifiScanList list = self->wifi_.getScanSnapshot();
  char buf[kJsonResponseBufSize] = {};
  size_t len = 0;
  if (!encodeWifiScanJson(list, buf, sizeof(buf), &len)) {
    return sendError(req, "500 Internal Server Error", "Scan response overflow");
  }
  return sendJson(req, "200 OK", buf, len);
}

esp_err_t HttpServer::handlePostReset(httpd_req_t* req) {
  HttpServer* self = serverFromReq(req);
  self->wifi_.requestResetToAp();
  char out[256] = {};
  size_t len = 0;
  encodeActionResponseJson(true, "RESET_AP", "Resetting Wi-Fi back to open Access Point opendraft",
                           kDefaultApSsid, kApIpAddress, out, sizeof(out), &len);
  return sendJson(req, "200 OK", out, len);
}

esp_err_t HttpServer::handleGetOta(httpd_req_t* req) {
  const HttpServer* self = serverFromReq(req);
  const OtaStatusView view =
      self->ota_.getStatusSnapshot(millis(), self->wifi_.isStaConnected(), /*fan_running=*/false);
  char buf[1024] = {};
  size_t len = 0;
  if (!encodeOtaStatusJson(view, buf, sizeof(buf), &len)) {
    return sendError(req, "500 Internal Server Error", "OTA response encoding overflow");
  }
  return sendJson(req, "200 OK", buf, len);
}

esp_err_t HttpServer::handlePostOtaCheck(httpd_req_t* req) {
  HttpServer* self = serverFromReq(req);
  const OtaActionResult res = self->ota_.requestManualCheck(millis(), self->wifi_.isStaConnected());
  if (!res.accepted) {
    return sendError(req, "409 Conflict", res.message);
  }
  const WifiStatusSnapshot snap = self->wifi_.getWifiStatusSnapshot();
  char out[256] = {};
  size_t len = 0;
  encodeActionResponseJson(true, "OTA_CHECK", res.message, snap.config.ap_ssid, kApIpAddress, out,
                           sizeof(out), &len);
  return sendJson(req, "202 Accepted", out, len);
}

esp_err_t HttpServer::handlePostOtaInstall(httpd_req_t* req) {
  HttpServer* self = serverFromReq(req);
  const OtaActionResult res = self->ota_.requestGithubInstall(
      millis(), self->wifi_.isStaConnected(), /*fan_running=*/false);
  if (!res.accepted) {
    return sendError(req, "409 Conflict", res.message);
  }
  const WifiStatusSnapshot snap = self->wifi_.getWifiStatusSnapshot();
  char out[256] = {};
  size_t len = 0;
  encodeActionResponseJson(true, "OTA_INSTALL", res.message, snap.config.ap_ssid, kApIpAddress, out,
                           sizeof(out), &len);
  return sendJson(req, "202 Accepted", out, len);
}

esp_err_t HttpServer::handlePostOtaSkip(httpd_req_t* req) {
  HttpServer* self = serverFromReq(req);
  const OtaActionResult res = self->ota_.skipAvailableVersion();
  const WifiStatusSnapshot snap = self->wifi_.getWifiStatusSnapshot();
  char out[256] = {};
  size_t len = 0;
  encodeActionResponseJson(true, "OTA_SKIP", res.message, snap.config.ap_ssid, kApIpAddress, out,
                           sizeof(out), &len);
  return sendJson(req, "200 OK", out, len);
}

esp_err_t HttpServer::handlePostOtaConfig(httpd_req_t* req) {
  if (req->content_len == 0 || req->content_len > kMaxRequestBodyBytes) {
    return sendError(req, "400 Bad Request", "Invalid request body size");
  }
  char body[kMaxRequestBodyBytes + 1] = {};
  size_t received = 0;
  while (received < req->content_len) {
    const int n = httpd_req_recv(req, body + received, req->content_len - received);
    if (n <= 0) {
      if (n == HTTPD_SOCK_ERR_TIMEOUT) {
        continue;
      }
      return sendError(req, "400 Bad Request", "Failed to read request body");
    }
    received += static_cast<size_t>(n);
  }
  body[received] = '\0';

  bool has_auto = false;
  bool auto_val = true;
  const char* err = nullptr;
  if (!decodeOtaConfigPatchJson(body, received, has_auto, auto_val, &err)) {
    return sendError(req, "400 Bad Request", err);
  }

  HttpServer* self = serverFromReq(req);
  const char* msg = "No OTA settings changed";
  if (has_auto) {
    const OtaActionResult res =
        self->ota_.setAutoCheck(auto_val, millis(), self->wifi_.isStaConnected());
    msg = res.message;
  }
  const WifiStatusSnapshot snap = self->wifi_.getWifiStatusSnapshot();
  char out[256] = {};
  size_t len = 0;
  encodeActionResponseJson(true, "OTA_CONFIG", msg, snap.config.ap_ssid, kApIpAddress, out,
                           sizeof(out), &len);
  return sendJson(req, "200 OK", out, len);
}

esp_err_t HttpServer::handlePostOtaUpload(httpd_req_t* req) {
  HttpServer* self = serverFromReq(req);
  if (req->content_len == 0 || req->content_len > kMaxOtaPartitionBytes) {
    return sendError(req, "400 Bad Request",
                     "Firmware file size is invalid or exceeds 1984 KB OTA slot");
  }

  const char* err = nullptr;
  if (!self->ota_.beginManualUpload(static_cast<uint32_t>(req->content_len), /*fan_running=*/false,
                                    &err)) {
    return sendError(req, "409 Conflict", err != nullptr ? err : "Cannot start firmware upload");
  }

  static uint8_t chunk[kUploadChunkSize];
  size_t remaining = req->content_len;
  int timeouts = 0;
  while (remaining > 0) {
    const size_t to_read = remaining < sizeof(chunk) ? remaining : sizeof(chunk);
    const int n = httpd_req_recv(req, reinterpret_cast<char*>(chunk), to_read);
    if (n <= 0) {
      if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 10) {
        continue;
      }
      self->ota_.abortManualUpload("Upload interrupted before completion", millis());
      return sendError(req, "400 Bad Request", "Upload interrupted before completion");
    }
    timeouts = 0;
    if (!self->ota_.writeManualUploadChunk(chunk, static_cast<size_t>(n), &err)) {
      self->ota_.abortManualUpload(err != nullptr ? err : "Firmware write failed", millis());
      return sendError(req, "400 Bad Request", err != nullptr ? err : "Firmware write failed");
    }
    remaining -= static_cast<size_t>(n);
  }

  if (!self->ota_.finishManualUpload(millis(), &err)) {
    return sendError(req, "400 Bad Request", err != nullptr ? err : "Firmware verification failed");
  }

  const WifiStatusSnapshot snap = self->wifi_.getWifiStatusSnapshot();
  char out[256] = {};
  size_t len = 0;
  encodeActionResponseJson(true, "REBOOTING", "Firmware uploaded and verified — rebooting",
                           snap.config.ap_ssid, kApIpAddress, out, sizeof(out), &len);
  return sendJson(req, "200 OK", out, len);
}

esp_err_t HttpServer::handleStaticOrCaptive(httpd_req_t* req) {
  char path[128] = {};
  stripQuery(req->uri, path, sizeof(path));

  if (std::strncmp(path, "/api/", 5) == 0) {
    return sendError(req, "404 Not Found", "API endpoint not found");
  }

  const HttpServer* self = serverFromReq(req);
  const bool ap_active = self->wifi_.isApActive();

  if (ap_active) {
    bool redirect = isCaptivePortalProbePath(path);
    if (!redirect) {
      char host[96] = {};
      if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) == ESP_OK) {
        const WifiStatusSnapshot snap = self->wifi_.getWifiStatusSnapshot();
        redirect = shouldRedirectCaptivePortal(true, host, kApIpAddress, snap.config.hostname);
      }
    }
    if (redirect) {
      httpd_resp_set_status(req, "302 Found");
      httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
      httpd_resp_set_hdr(req, "Cache-Control", "no-store");
      return httpd_resp_send(req, "", 0);
    }
  } else if (isCaptivePortalProbePath(path)) {
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, "", 0);
  }

  const webui::EmbeddedAsset* asset = findAsset(path);
  if (asset == nullptr && !hasFileExtension(path)) {
    asset = findAsset("/index.html");
  }
  if (asset == nullptr) {
    return sendError(req, "404 Not Found", "Asset not found");
  }

  char inm[64] = {};
  if (httpd_req_get_hdr_value_str(req, "If-None-Match", inm, sizeof(inm)) == ESP_OK &&
      std::strcmp(inm, asset->etag) == 0) {
    httpd_resp_set_status(req, "304 Not Modified");
    return httpd_resp_send(req, "", 0);
  }

  httpd_resp_set_type(req, asset->content_type);
  httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  httpd_resp_set_hdr(req, "ETag", asset->etag);
  httpd_resp_set_hdr(req, "Cache-Control",
                     asset->immutable ? "public, max-age=31536000, immutable" : "no-cache");
  return httpd_resp_send(req, reinterpret_cast<const char*>(asset->data),
                         static_cast<ssize_t>(asset->length));
}

bool HttpServer::start() {
  if (server_ != nullptr) {
    return true;
  }

  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.uri_match_fn = httpd_uri_match_wildcard;
  config.max_uri_handlers = 20;
  config.max_open_sockets = 7;
  config.lru_purge_enable = true;
  config.stack_size = 10240;
  config.recv_wait_timeout = 15;
  config.send_wait_timeout = 15;

  if (httpd_start(&server_, &config) != ESP_OK) {
    Serial.println("[http] failed to start esp_http_server");
    server_ = nullptr;
    return false;
  }

  const httpd_uri_t routes[] = {
      {"/api/state", HTTP_GET, handleGetState, this},
      {"/api/wifi", HTTP_GET, handleGetWifi, this},
      {"/api/wifi", HTTP_POST, handlePostWifi, this},
      {"/api/wifi/scan", HTTP_POST, handlePostScan, this},
      {"/api/wifi/scan", HTTP_GET, handleGetScan, this},
      {"/api/wifi/reset", HTTP_POST, handlePostReset, this},
      {"/api/ota", HTTP_GET, handleGetOta, this},
      {"/api/ota/check", HTTP_POST, handlePostOtaCheck, this},
      {"/api/ota/install", HTTP_POST, handlePostOtaInstall, this},
      {"/api/ota/skip", HTTP_POST, handlePostOtaSkip, this},
      {"/api/ota/config", HTTP_POST, handlePostOtaConfig, this},
      {"/api/ota/upload", HTTP_POST, handlePostOtaUpload, this},
      {"/*", HTTP_GET, handleStaticOrCaptive, this},
  };

  for (const httpd_uri_t& r : routes) {
    const esp_err_t err = httpd_register_uri_handler(server_, &r);
    if (err != ESP_OK) {
      Serial.printf("[http] failed to register %s (err=%d)\n", r.uri, static_cast<int>(err));
    }
  }

  Serial.println("[http] server listening on port 80");
  return true;
}

void HttpServer::stop() {
  if (server_ != nullptr) {
    httpd_stop(server_);
    server_ = nullptr;
  }
}

}  // namespace opendraft
