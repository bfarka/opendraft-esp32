#include <Arduino.h>
#include <opendraft/version.h>

namespace {

constexpr uint32_t kSerialBaud = 115200;
constexpr int kUartRxPin = 2;     // J1-3: XIAO nRF52840 D6 (TX) -> ESP32-C6 GPIO2
constexpr int kUartTxPin = 3;     // J1-4: ESP32-C6 GPIO3 -> XIAO nRF52840 D7 (RX)
constexpr int kZeroCrossPin = 6;  // J1-10: Dimmer Z-C
constexpr int kDimmerPsmPin = 7;  // J1-11: Dimmer PSM
constexpr int kStatusLedPin = 8;  // J1-9: Onboard RGB LED
constexpr uint32_t kHeartbeatMs = 5000;

uint32_t g_last_heartbeat_ms = 0;

}  // namespace

void setup() {
  Serial.begin(kSerialBaud);
  Serial.printf("opendraft-esp32 v%s booting\n", opendraft::firmwareVersion());
  Serial.printf("Pins: UART1 RX=GPIO%d TX=GPIO%d, Dimmer Z-C=GPIO%d PSM=GPIO%d, RGB=GPIO%d\n",
                kUartRxPin, kUartTxPin, kZeroCrossPin, kDimmerPsmPin, kStatusLedPin);
  g_last_heartbeat_ms = millis();
}

void loop() {
  const uint32_t now = millis();
  if (now - g_last_heartbeat_ms >= kHeartbeatMs) {
    g_last_heartbeat_ms = now;
    Serial.printf("heartbeat ms=%lu free_heap=%lu min_heap=%lu\n", static_cast<unsigned long>(now),
                  static_cast<unsigned long>(ESP.getFreeHeap()),
                  static_cast<unsigned long>(ESP.getMinFreeHeap()));
  }
}
