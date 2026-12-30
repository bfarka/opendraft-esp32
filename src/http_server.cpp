#include "http_server.h"

#include <opendraft/api_codec.h>
#include <opendraft/version.h>
#include <opendraft/webui_assets_gen.h>

#include <cstring>

namespace opendraft {
namespace {

constexpr size_t kMaxRequestBodyBytes = 1024;
constexpr size_t kJsonResponseBufSize = 2048;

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

WifiManager* wifiFromReq(httpd_req_t* req) { return static_cast<WifiManager*>(req->user_ctx); }

}  // namespace

HttpServer::HttpServer(WifiManager& wifi) : wifi_(wifi) {}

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
  const WifiManager* wifi = wifiFromReq(req);
  const DeviceStateView view = wifi->getDeviceStateSnapshot(firmwareVersion(), millis());
  char buf[768] = {};
  size_t len = 0;
  if (!encodeDeviceStateJson(view, buf, sizeof(buf), &len)) {
    return sendError(req, "500 Internal Server Error", "Response encoding overflow");
  }
  return sendJson(req, "200 OK", buf, len);
}

esp_err_t HttpServer::handleGetWifi(httpd_req_t* req) {
  const WifiManager* wifi = wifiFromReq(req);
  const WifiStatusSnapshot snap = wifi->getWifiStatusSnapshot();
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

  WifiManager* wifi = wifiFromReq(req);
  const ConfigSubmitResult res = wifi->submitConfigPatch(patch);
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
  WifiManager* wifi = wifiFromReq(req);
  wifi->requestScan();
  const WifiStatusSnapshot snap = wifi->getWifiStatusSnapshot();
  char out[256] = {};
  size_t len = 0;
  encodeActionResponseJson(true, "SCAN_STARTED", "Scanning nearby networks", snap.config.ap_ssid,
                           kApIpAddress, out, sizeof(out), &len);
  return sendJson(req, "202 Accepted", out, len);
}

esp_err_t HttpServer::handleGetScan(httpd_req_t* req) {
  const WifiManager* wifi = wifiFromReq(req);
  const WifiScanList list = wifi->getScanSnapshot();
  char buf[kJsonResponseBufSize] = {};
  size_t len = 0;
  if (!encodeWifiScanJson(list, buf, sizeof(buf), &len)) {
    return sendError(req, "500 Internal Server Error", "Scan response overflow");
  }
  return sendJson(req, "200 OK", buf, len);
}

esp_err_t HttpServer::handlePostReset(httpd_req_t* req) {
  WifiManager* wifi = wifiFromReq(req);
  wifi->requestResetToAp();
  char out[256] = {};
  size_t len = 0;
  encodeActionResponseJson(true, "RESET_AP", "Resetting Wi-Fi back to open Access Point opendraft",
                           kDefaultApSsid, kApIpAddress, out, sizeof(out), &len);
  return sendJson(req, "200 OK", out, len);
}

esp_err_t HttpServer::handleStaticOrCaptive(httpd_req_t* req) {
  char path[128] = {};
  stripQuery(req->uri, path, sizeof(path));

  if (std::strncmp(path, "/api/", 5) == 0) {
    return sendError(req, "404 Not Found", "API endpoint not found");
  }

  const WifiManager* wifi = wifiFromReq(req);
  const bool ap_active = wifi->isApActive();

  if (ap_active) {
    bool redirect = isCaptivePortalProbePath(path);
    if (!redirect) {
      char host[96] = {};
      if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) == ESP_OK) {
        const WifiStatusSnapshot snap = wifi->getWifiStatusSnapshot();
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
  config.max_uri_handlers = 16;
  config.max_open_sockets = 7;
  config.lru_purge_enable = true;
  config.stack_size = 8192;

  if (httpd_start(&server_, &config) != ESP_OK) {
    Serial.println("[http] failed to start esp_http_server");
    server_ = nullptr;
    return false;
  }

  const httpd_uri_t routes[] = {
      {"/api/state", HTTP_GET, handleGetState, &wifi_},
      {"/api/wifi", HTTP_GET, handleGetWifi, &wifi_},
      {"/api/wifi", HTTP_POST, handlePostWifi, &wifi_},
      {"/api/wifi/scan", HTTP_POST, handlePostScan, &wifi_},
      {"/api/wifi/scan", HTTP_GET, handleGetScan, &wifi_},
      {"/api/wifi/reset", HTTP_POST, handlePostReset, &wifi_},
      {"/*", HTTP_GET, handleStaticOrCaptive, &wifi_},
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
