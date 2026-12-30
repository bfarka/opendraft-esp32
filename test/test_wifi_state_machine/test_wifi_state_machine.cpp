#include <opendraft/reset_button.h>
#include <opendraft/status_led.h>
#include <opendraft/wifi_state_machine.h>
#include <unity.h>

#include <cstring>

using opendraft::ResetButtonMonitor;
using opendraft::RgbColor;
using opendraft::StaTestStatus;
using opendraft::WifiConfig;
using opendraft::WifiHardwareSnapshot;
using opendraft::WifiMode;
using opendraft::WifiRuntimeState;
using opendraft::WifiStateMachine;
using opendraft::WifiTimingConfig;

void setUp() {}
void tearDown() {}

static WifiConfig makeStaConfig(const char* ssid, const char* pass) {
  WifiConfig cfg = opendraft::defaultWifiConfig();
  cfg.mode = WifiMode::kSta;
  std::strcpy(cfg.sta_ssid, ssid);
  std::strcpy(cfg.sta_password, pass);
  return cfg;
}

void test_boot_in_ap_mode() {
  WifiStateMachine sm;
  const auto actions = sm.begin(opendraft::defaultWifiConfig(), 100);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kApStandalone, sm.state());
  TEST_ASSERT_TRUE(actions.start_ap);
  TEST_ASSERT_TRUE(actions.start_dns);
  TEST_ASSERT_TRUE(actions.restart_mdns);
  TEST_ASSERT_TRUE(opendraft::isApActiveState(sm.state()));
  TEST_ASSERT_EQUAL_STRING("192.168.4.1", sm.currentIp());
  TEST_ASSERT_EQUAL_STRING("AP_STANDALONE", opendraft::wifiRuntimeStateName(sm.state()));
}

void test_boot_in_sta_mode_timeout_and_retry_respects_ap_clients() {
  WifiTimingConfig t{};
  t.sta_boot_timeout_ms = 1000;
  t.sta_retry_interval_ms = 5000;
  WifiStateMachine sm(t);

  const auto start = sm.begin(makeStaConfig("HomeNet", "secret12"), 0);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kStaConnecting, sm.state());
  TEST_ASSERT_TRUE(start.start_sta);
  TEST_ASSERT_TRUE(start.stop_dns);
  TEST_ASSERT_FALSE(opendraft::isApActiveState(sm.state()));

  WifiHardwareSnapshot hw{};
  const auto fb = sm.tick(1000, hw);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kApFallback, sm.state());
  TEST_ASSERT_TRUE(fb.start_ap);
  TEST_ASSERT_TRUE(fb.start_dns);
  TEST_ASSERT_TRUE(fb.restart_mdns);
  TEST_ASSERT_EQUAL_STRING("AP_FALLBACK", opendraft::wifiRuntimeStateName(sm.state()));

  // Client attached to fallback AP blocks periodic retry.
  hw.ap_clients = 1;
  const auto blocked = sm.tick(6500, hw);
  TEST_ASSERT_FALSE(blocked.start_sta);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kApFallback, sm.state());

  // Once client disconnects, retry triggers.
  hw.ap_clients = 0;
  const auto retry = sm.tick(6600, hw);
  TEST_ASSERT_TRUE(retry.start_sta);
  TEST_ASSERT_TRUE(retry.stop_dns);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kStaConnecting, sm.state());

  const auto ok = sm.onStaConnected("192.168.1.50", 7000);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kStaConnected, sm.state());
  TEST_ASSERT_TRUE(ok.stop_dns);
  TEST_ASSERT_TRUE(ok.restart_mdns);
  TEST_ASSERT_EQUAL_STRING("192.168.1.50", sm.currentIp());
}

void test_ap_to_sta_test_success_grace_and_persist() {
  WifiTimingConfig t{};
  t.transition_to_sta_grace_ms = 4000;
  WifiStateMachine sm(t);
  sm.begin(opendraft::defaultWifiConfig(), 0);

  bool accepted = false;
  const char* reject = nullptr;
  const auto test_act =
      sm.requestConfigUpdate(makeStaConfig("PainCave", "zwift123"), 100, &accepted, &reject);
  TEST_ASSERT_TRUE(accepted);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kStaTesting, sm.state());
  TEST_ASSERT_EQUAL(StaTestStatus::kTesting, sm.staTest().status);
  TEST_ASSERT_EQUAL_STRING("TESTING", opendraft::staTestStatusName(sm.staTest().status));
  TEST_ASSERT_TRUE(test_act.start_ap_sta_test);
  TEST_ASSERT_TRUE(test_act.start_dns);

  // Reject concurrent transition while testing.
  bool accepted2 = true;
  sm.requestConfigUpdate(opendraft::defaultWifiConfig(), 200, &accepted2, &reject);
  TEST_ASSERT_FALSE(accepted2);
  TEST_ASSERT_NOT_EQUAL(0, std::strlen(reject));

  const auto connected = sm.onStaConnected("192.168.1.42", 1500);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kTransitionToSta, sm.state());
  TEST_ASSERT_EQUAL(StaTestStatus::kSucceeded, sm.staTest().status);
  TEST_ASSERT_EQUAL_STRING("192.168.1.42", sm.staTest().ip);
  TEST_ASSERT_TRUE(connected.persist_config);
  TEST_ASSERT_TRUE(connected.restart_mdns);

  WifiHardwareSnapshot hw{};
  const auto still_grace = sm.tick(5499, hw);
  TEST_ASSERT_FALSE(still_grace.stop_ap_keep_sta);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kTransitionToSta, sm.state());

  const auto dropped = sm.tick(5500, hw);
  TEST_ASSERT_TRUE(dropped.stop_ap_keep_sta);
  TEST_ASSERT_TRUE(dropped.stop_dns);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kStaConnected, sm.state());
}

