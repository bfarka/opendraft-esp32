#include <Arduino.h>
#include <opendraft/version.h>

#include "http_server.h"
#include "ota_manager.h"
#include "wifi_manager.h"

namespace {

constexpr uint32_t kSerialBaud = 115200;
constexpr int kUartRxPin = 2;      // J1-3: XIAO nRF52840 D6 (TX) -> ESP32-C6 GPIO2
constexpr int kUartTxPin = 3;      // J1-4: ESP32-C6 GPIO3 -> XIAO nRF52840 D7 (RX)
constexpr int kZeroCrossPin = 6;   // J1-10: Dimmer Z-C
constexpr int kDimmerPsmPin = 7;   // J1-11: Dimmer PSM
constexpr int kStatusLedPin = 8;   // J1-9: Onboard RGB LED
constexpr int kBootButtonPin = 9;  // Onboard BOOT button (active-low, 5s Wi-Fi reset)
constexpr uint32_t kHeartbeatMs = 5000;

uint32_t g_last_heartbeat_ms = 0;
opendraft::WifiManager g_wifi_manager(kStatusLedPin, kBootButtonPin);
opendraft::OtaManager g_ota_manager;
opendraft::HttpServer g_http_server(g_wifi_manager, g_ota_manager);

}  // namespace

void setup() {
  Serial.begin(kSerialBaud);
  Serial.printf("opendraft-esp32 v%s booting\n", opendraft::firmwareVersion());
  Serial.printf(
      "Pins: UART1 RX=GPIO%d TX=GPIO%d, Dimmer Z-C=GPIO%d PSM=GPIO%d, RGB=GPIO%d, BOOT=GPIO%d\n",
      kUartRxPin, kUartTxPin, kZeroCrossPin, kDimmerPsmPin, kStatusLedPin, kBootButtonPin);

  const uint32_t now = millis();
  g_ota_manager.begin(opendraft::firmwareVersion(), now);
  g_wifi_manager.begin(now);
  if (g_http_server.start()) {
    g_ota_manager.confirmRunningAppIfHealthy();
  }
  g_last_heartbeat_ms = now;
}

void loop() {
  const uint32_t now = millis();
  g_ota_manager.tick(now, g_wifi_manager.isStaConnected(), /*fan_running=*/false);
  g_wifi_manager.tick(now, g_ota_manager.isFlashing());

  if (now - g_last_heartbeat_ms >= kHeartbeatMs) {
    g_last_heartbeat_ms = now;
    char wifi_summary[96] = {};
    g_wifi_manager.formatSummary(wifi_summary, sizeof(wifi_summary));
    Serial.printf("heartbeat ms=%lu free_heap=%lu min_heap=%lu %s\n",
                  static_cast<unsigned long>(now), static_cast<unsigned long>(ESP.getFreeHeap()),
                  static_cast<unsigned long>(ESP.getMinFreeHeap()), wifi_summary);
  }
}
