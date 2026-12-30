#pragma once

#include <Arduino.h>
#include <esp_http_server.h>

#include "ota_manager.h"
#include "wifi_manager.h"

namespace opendraft {

class HttpServer {
 public:
  HttpServer(WifiManager& wifi, OtaManager& ota);

  bool start();
  void stop();

 private:
  static esp_err_t sendJson(httpd_req_t* req, const char* status, const char* body, size_t len);
  static esp_err_t sendError(httpd_req_t* req, const char* status, const char* message);

  static esp_err_t handleGetState(httpd_req_t* req);
  static esp_err_t handleGetWifi(httpd_req_t* req);
  static esp_err_t handlePostWifi(httpd_req_t* req);
  static esp_err_t handlePostScan(httpd_req_t* req);
  static esp_err_t handleGetScan(httpd_req_t* req);
  static esp_err_t handlePostReset(httpd_req_t* req);
  static esp_err_t handleGetOta(httpd_req_t* req);
  static esp_err_t handlePostOtaCheck(httpd_req_t* req);
  static esp_err_t handlePostOtaInstall(httpd_req_t* req);
  static esp_err_t handlePostOtaSkip(httpd_req_t* req);
  static esp_err_t handlePostOtaConfig(httpd_req_t* req);
  static esp_err_t handlePostOtaUpload(httpd_req_t* req);
  static esp_err_t handleStaticOrCaptive(httpd_req_t* req);

  WifiManager& wifi_;
  OtaManager& ota_;
  httpd_handle_t server_ = nullptr;
};

}  // namespace opendraft