void test_sta_test_failure_rolls_back_ap_and_sta() {
  WifiTimingConfig t{};
  t.sta_test_timeout_ms = 2000;
  WifiStateMachine sm(t);
  sm.begin(opendraft::defaultWifiConfig(), 0);

  bool accepted = false;
  sm.requestConfigUpdate(makeStaConfig("BadNet", "wrongpass"), 100, &accepted, nullptr);
  TEST_ASSERT_TRUE(accepted);

  WifiHardwareSnapshot hw{};
  const auto timeout_act = sm.tick(2100, hw);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kApStandalone, sm.state());
  TEST_ASSERT_EQUAL(StaTestStatus::kFailed, sm.staTest().status);
  TEST_ASSERT_EQUAL_STRING("Connection timed out", sm.staTest().error);
  TEST_ASSERT_TRUE(timeout_act.start_ap);
  TEST_ASSERT_FALSE(timeout_act.persist_config);

  // Now connect in STA mode and verify failure when testing a new STA rolls back to old STA.
  sm.begin(makeStaConfig("GoodNet", "goodpass"), 0);
  sm.onStaConnected("192.168.1.10", 500);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kStaConnected, sm.state());

  // Changing only hostname keeps STA connected without re-testing.
  WifiConfig host_only = makeStaConfig("GoodNet", "goodpass");
  std::strcpy(host_only.hostname, "fan-box");
  const auto host_act = sm.requestConfigUpdate(host_only, 600, &accepted, nullptr);
  TEST_ASSERT_TRUE(accepted);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kStaConnected, sm.state());
  TEST_ASSERT_TRUE(host_act.persist_config);
  TEST_ASSERT_TRUE(host_act.restart_mdns);

  sm.requestConfigUpdate(makeStaConfig("OtherNet", "badpass12"), 700, &accepted, nullptr);
  TEST_ASSERT_TRUE(accepted);
  const auto rb = sm.onStaFailed("Auth failed", 900);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kStaConnecting, sm.state());
  TEST_ASSERT_EQUAL_STRING("GoodNet", sm.activeConfig().sta_ssid);
  TEST_ASSERT_EQUAL(StaTestStatus::kFailed, sm.staTest().status);
  TEST_ASSERT_EQUAL_STRING("Auth failed", sm.staTest().error);
  TEST_ASSERT_TRUE(rb.start_sta);

  // Also cover fallback -> STA test fail -> back to fallback.
  sm.onStaFailed("No AP", 1200);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kApFallback, sm.state());
  sm.requestConfigUpdate(makeStaConfig("OtherNet", "badpass12"), 1300, &accepted, nullptr);
  const auto back_fb = sm.onStaFailed("No AP", 1400);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kApFallback, sm.state());
  TEST_ASSERT_TRUE(back_fb.start_ap);
}

void test_switch_to_ap_reset_and_disconnect() {
  WifiTimingConfig t{};
  t.switch_to_ap_grace_ms = 1500;
  WifiStateMachine sm(t);
  sm.begin(makeStaConfig("HomeNet", "secret12"), 0);
  sm.onStaConnected("192.168.1.20", 100);

  // Brief disconnect re-enters STA_CONNECTING.
  const auto disc = sm.onStaDisconnected(200);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kStaConnecting, sm.state());
  TEST_ASSERT_TRUE(disc.start_sta);

  // Switch explicitly to AP mode with grace period.
  bool accepted = false;
  const auto sw = sm.requestConfigUpdate(opendraft::defaultWifiConfig(), 300, &accepted, nullptr);
  TEST_ASSERT_TRUE(accepted);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kSwitchingToAp, sm.state());
  TEST_ASSERT_TRUE(sw.persist_config);

  WifiHardwareSnapshot hw{};
  TEST_ASSERT_FALSE(sm.tick(1799, hw).start_ap);
  const auto ap_done = sm.tick(1800, hw);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kApStandalone, sm.state());
  TEST_ASSERT_TRUE(ap_done.start_ap);
  TEST_ASSERT_TRUE(ap_done.start_dns);
  TEST_ASSERT_TRUE(ap_done.restart_mdns);

  // HTTP reset uses grace delay.
  const auto http_rst = sm.requestResetToAp(2000, false);
  TEST_ASSERT_TRUE(http_rst.reset_config_store);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kSwitchingToAp, sm.state());
  TEST_ASSERT_TRUE(sm.tick(3500, hw).start_ap);

  // Immediate hardware button reset switches right away.
  const auto hw_rst = sm.requestResetToAp(4000, true);
  TEST_ASSERT_TRUE(hw_rst.reset_config_store);
  TEST_ASSERT_TRUE(hw_rst.start_ap);
  TEST_ASSERT_EQUAL(WifiRuntimeState::kApStandalone, sm.state());
}

void test_reset_button_monitor_debounce_hold_and_boot_lockout() {
  ResetButtonMonitor btn(5000, 50);
  btn.begin(true, 0);  // held at boot -> locked out
  TEST_ASSERT_FALSE(btn.update(true, 6000));
  TEST_ASSERT_FALSE(btn.isHolding());
  TEST_ASSERT_EQUAL_UINT8(0, btn.holdProgressPercent(6000));

  // Release clears lockout after debounce.
  btn.update(false, 6100);
  btn.update(false, 6160);

  // Short glitch ignored.
  btn.update(true, 7000);
  btn.update(false, 7020);
  TEST_ASSERT_FALSE(btn.isHolding());

  // Valid continuous press.
  btn.update(true, 8000);
  TEST_ASSERT_FALSE(btn.update(true, 8050));
  TEST_ASSERT_TRUE(btn.isHolding());
  TEST_ASSERT_EQUAL_UINT8(50, btn.holdProgressPercent(10550));
  TEST_ASSERT_FALSE(btn.update(true, 13049));
  TEST_ASSERT_TRUE(btn.update(true, 13050));
  // One-shot until released.
  TEST_ASSERT_FALSE(btn.update(true, 15000));
  TEST_ASSERT_FALSE(btn.isHolding());
}

void test_status_led_colors() {
  TEST_ASSERT_TRUE(computeWifiLedColor(WifiRuntimeState::kApStandalone, false, 0) ==
                   (RgbColor{0, 10, 28}));
  TEST_ASSERT_TRUE(computeWifiLedColor(WifiRuntimeState::kStaConnected, false, 0) ==
                   (RgbColor{0, 24, 6}));

  const RgbColor fb_a = computeWifiLedColor(WifiRuntimeState::kApFallback, false, 0);
  const RgbColor fb_b = computeWifiLedColor(WifiRuntimeState::kApFallback, false, 800);
  TEST_ASSERT_TRUE(fb_a != fb_b);

  const RgbColor rst_a = computeWifiLedColor(WifiRuntimeState::kStaConnected, true, 0);
  const RgbColor rst_b = computeWifiLedColor(WifiRuntimeState::kStaConnected, true, 100);
  TEST_ASSERT_TRUE(rst_a == (RgbColor{32, 0, 0}));
  TEST_ASSERT_TRUE(rst_b == (RgbColor{24, 24, 24}));

  const RgbColor pulse_low = computeWifiLedColor(WifiRuntimeState::kStaTesting, false, 0);
  const RgbColor pulse_high = computeWifiLedColor(WifiRuntimeState::kStaTesting, false, 500);
  TEST_ASSERT_GREATER_THAN_UINT8(pulse_low.r, pulse_high.r);

  // OTA flashing cue takes priority over normal Wi-Fi color, but yields to reset hold.
  const RgbColor ota_purple = computeWifiLedColor(WifiRuntimeState::kStaConnected, false, 0, true);
  const RgbColor ota_cyan = computeWifiLedColor(WifiRuntimeState::kStaConnected, false, 600, true);
  TEST_ASSERT_TRUE(ota_purple == (RgbColor{24, 0, 32}));
  TEST_ASSERT_TRUE(ota_cyan == (RgbColor{0, 26, 32}));
  const RgbColor rst_over_ota = computeWifiLedColor(WifiRuntimeState::kStaConnected, true, 0, true);
  TEST_ASSERT_TRUE(rst_over_ota == (RgbColor{32, 0, 0}));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_boot_in_ap_mode);
  RUN_TEST(test_boot_in_sta_mode_timeout_and_retry_respects_ap_clients);
  RUN_TEST(test_ap_to_sta_test_success_grace_and_persist);
  RUN_TEST(test_sta_test_failure_rolls_back_ap_and_sta);
  RUN_TEST(test_switch_to_ap_reset_and_disconnect);
  RUN_TEST(test_reset_button_monitor_debounce_hold_and_boot_lockout);
  RUN_TEST(test_status_led_colors);
  return UNITY_END();
}
